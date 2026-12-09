// IDBMgr / IDatabase / IDBRecord: small persistent record databases in <data dir>/db/.
#include "Brew/Runtime.hpp"
#include "Brew/Services.hpp"
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace durendal {

namespace {
struct Field { uint32_t type = 0, name = 0; std::vector<uint8_t> data; };
struct Record { uint16_t id = 0; std::vector<Field> fields; };
struct Db {
    std::string path;
    std::vector<Record> recs;
    uint16_t nextId = 1;
    size_t cursor = 0;
    void Save() {
        std::error_code ec; fs::create_directories(fs::path(path).parent_path(), ec);
        std::FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
        auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
        w32(0x44424431); w32(nextId); w32((uint32_t)recs.size());
        for (auto& r : recs) { w32(r.id); w32((uint32_t)r.fields.size());
            for (auto& fl : r.fields) { w32(fl.type); w32(fl.name); w32((uint32_t)fl.data.size()); std::fwrite(fl.data.data(), 1, fl.data.size(), f); } }
        std::fclose(f);
    }
    bool Load() {
        std::FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return false;
        auto r32 = [&]() { uint32_t v = 0; if (std::fread(&v, 4, 1, f) != 1) v = 0; return v; };
        if (r32() != 0x44424431) { std::fclose(f); return false; }
        nextId = (uint16_t)r32(); uint32_t n = r32();
        for (uint32_t i = 0; i < n; i++) { Record r; r.id = (uint16_t)r32(); uint32_t nf = r32();
            for (uint32_t k = 0; k < nf; k++) { Field fl; fl.type = r32(); fl.name = r32(); uint32_t len = r32(); fl.data.resize(len); if (len && std::fread(fl.data.data(), 1, len, f) != len) break; r.fields.push_back(std::move(fl)); }
            recs.push_back(std::move(r)); }
        std::fclose(f); return true;
    }
};

std::vector<Field> ReadFields(Runtime& R, uint32_t p, int n) {
    std::vector<Field> v;
    for (int i = 0; i < n; i++) {   // AEEDBField: type(4) name(4) len(2)+pad(2) ptr(4)
        uint32_t b = p + 16 * i; Field f;
        f.type = R.ReadU32(b); f.name = R.ReadU32(b + 4);
        f.data = R.ReadBytes(R.ReadU32(b + 12), R.ReadU16(b + 8));
        v.push_back(std::move(f));
    }
    return v;
}

uint32_t MakeRecordObj(Runtime& R, std::shared_ptr<Db> db, uint16_t id) {
    auto o = std::make_shared<Object>(R, "IDBRecord");
    auto cur = std::make_shared<size_t>(0);
    auto bufs = std::make_shared<std::vector<uint32_t>>();   // guest copies handed out to the applet
    Runtime* RT = &R;
    auto rec = [db, id]() -> Record* { for (auto& r : db->recs) if (r.id == id) return &r; return nullptr; };
    auto stash = [RT, bufs](const std::vector<uint8_t>& d) {
        uint32_t p = RT->Malloc((uint32_t)d.size() + 2); if (!p) return 0u;
        RT->WriteBytes(p, d.data(), d.size()); RT->WriteU16(p + (uint32_t)d.size(), 0); bufs->push_back(p); return p; };
    o->On("Reset", [cur](Args&) { *cur = 0; return 0u; });
    o->On("GetID", [id](Args&) { return (uint32_t)id; });
    o->On("Update", [RT, db, rec](Args& a) { Record* r = rec(); if (!r) return (uint32_t)EFAILED; r->fields = ReadFields(*RT, a.u(1), a.s(2)); db->Save(); return (uint32_t)SUCCESS; });
    o->On("Remove", [db, id](Args&) { for (size_t i = 0; i < db->recs.size(); i++) if (db->recs[i].id == id) { db->recs.erase(db->recs.begin() + i); db->Save(); return (uint32_t)SUCCESS; } return (uint32_t)EFAILED; });
    o->On("NextField", [RT, rec, cur](Args& a) {
        Record* r = rec(); if (!r || *cur >= r->fields.size()) return 0u;
        auto& f = r->fields[(*cur)++];
        if (a.u(1)) RT->WriteU32(a.u(1), f.name); if (a.u(2)) RT->WriteU16(a.u(2), (uint16_t)f.data.size());
        return f.type; });
    o->On("GetField", [RT, rec, cur, stash](Args& a) {
        Record* r = rec(); if (!r || *cur >= r->fields.size()) return 0u;
        auto& f = r->fields[(*cur)++];
        if (a.u(1)) RT->WriteU32(a.u(1), f.name); if (a.u(2)) RT->WriteU32(a.u(2), f.type); if (a.u(3)) RT->WriteU16(a.u(3), (uint16_t)f.data.size());
        return stash(f.data); });
    o->On("GetFieldWord", [RT, rec, cur](Args& a) {
        Record* r = rec(); if (!r || *cur >= r->fields.size()) return 0u; auto& f = r->fields[(*cur)++];
        uint16_t v = 0; memcpy(&v, f.data.data(), std::min<size_t>(2, f.data.size())); RT->WriteU16(a.u(1), v); return 1u; });
    o->On("GetFieldDWord", [RT, rec, cur](Args& a) {
        Record* r = rec(); if (!r || *cur >= r->fields.size()) return 0u; auto& f = r->fields[(*cur)++];
        uint32_t v = 0; memcpy(&v, f.data.data(), std::min<size_t>(4, f.data.size())); RT->WriteU32(a.u(1), v); return 1u; });
    o->On("GetFieldString", [rec, cur, stash](Args&) {
        Record* r = rec(); if (!r || *cur >= r->fields.size()) return 0u; return stash(r->fields[(*cur)++].data); });
    return R.NewObject(o);
}

uint32_t MakeDbObj(Runtime& R, std::shared_ptr<Db> db) {
    auto o = std::make_shared<Object>(R, "IDatabase");
    Runtime* RT = &R;
    o->On("GetRecordCount", [db](Args&) { return (uint32_t)db->recs.size(); });
    o->On("Reset", [db](Args&) { db->cursor = 0; return 0u; });
    o->On("GetNextRecord", [RT, db](Args&) { if (db->cursor >= db->recs.size()) return 0u; return MakeRecordObj(*RT, db, db->recs[db->cursor++].id); });
    o->On("GetRecordByID", [RT, db](Args& a) { for (auto& r : db->recs) if (r.id == (uint16_t)a.u(1)) return MakeRecordObj(*RT, db, r.id); return 0u; });
    o->On("CreateRecord", [RT, db](Args& a) {
        Record r; r.id = db->nextId++; r.fields = ReadFields(*RT, a.u(1), a.s(2));
        uint16_t id = r.id; db->recs.push_back(std::move(r)); db->Save(); return MakeRecordObj(*RT, db, id); });
    return R.NewObject(o);
}
}

void InstallDatabase(Runtime& rt) {
    Runtime* R = &rt;
    auto open = std::make_shared<std::map<std::string, std::shared_ptr<Db>>>();
    rt.RegisterClass(0x01001008 /*AEECLSID_DBMGR*/, [R, open] {
        auto m = std::make_shared<Object>(*R, "IDBMgr");
        auto resolve = [R](const std::string& n) { return R->fs()->Resolve("db/" + n); };
        m->On("OpenDatabase", [R, open, resolve](Args& a) {
            std::string name = a.str(1); std::string path = resolve(name);
            if (path.empty()) return 0u;
            auto it = open->find(path); std::shared_ptr<Db> db;
            if (it != open->end()) db = it->second;
            else {
                db = std::make_shared<Db>(); db->path = path;
                if (!db->Load()) { if (!(a.u(2) & 1)) return 0u; db->Save(); }
                (*open)[path] = db;
            }
            return MakeDbObj(*R, db); });
        m->On("Remove", [open, resolve](Args& a) { std::string p = resolve(a.str(1)); open->erase(p); std::error_code ec; return (uint32_t)(!p.empty() && fs::remove(p, ec) ? SUCCESS : EFAILED); });
        return m;
    });
}

} // namespace durendal
