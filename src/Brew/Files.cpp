// Sandboxed file system: IFileMgr / IFile. Writable data lives in the per-applet data
// directory; reads fall back to the applet's own directory (resource files shipped with it).
#include "Brew/Runtime.hpp"
#include "Brew/Services.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace durendal {

void FileSystem::SetRoot(const std::string& dir) {
    root_ = dir;
    std::error_code ec; fs::create_directories(dir, ec);
}

std::string FileSystem::Resolve(const std::string& brewPath, bool allowAppDir) const {
    std::string p = brewPath;
    std::replace(p.begin(), p.end(), '\\', '/');
    if (p.compare(0, 4, "fs:/") == 0) p = p.substr(4);
    // normalise and reject escapes
    fs::path rel = fs::path(p).relative_path().lexically_normal();
    for (const auto& part : rel) if (part == "..") return "";
    fs::path host = fs::path(root_) / rel;
    if (allowAppDir) {
        std::error_code ec;
        if (!fs::exists(host, ec)) {
            fs::path alt = fs::path(rt_.appDir()) / rel;
            if (fs::exists(alt, ec)) return alt.string();
            // case-insensitive match in the app dir
            std::string want = rel.filename().string();
            for (auto& c : want) c = (char)tolower(c);
            for (auto& e : fs::directory_iterator(rt_.appDir(), ec)) {
                std::string n = e.path().filename().string();
                for (auto& c : n) c = (char)tolower(c);
                if (n == want) return e.path().string();
            }
        }
    }
    return host.string();
}

namespace {
struct FileObj : Object {
    std::FILE* f = nullptr;
    std::string path, name;
    FileObj(Runtime& rt) : Object(rt, "IFile") {}
    ~FileObj() override { if (f) std::fclose(f); }
};

void FillInfo(Runtime& rt, uint32_t p, const std::string& host, const std::string& name) {
    struct stat st;
    std::vector<uint8_t> z(76, 0); rt.WriteBytes(p, z.data(), z.size());
    if (stat(host.c_str(), &st) != 0) return;
    rt.WriteU8(p, S_ISDIR(st.st_mode) ? 0x10 : 0);
    rt.WriteU32(p + 4, (uint32_t)(st.st_mtime - 315964800));
    rt.WriteU32(p + 8, (uint32_t)st.st_size);
    std::string n = name.substr(0, 63);
    rt.WriteBytes(p + 12, n.c_str(), n.size() + 1);
}

std::shared_ptr<FileObj> MakeFile(Runtime& rt, std::FILE* f, const std::string& path, const std::string& name) {
    auto o = std::make_shared<FileObj>(rt);
    o->f = f; o->path = path; o->name = name;
    FileObj* P = o.get(); Runtime* R = &rt;
    o->On("Readable", [R](Args& a) { uint32_t pfn = a.u(1), u = a.u(2); if (pfn) R->Post([R, pfn, u] { R->Call(pfn, {u}); }); return 0u; });
    o->On("Cancel", [](Args&) { return 0u; });
    o->On("Read", [R, P](Args& a) {
        std::vector<uint8_t> buf(a.u(2));
        size_t n = std::fread(buf.data(), 1, buf.size(), P->f);
        R->WriteBytes(a.u(1), buf.data(), n);
        return (uint32_t)n; });
    o->On("Write", [R, P](Args& a) {
        auto buf = R->ReadBytes(a.u(1), a.u(2));
        size_t n = std::fwrite(buf.data(), 1, buf.size(), P->f);
        std::fflush(P->f);
        return (uint32_t)n; });
    o->On("GetInfo", [R, P](Args& a) { std::fflush(P->f); FillInfo(*R, a.u(1), P->path, P->name); return (uint32_t)SUCCESS; });
    o->On("Seek", [P](Args& a) {
        int whence = a.s(1) == 0 ? SEEK_SET : a.s(1) == 1 ? SEEK_END : SEEK_CUR;
        return (uint32_t)(std::fseek(P->f, (long)a.s(2), whence) == 0 ? SUCCESS : EBADSEEKPOS); });
    o->On("Truncate", [P](Args& a) { std::fflush(P->f); return (uint32_t)(truncate(P->path.c_str(), a.u(1)) == 0 ? SUCCESS : EFAILED); });
    return o;
}
}

void InstallFiles(Runtime& rt) {
    Runtime* R = &rt;
    rt.RegisterClass(0x01001003 /*AEECLSID_FILEMGR*/, [R] {
        auto m = std::make_shared<Object>(*R, "IFileMgr");
        auto lastErr = std::make_shared<int>(0);
        auto enumList = std::make_shared<std::pair<std::vector<fs::directory_entry>, size_t>>();
        m->On("OpenFile", [R, lastErr](Args& a) {
            std::string name = a.str(1); uint32_t mode = a.u(2) & 0x7FFF;
            std::string host = R->fs()->Resolve(name, mode == 1);
            if (host.empty()) { *lastErr = EBADFILENAME; return 0u; }
            std::error_code ec;
            bool exists = fs::exists(host, ec);
            const char* fm;
            if (mode & 4) {            // _OFM_CREATE
                fs::create_directories(fs::path(host).parent_path(), ec);
                fm = exists ? "r+b" : "w+b";
            } else if (mode & 8) { fm = exists ? "a+b" : nullptr; }       // _OFM_APPEND
            else if (mode & 2) { fm = exists ? "r+b" : nullptr; }          // _OFM_READWRITE
            else fm = exists ? "rb" : nullptr;                              // _OFM_READ
            if (!fm) { *lastErr = EFILENOEXISTS; return 0u; }
            std::FILE* f = std::fopen(host.c_str(), fm);
            if (!f) { *lastErr = EFAILED; return 0u; }
            if (mode & 8) std::fseek(f, 0, SEEK_END);
            return R->NewObject(MakeFile(*R, f, host, fs::path(host).filename().string())); });
        m->On("GetInfo", [R, lastErr](Args& a) {
            std::string host = R->fs()->Resolve(a.str(1), true);
            std::error_code ec;
            if (host.empty() || !fs::exists(host, ec)) { *lastErr = EFILENOEXISTS; return (uint32_t)EFILENOEXISTS; }
            FillInfo(*R, a.u(2), host, a.str(1)); return (uint32_t)SUCCESS; });
        m->On("Test", [R](Args& a) { std::error_code ec; std::string h = R->fs()->Resolve(a.str(1), true); return (uint32_t)(!h.empty() && fs::exists(h, ec) ? SUCCESS : EFILENOEXISTS); });
        m->On("Remove", [R](Args& a) { std::error_code ec; std::string h = R->fs()->Resolve(a.str(1)); return (uint32_t)(!h.empty() && fs::remove(h, ec) ? SUCCESS : EFILENOEXISTS); });
        m->On("MkDir", [R](Args& a) { std::error_code ec; std::string h = R->fs()->Resolve(a.str(1)); if (h.empty()) return (uint32_t)EBADFILENAME; if (fs::exists(h, ec)) return (uint32_t)EFILEEXISTS; return (uint32_t)(fs::create_directories(h, ec) ? SUCCESS : EFAILED); });
        m->On("RmDir", [R](Args& a) { std::error_code ec; std::string h = R->fs()->Resolve(a.str(1)); return (uint32_t)(!h.empty() && fs::remove(h, ec) ? SUCCESS : EFAILED); });
        m->On("Rename", [R](Args& a) { std::error_code ec; std::string s = R->fs()->Resolve(a.str(1)), d = R->fs()->Resolve(a.str(2)); if (s.empty() || d.empty()) return (uint32_t)EBADFILENAME; fs::rename(s, d, ec); return (uint32_t)(ec ? EFAILED : SUCCESS); });
        m->On("GetFreeSpace", [R](Args& a) { if (a.u(1)) R->WriteU32(a.u(1), 0x800000); return 0x600000u; });
        m->On("GetLastError", [lastErr](Args&) { return (uint32_t)*lastErr; });
        m->On("EnumInit", [R, enumList](Args& a) {
            std::string dir = a.str(1); bool dirs = a.u(2) != 0;
            std::string h = dir.empty() || dir == "/" ? R->fs()->root() : R->fs()->Resolve(dir);
            enumList->first.clear(); enumList->second = 0;
            std::error_code ec;
            if (h.empty() || !fs::is_directory(h, ec)) return (uint32_t)EFILENOEXISTS;
            for (auto& e : fs::directory_iterator(h, ec)) if (e.is_directory(ec) == dirs) enumList->first.push_back(e);
            return (uint32_t)SUCCESS; });
        m->On("EnumNext", [R, enumList](Args& a) {
            if (enumList->second >= enumList->first.size()) return 0u;
            auto& e = enumList->first[enumList->second++];
            FillInfo(*R, a.u(1), e.path().string(), e.path().filename().string()); return 1u; });
        return m;
    });
}

} // namespace durendal
