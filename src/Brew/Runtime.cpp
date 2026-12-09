#include "Brew/Runtime.hpp"
#include "Brew/Bar.hpp"
#include "Brew/Services.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace durendal {

namespace {
struct VtblDesc { const char* name; std::vector<const char*> methods; };
const VtblDesc kVtables[] = {
#include "Brew/Vtables.inc"
};
uint64_t HostNowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
}

// ---------------------------------------------------------------- Args
uint32_t Args::u(int i) const { return i < 4 ? r[i] : rt.ReadU32(sp + 4 * (i - 4)); }
std::string Args::str(int i) const { return rt.ReadCStr(u(i)); }

// ---------------------------------------------------------------- Heap
void GuestHeap::Init(uint32_t base, uint32_t size) {
    base_ = base; size_ = size; used_ = 0; free_.clear(); live_.clear();
    free_[base] = size;
}
uint32_t GuestHeap::Alloc(uint32_t size) {
    if (size == 0) size = 1;
    size = (size + 7) & ~7u;
    auto best = free_.end();
    for (auto it = free_.begin(); it != free_.end(); ++it)
        if (it->second >= size && (best == free_.end() || it->second < best->second)) best = it;
    if (best == free_.end()) return 0;
    uint32_t addr = best->first, rem = best->second - size;
    free_.erase(best);
    if (rem) free_[addr + size] = rem;
    live_[addr] = size; used_ += size;
    return addr;
}
void GuestHeap::Free(uint32_t addr) {
    auto it = live_.find(addr);
    if (it == live_.end()) return;
    uint32_t size = it->second; used_ -= size; live_.erase(it);
    auto n = free_.emplace(addr, size).first;
    auto nx = std::next(n);
    if (nx != free_.end() && n->first + n->second == nx->first) { n->second += nx->second; free_.erase(nx); }
    if (n != free_.begin()) {
        auto pv = std::prev(n);
        if (pv->first + pv->second == n->first) { pv->second += n->second; free_.erase(n); }
    }
}
uint32_t GuestHeap::SizeOf(uint32_t a) const { auto it = live_.find(a); return it == live_.end() ? 0 : it->second; }
uint32_t GuestHeap::Realloc(uint32_t addr, uint32_t size, Cpu& cpu) {
    if (!addr) return Alloc(size);
    uint32_t old = SizeOf(addr);
    if (!old) return 0;
    if (size <= old) return addr;
    uint32_t n = Alloc(size);
    if (!n) return 0;
    std::vector<uint8_t> tmp(old);
    cpu.Read(addr, tmp.data(), old); cpu.Write(n, tmp.data(), old);
    Free(addr);
    return n;
}
uint32_t GuestHeap::free_bytes() const { return size_ - used_; }
uint32_t GuestHeap::largest_free() const {
    uint32_t m = 0; for (auto& f : free_) m = std::max(m, f.second); return m;
}

// ---------------------------------------------------------------- Runtime
Runtime::Runtime(DeviceProfile dev) : dev_(std::move(dev)) {}
Runtime::~Runtime() = default;

void Runtime::Log(const char* fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    if (on_log) on_log(buf); else std::fprintf(stderr, "%s\n", buf);
}

void Runtime::Fatal(const std::string& why) {
    if (!fatal_.empty()) return;
    fatal_ = why;
    Log("[fatal] %s", why.c_str());
    running_ = false;
    cpu_.Stop();
}

uint64_t Runtime::NowMs() const {
    if (virtual_time_) return vnow_;
    uint64_t now = paused_ ? pause_started_ : HostNowUs();
    return (uint64_t)((double)(now - t0_ - paused_total_) * speed_ / 1000.0);
}

uint32_t Runtime::ReadU32(uint32_t a) const { uint32_t v = 0; cpu_.Read(a, &v, 4); return v; }
uint16_t Runtime::ReadU16(uint32_t a) const { uint16_t v = 0; cpu_.Read(a, &v, 2); return v; }
uint8_t Runtime::ReadU8(uint32_t a) const { uint8_t v = 0; cpu_.Read(a, &v, 1); return v; }
void Runtime::WriteU32(uint32_t a, uint32_t v) { cpu_.Write(a, &v, 4); }
void Runtime::WriteU16(uint32_t a, uint16_t v) { cpu_.Write(a, &v, 2); }
void Runtime::WriteU8(uint32_t a, uint8_t v) { cpu_.Write(a, &v, 1); }
void Runtime::WriteBytes(uint32_t a, const void* p, size_t n) { if (n) cpu_.Write(a, p, n); }
std::vector<uint8_t> Runtime::ReadBytes(uint32_t a, size_t n) const {
    std::vector<uint8_t> v(n); if (n) cpu_.Read(a, v.data(), n); return v;
}
std::string Runtime::ReadCStr(uint32_t a, size_t max) const {
    std::string s;
    if (!a) return s;
    for (size_t i = 0; i < max; i++) { char c = (char)ReadU8(a + i); if (!c) break; s.push_back(c); }
    return s;
}
std::u16string Runtime::ReadWStr(uint32_t a, size_t max) const {
    std::u16string s;
    if (!a) return s;
    for (size_t i = 0; i < max; i++) { char16_t c = ReadU16(a + 2 * i); if (!c) break; s.push_back(c); }
    return s;
}
uint32_t Runtime::AllocCString(const std::string& s) {
    uint32_t p = Malloc((uint32_t)s.size() + 1);
    if (p) WriteBytes(p, s.c_str(), s.size() + 1);
    return p;
}

bool Runtime::Init() {
    if (!cpu_.Init()) return false;
    BuildMemoryMap();
    heap_.Init(mem::kHeap, mem::kHeapSize);
    cpu_.SetFaultHook([this](const std::string& what, uint32_t addr) {
        char b[160]; snprintf(b, sizeof b, "guest %s memory at 0x%08x (pc=0x%08x lr=0x%08x)", what.c_str(), addr,
            cpu_.Reg(UC_ARM_REG_PC), cpu_.Reg(UC_ARM_REG_LR));
        Fatal(b);
    });
    cpu_.HookRange(mem::kSentinels, mem::kSentinels + mem::kSentinelSize,
                   [this](uint32_t pc) { OnSentinel(pc); });
    t0_ = HostNowUs();
    display_ = std::make_unique<Display>(*this);
    sound_ = std::make_unique<SoundEngine>(*this);
    fs_ = std::make_unique<FileSystem>(*this);
    SetupHelpers();
    InstallServices(*this);
    return true;
}

void Runtime::BuildMemoryMap() {
    cpu_.Map(mem::kSentinels, mem::kSentinelSize, UC_PROT_READ | UC_PROT_EXEC | UC_PROT_WRITE);
    // Every sentinel slot is "bx lr": the hook runs the HLE function, the CPU then returns.
    std::vector<uint32_t> bx(mem::kSentinelSize / 4, 0xE12FFF1E);
    cpu_.Write(mem::kSentinels, bx.data(), mem::kSentinelSize);
    cpu_.Map(mem::kVtables, mem::kVtablesSize, UC_PROT_ALL);
    cpu_.Map(mem::kHeap, mem::kHeapSize, UC_PROT_ALL);
    cpu_.Map(mem::kStackTop - mem::kStackSize, mem::kStackSize, UC_PROT_ALL);
}

uint32_t Runtime::RegisterFunction(const std::string& name, Fn fn) {
    uint32_t idx = (uint32_t)sentinels_.size();
    sentinels_.push_back({name, std::move(fn), "", ""});
    return mem::kSentinels + idx * 4;
}

uint32_t Runtime::VtableFor(const std::string& iface) {
    auto it = vtables_.find(iface);
    if (it != vtables_.end()) return it->second;
    const VtblDesc* d = nullptr;
    for (auto& v : kVtables) if (iface == v.name) { d = &v; break; }
    if (!d) { Log("[runtime] no vtable layout for %s", iface.c_str()); return 0; }
    uint32_t addr = vt_ptr_;
    for (auto* m : d->methods) {
        uint32_t idx = (uint32_t)sentinels_.size();
        sentinels_.push_back({iface + "." + m, nullptr, iface, m});
        WriteU32(vt_ptr_, mem::kSentinels + idx * 4);
        vt_ptr_ += 4;
    }
    vtables_[iface] = addr;
    return addr;
}

uint32_t Runtime::NewObject(std::shared_ptr<Object> obj) {
    uint32_t vt = VtableFor(obj->iface);
    uint32_t p = Malloc(16);
    WriteU32(p, vt);
    WriteU32(p + 4, 0);
    obj->guest = p;
    objects_[p] = std::move(obj);
    return p;
}
Object* Runtime::FindObject(uint32_t g) { auto it = objects_.find(g); return it == objects_.end() ? nullptr : it->second.get(); }
void Runtime::DestroyObject(uint32_t g) {
    auto it = objects_.find(g);
    if (it == objects_.end()) return;
    objects_.erase(it);
    Free(g);
}

bool Runtime::Instantiate(uint32_t clsid, uint32_t* out) {
    auto it = classes_.find(clsid);
    if (it == classes_.end()) return false;
    *out = NewObject(it->second());
    return true;
}

void Runtime::OnSentinel(uint32_t pc) {
    uint32_t idx = (pc - mem::kSentinels) / 4;
    if (idx >= sentinels_.size()) { Fatal("jump to unregistered HLE slot"); return; }
    Sentinel& s = sentinels_[idx];
    Args a{*this, {cpu_.Reg(UC_ARM_REG_R0), cpu_.Reg(UC_ARM_REG_R1), cpu_.Reg(UC_ARM_REG_R2), cpu_.Reg(UC_ARM_REG_R3)},
           cpu_.Reg(UC_ARM_REG_SP)};
    uint32_t ret = 0;
    call_counts[s.name]++;
    if (s.fn) {
        ret = s.fn(a);
    } else {
        Object* o = FindObject(a.r[0]);
        const Fn* fn = nullptr;
        if (o) { auto m = o->methods.find(s.method); if (m != o->methods.end()) fn = &m->second; }
        if (fn) {
            ret = (*fn)(a);
        } else if (o && s.method == "AddRef") { ret = ++o->refs; }
        else if (o && s.method == "Release") {
            ret = --o->refs;
            if (o->refs <= 0) { ret = 0; Post([this, g = o->guest] { DestroyObject(g); }); }
        } else {
            if (std::find(unimplemented.begin(), unimplemented.end(), s.name) == unimplemented.end()) {
                unimplemented.push_back(s.name);
                Log("[hle] unimplemented %s(0x%x, 0x%x, 0x%x)%s", s.name.c_str(), a.r[0], a.r[1], a.r[2], o ? "" : " [no object]");
            }
            ret = 0;
        }
    }
    if (trace_calls) Log("[hle] %s(0x%x, 0x%x, 0x%x, 0x%x) = 0x%x", s.name.c_str(), a.r[0], a.r[1], a.r[2], a.r[3], ret);
    cpu_.SetReg(UC_ARM_REG_R0, ret);
    if (a.hi) cpu_.SetReg(UC_ARM_REG_R1, a.hi);
}

uint32_t Runtime::Call(uint32_t pc, std::initializer_list<uint32_t> args) {
    if (!fatal_.empty()) return 0;
    int reg[4] = {UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3};
    int i = 0;
    for (uint32_t a : args) { if (i < 4) cpu_.SetReg(reg[i], a); i++; }
    cpu_.SetReg(UC_ARM_REG_SP, mem::kStackTop - 16);
    cpu_.SetReg(UC_ARM_REG_LR, mem::kExit);
    std::string err;
    guest_calls++;
    if (trace_calls) { uint32_t a0 = 0, a1 = 0, a2 = 0, a3 = 0; int i = 0; for (uint32_t a : args) { (i == 0 ? a0 : i == 1 ? a1 : i == 2 ? a2 : a3) = a; i++; } Log("[call] guest 0x%08x(0x%x, 0x%x, 0x%x, 0x%x)", pc, a0, a1, a2, a3); }
    last_ok_ = cpu_.Run(pc, mem::kExit, 5'000'000, &err);
    if (!last_ok_) {
        if (fatal_.empty()) {
            char b[200]; snprintf(b, sizeof b, "guest call 0x%08x failed: %s (pc=0x%08x lr=0x%08x)", pc, err.c_str(),
                cpu_.Reg(UC_ARM_REG_PC), cpu_.Reg(UC_ARM_REG_LR));
            Fatal(b);
        }
        return 0;
    }
    return cpu_.Reg(UC_ARM_REG_R0);
}

// ---------------------------------------------------------------- timers
int Runtime::SetTimer(int32_t ms, uint32_t pfn, uint32_t user) {
    if (!pfn) { if (verbose) Log("[shell] SetTimer with a NULL callback ignored"); return EBADPARM; }
    CancelTimer(pfn, user);
    timers_.push_back({NowMs() + (uint64_t)std::max(ms, 0), pfn, user, timer_seq_++});
    return SUCCESS;
}
int Runtime::CancelTimer(uint32_t pfn, uint32_t user) {
    timers_.erase(std::remove_if(timers_.begin(), timers_.end(),
        [&](const Timer& t) { return t.pfn == pfn && (user == 0 && pfn == 0 ? true : t.user == user); }), timers_.end());
    return SUCCESS;
}
uint32_t Runtime::TimerRemaining(uint32_t pfn, uint32_t user) {
    for (auto& t : timers_) if (t.pfn == pfn && t.user == user) {
        uint64_t n = NowMs(); return t.due > n ? (uint32_t)(t.due - n) : 0;
    }
    return 0;
}

void Runtime::Pump() {
    if (!running_ || paused_) return;
    sound_->Poll();
    auto drain = [&] {
        auto work = std::move(posted_); posted_.clear();
        for (auto& f : work) f();
    };
    drain();
    // Fire every timer that is due (a handler may re-arm itself; bound the loop per pump).
    for (int guard = 0; guard < 64 && running_; guard++) {
        uint64_t now = NowMs();
        int pick = -1;
        for (int i = 0; i < (int)timers_.size(); i++)
            if (timers_[i].due <= now && (pick < 0 || timers_[i].due < timers_[pick].due ||
                (timers_[i].due == timers_[pick].due && timers_[i].seq < timers_[pick].seq))) pick = i;
        if (pick < 0) break;
        Timer t = timers_[pick];
        timers_.erase(timers_.begin() + pick);
        Call(t.pfn, {t.user});
        drain();
    }
}

// ---------------------------------------------------------------- applet
BarFile* Runtime::Bar(const std::string& name) {
    std::string key = name;
    for (auto& c : key) c = (char)tolower(c);
    auto it = bars_.find(key);
    if (it != bars_.end()) return it->second.get();
    auto b = std::make_unique<BarFile>();
    // Resource paths are relative to the applet directory; BREW paths use '/' or '\\'.
    std::string rel = name;
    std::replace(rel.begin(), rel.end(), '\\', '/');
    BarFile* out = nullptr;
    for (const fs::path& base : {fs::path(app_dir_), fs::path(app_dir_) / "..", fs::path(app_dir_) / fs::path(applet_.mif).stem()}) {
        fs::path p = base / rel;
        if (b->Load(p.string())) { out = b.get(); break; }
        // case-insensitive fallback
        std::error_code ec;
        if (fs::exists(base, ec)) for (auto& e : fs::directory_iterator(base, ec)) {
            std::string a = e.path().filename().string(), c = fs::path(rel).filename().string();
            for (auto& ch : a) ch = (char)tolower(ch);
            for (auto& ch : c) ch = (char)tolower(ch);
            if (a == c && b->Load(e.path().string())) { out = b.get(); break; }
        }
        if (out) break;
    }
    if (!out) Log("[res] cannot open resource file '%s'", name.c_str());
    bars_[key] = out ? std::move(b) : nullptr;
    return out;
}

void Runtime::ParseMif() {
    mif_ = std::make_unique<BarFile>();
    if (!mif_->Load(mif_path_)) { mif_.reset(); return; }
    // RESTYPE_BINARY (0x5000) entries start with a class id; applets are the ones in the app range.
    for (uint32_t id : mif_->Ids(0x5000)) {
        auto d = mif_->Get(0x5000, id);
        if (d && d->size() >= 4) {
            uint32_t c = (*d)[0] | ((*d)[1] << 8) | ((*d)[2] << 16) | ((uint32_t)(*d)[3] << 24);
            if (c >= 0x01000000 && c > applet_.clsid) applet_.clsid = c;
        }
    }
    if (auto s = mif_->GetString(1000)) applet_.title = *s;
}

bool Runtime::Load(const std::string& modPath, const std::string& mifPath, const std::string& dataDir) {
    mod_path_ = modPath; mif_path_ = mifPath; data_dir_ = dataDir;
    app_dir_ = fs::path(modPath).parent_path().string();
    applet_ = {};
    applet_.mif = mifPath;
    ParseMif();
    if (!applet_.clsid) { Log("[loader] could not determine applet class id from %s", mifPath.c_str()); return false; }
    if (applet_.title.empty()) applet_.title = fs::path(modPath).stem().string();
    fs_->SetRoot(dataDir);

    std::FILE* f = std::fopen(modPath.c_str(), "rb");
    if (!f) { Log("[loader] cannot open %s", modPath.c_str()); return false; }
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> img(n);
    if (std::fread(img.data(), 1, n, f) != (size_t)n) { std::fclose(f); return false; }
    std::fclose(f);
    mod_size_ = (uint32_t)((n + 8 + 0xFFFF + 0x100000) & ~0xFFFFu);
    if (!mapped_) { cpu_.Map(mem::kMod, mod_size_, UC_PROT_ALL); mapped_ = true; }
    uint32_t ver = 0x00010000;
    cpu_.Write(mem::kMod, &ver, 4);
    cpu_.Write(mem::kMod + 4, &helper_table_, 4);
    cpu_.Write(mem::kMod + 8, img.data(), n);
    Log("[loader] %s: %ld bytes, class id 0x%08X, title '%s'", fs::path(modPath).filename().c_str(), n, applet_.clsid, applet_.title.c_str());
    return true;
}

bool Runtime::Start() {
    fatal_.clear();
    running_ = true; paused_ = false; paused_total_ = 0; t0_ = HostNowUs();
    uint32_t pp = Malloc(8);
    WriteU32(pp, 0); WriteU32(pp + 4, 0);
    uint32_t rc = Call(mem::kMod + 8, {shell_, 0, pp});
    module_ptr_ = ReadU32(pp);
    if (!running_ || rc != SUCCESS || !module_ptr_) { Log("[loader] AEEMod_Load failed (%d)", (int32_t)rc); running_ = false; return false; }
    uint32_t vt = ReadU32(module_ptr_);
    uint32_t create = ReadU32(vt + 8);
    uint32_t r = Call(create, {module_ptr_, shell_, applet_.clsid, pp + 4});
    applet_ptr_ = ReadU32(pp + 4);
    if (r != SUCCESS || !applet_ptr_) { Log("[loader] IModule_CreateInstance failed (%d)", (int32_t)r); running_ = false; return false; }
    pfn_handle_ = ReadU32(ReadU32(applet_ptr_) + 8);
    Log("[loader] applet instance at 0x%08x, HandleEvent at 0x%08x", applet_ptr_, pfn_handle_);

    uint32_t as = Malloc(32);
    WriteU32(as, 0); WriteU32(as + 4, applet_.clsid); WriteU32(as + 8, display_->guest());
    WriteU16(as + 12, 0); WriteU16(as + 14, 0); WriteU16(as + 16, dev_.width); WriteU16(as + 18, dev_.height);
    bool ok = SendEvent(EVT_APP_START, 0, as);
    if (!ok) Log("[loader] applet did not handle EVT_APP_START");
    return running_;
}

void Runtime::Stop() {
    if (!running_) return;
    if (applet_ptr_ && pfn_handle_) { SendEvent(EVT_APP_STOP, 0, 0); }
    running_ = false;
    sound_->StopAll();
}

bool Runtime::SendEvent(uint32_t evt, uint32_t w, uint32_t dw) {
    if (!applet_ptr_ || !pfn_handle_ || !fatal_.empty()) return false;
    bool r = Call(pfn_handle_, {applet_ptr_, evt, w, dw}) != 0;
    return r;
}

void Runtime::KeyDown(uint32_t avk) {
    if (!running_ || paused_) return;
    if (key_filter && key_filter(avk, true)) return;
    SendEvent(EVT_KEY_PRESS, avk, 0);
    SendEvent(EVT_KEY, avk, 0);
}
void Runtime::KeyUp(uint32_t avk) {
    if (!running_ || paused_) return;
    if (key_filter && key_filter(avk, false)) return;
    SendEvent(EVT_KEY_RELEASE, avk, 0);
}

void Runtime::SetPaused(bool p) {
    if (p == paused_) return;
    if (p) { pause_started_ = HostNowUs(); paused_ = true; sound_->SetPaused(true); }
    else {
        // Timers keep their remaining time because NowMs excludes the paused interval.
        paused_total_ += HostNowUs() - pause_started_; paused_ = false; sound_->SetPaused(false);
    }
}

void Runtime::Reset() {
    Stop();
    bars_.clear(); timers_.clear(); posted_.clear();
    objects_.clear();
    key_filter = nullptr;
    heap_.Init(mem::kHeap, mem::kHeapSize);
    display_->Reset();
    InstallServices(*this);
    std::string mod = mod_path_, mif = mif_path_, data = data_dir_;
    if (Load(mod, mif, data)) Start();
}

void InstallServices(Runtime& rt) {
    InstallDisplay(rt);
    InstallFiles(rt);
    InstallSound(rt);
    InstallMisc(rt);
    InstallGraphics(rt);
    InstallControls(rt);
    InstallDatabase(rt);
    InstallShell(rt);
}

} // namespace durendal
