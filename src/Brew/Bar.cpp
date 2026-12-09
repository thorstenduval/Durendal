#include "Brew/Bar.hpp"
#include <cstdio>
#include <cstring>

namespace durendal {
namespace {
uint16_t R16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t R32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint64_t Key(uint16_t t, uint32_t id) { return ((uint64_t)t << 32) | id; }
}

bool BarFile::Load(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> b(n > 0 ? n : 0);
    bool ok = n >= 32 && std::fread(b.data(), 1, n, f) == (size_t)n;
    std::fclose(f);
    if (!ok || b[0] != 0x11) return false;
    // header: type(1) pad(1) ver(2) oldver(2) nMap(2) mapOff(4) mapSize(4) offTblOff(4) nOff(4) dataOff(4) dataSize(4)
    uint16_t nmap = R16(&b[6]);
    uint32_t mapoff = R32(&b[8]), tbloff = R32(&b[16]), noff = R32(&b[20]);
    if ((uint64_t)mapoff + nmap * 8ull > (uint64_t)n || (uint64_t)tbloff + noff * 4ull > (uint64_t)n) return false;
    std::vector<uint32_t> offs(noff);
    for (uint32_t i = 0; i < noff; i++) offs[i] = R32(&b[tbloff + i * 4]);
    for (uint16_t i = 0; i < nmap; i++) {
        const uint8_t* e = &b[mapoff + i * 8];
        uint16_t type = R16(e), first = R16(e + 2), add = R16(e + 4), idx = R16(e + 6);
        for (uint32_t j = 0; j <= add; j++) {
            uint32_t oi = idx + j;
            if (oi >= noff) break;
            uint32_t o = offs[oi], nx = oi + 1 < noff ? offs[oi + 1] : (uint32_t)n;
            if (o > (uint32_t)n || nx > (uint32_t)n || o > nx) continue;
            res_[Key(type, first + j)] = std::vector<uint8_t>(b.begin() + o, b.begin() + nx);
        }
    }
    path_ = path;
    return true;
}

const std::vector<uint8_t>* BarFile::Get(uint16_t type, uint32_t id) const {
    auto it = res_.find(Key(type, id));
    return it == res_.end() ? nullptr : &it->second;
}
const std::vector<uint8_t>* BarFile::GetAny(uint32_t id, uint16_t* type) const {
    for (auto& kv : res_) if ((uint32_t)kv.first == id) { if (type) *type = (uint16_t)(kv.first >> 32); return &kv.second; }
    return nullptr;
}
std::vector<uint32_t> BarFile::Ids(uint16_t type) const {
    std::vector<uint32_t> v;
    for (auto& kv : res_) if ((uint16_t)(kv.first >> 32) == type) v.push_back((uint32_t)kv.first);
    return v;
}

std::optional<std::u16string> BarFile::GetWString(uint32_t id) const {
    auto* d = Get(RESTYPE_STRING, id);
    if (!d) return std::nullopt;
    std::u16string s;
    if (d->size() >= 2 && (*d)[0] == 0xFF && (*d)[1] == 0xFE) {
        for (size_t i = 2; i + 1 < d->size(); i += 2) s.push_back((char16_t)R16(&(*d)[i]));
    } else {
        for (uint8_t c : *d) s.push_back(c);
    }
    while (!s.empty() && s.back() == 0) s.pop_back();
    return s;
}
std::optional<std::string> BarFile::GetString(uint32_t id) const {
    auto w = GetWString(id);
    return w ? std::optional<std::string>(Utf16ToUtf8(*w)) : std::nullopt;
}

bool BarFile::Unblob(const std::vector<uint8_t>& blob, const uint8_t** data, size_t* size, std::string* mime) {
    if (blob.size() < 3) return false;
    size_t off = blob[0];
    if (off >= blob.size() || off < 3) return false;
    if (mime) { mime->assign((const char*)&blob[2], strnlen((const char*)&blob[2], off - 2)); }
    *data = blob.data() + off; *size = blob.size() - off;
    return true;
}

std::string Utf16ToUtf8(const std::u16string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size()) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        if (c < 0x80) o.push_back((char)c);
        else if (c < 0x800) { o.push_back((char)(0xC0 | c >> 6)); o.push_back((char)(0x80 | (c & 63))); }
        else if (c < 0x10000) { o.push_back((char)(0xE0 | c >> 12)); o.push_back((char)(0x80 | (c >> 6 & 63))); o.push_back((char)(0x80 | (c & 63))); }
        else { o.push_back((char)(0xF0 | c >> 18)); o.push_back((char)(0x80 | (c >> 12 & 63))); o.push_back((char)(0x80 | (c >> 6 & 63))); o.push_back((char)(0x80 | (c & 63))); }
    }
    return o;
}
std::u16string Utf8ToUtf16(const std::string& s) {
    std::u16string o;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = s[i]; uint32_t cp; int n;
        if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else { cp = c & 7; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 63);
        i += n;
        if (cp >= 0x10000) { cp -= 0x10000; o.push_back((char16_t)(0xD800 + (cp >> 10))); o.push_back((char16_t)(0xDC00 + (cp & 1023))); }
        else o.push_back((char16_t)cp);
    }
    return o;
}

} // namespace durendal
