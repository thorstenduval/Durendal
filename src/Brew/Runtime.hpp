// The BREW runtime: guest memory map, HLE trampolines, object model,
// timers, event dispatch and applet lifecycle.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "Core/Cpu.hpp"

namespace durendal {

// BREW error codes (AEEError.h)
enum : int32_t {
    SUCCESS = 0, EFAILED = 1, ENOMEMORY = 2, ECLASSNOTSUPPORT = 3, EBADCLASS = 10, EBADPARM = 14,
    EUNSUPPORTED = 20, EFILEEXISTS = 0x100, EFILENOEXISTS = 0x101, EBADFILENAME = 0x103,
    EBADSEEKPOS = 0x104, EFILEEOF = 0x105,
};

// Events (AEE.h)
enum : uint32_t {
    EVT_APP_START = 0, EVT_APP_STOP = 1, EVT_APP_SUSPEND = 2, EVT_APP_RESUME = 3,
    EVT_KEY = 0x100, EVT_KEY_PRESS = 0x101, EVT_KEY_RELEASE = 0x102, EVT_KEY_HELD = 0x103,
    EVT_COMMAND = 0x200, EVT_NOTIFY = 0x401, EVT_FLIP = 0x500,
};

// AVK_* virtual key codes (AEEVCodes.h)
enum : uint32_t {
    AVK_0 = 0xE021, AVK_1, AVK_2, AVK_3, AVK_4, AVK_5, AVK_6, AVK_7, AVK_8, AVK_9, AVK_STAR, AVK_POUND,
    AVK_POWER, AVK_END, AVK_SEND, AVK_CLR, AVK_UP, AVK_DOWN, AVK_LEFT, AVK_RIGHT, AVK_SELECT,
    AVK_SOFT1, AVK_SOFT2, AVK_SOFT3, AVK_SOFT4,
};

namespace mem {
constexpr uint32_t kSentinels = 0x10000000, kSentinelSize = 0x00040000;
constexpr uint32_t kExit      = 0x1003FFF0;
constexpr uint32_t kMod       = 0x20000000;
constexpr uint32_t kVtables   = 0x30000000, kVtablesSize = 0x00100000;
constexpr uint32_t kHeap      = 0x40000000, kHeapSize = 0x01000000;
constexpr uint32_t kStackTop  = 0x70100000, kStackSize = 0x00100000;
}

class Runtime;
void InstallShell(Runtime&);

// Arguments of one HLE call. u(0) is r0 ("this" for interface methods).
struct Args {
    Runtime& rt;
    uint32_t r[4];
    uint32_t sp;
    uint32_t hi = 0;  // r1 on return (64-bit results)
    uint32_t u(int i) const;
    int32_t s(int i) const { return (int32_t)u(i); }
    std::string str(int i) const;  // C string argument
};
using Fn = std::function<uint32_t(Args&)>;

class Object {
public:
    Object(Runtime& rt, const char* iface) : rt(rt), iface(iface) {}
    virtual ~Object() = default;
    void On(const char* method, Fn f) { methods[method] = std::move(f); }
    Runtime& rt;
    std::string iface;
    uint32_t guest = 0;
    int refs = 1;
    std::unordered_map<std::string, Fn> methods;
};

// Simple best-fit allocator over the guest heap.
class GuestHeap {
public:
    void Init(uint32_t base, uint32_t size);
    uint32_t Alloc(uint32_t size);
    void Free(uint32_t addr);
    uint32_t Realloc(uint32_t addr, uint32_t size, Cpu& cpu);
    uint32_t SizeOf(uint32_t addr) const;
    uint32_t free_bytes() const;
    uint32_t largest_free() const;
    uint32_t total() const { return size_; }
    uint32_t used() const { return used_; }
private:
    std::map<uint32_t, uint32_t> free_;       // addr -> size
    std::unordered_map<uint32_t, uint32_t> live_;
    uint32_t base_ = 0, size_ = 0, used_ = 0;
};

struct DeviceProfile {
    std::string name = "Generic 120x160";
    int width = 120, height = 160;
    int depth = 16;       // bits reported to the applet
    uint32_t ram = 0x400000;
};

class BarFile;
class Display;
class SoundEngine;
class FileSystem;

struct ClassInfo { uint32_t clsid = 0; std::string title; std::string mif; };

class Runtime {
public:
    explicit Runtime(DeviceProfile dev);
    ~Runtime();

    bool Init();

    // ---- guest memory ----
    Cpu& cpu() { return cpu_; }
    uint32_t ReadU32(uint32_t a) const;
    uint16_t ReadU16(uint32_t a) const;
    uint8_t ReadU8(uint32_t a) const;
    void WriteU32(uint32_t a, uint32_t v);
    void WriteU16(uint32_t a, uint16_t v);
    void WriteU8(uint32_t a, uint8_t v);
    std::string ReadCStr(uint32_t a, size_t max = 4096) const;
    std::u16string ReadWStr(uint32_t a, size_t max = 4096) const;
    void WriteBytes(uint32_t a, const void* p, size_t n);
    std::vector<uint8_t> ReadBytes(uint32_t a, size_t n) const;
    uint32_t Malloc(uint32_t n) { return heap_.Alloc(n); }
    void Free(uint32_t a) { heap_.Free(a); }
    GuestHeap& heap() { return heap_; }
    uint32_t AllocCString(const std::string& s);

    // ---- HLE ----
    uint32_t RegisterFunction(const std::string& name, Fn fn);
    uint32_t NewObject(std::shared_ptr<Object> obj);   // returns guest pointer
    Object* FindObject(uint32_t guest);
    void DestroyObject(uint32_t guest);
    uint32_t VtableFor(const std::string& iface);
    bool Instantiate(uint32_t clsid, uint32_t* out);   // IShell_CreateInstance
    void RegisterClass(uint32_t clsid, std::function<std::shared_ptr<Object>()> f) { classes_[clsid] = std::move(f); }

    // ---- guest calls (not re-entrant: call only from the main loop) ----
    uint32_t Call(uint32_t pc, std::initializer_list<uint32_t> args = {});
    bool last_call_ok() const { return last_ok_; }

    // ---- timers (ISHELL_SetTimer) ----
    int SetTimer(int32_t ms, uint32_t pfn, uint32_t user);
    int CancelTimer(uint32_t pfn, uint32_t user);
    uint32_t TimerRemaining(uint32_t pfn, uint32_t user);
    // Defer a guest callback to the next Pump (e.g. async notifications).
    void Post(std::function<void()> f) { posted_.push_back(std::move(f)); }

    // ---- applet lifecycle ----
    bool Load(const std::string& modPath, const std::string& mifPath, const std::string& dataDir);
    bool Start();
    void Stop();
    bool running() const { return running_; }
    bool paused() const { return paused_; }
    void SetPaused(bool p);
    // Run due timers + posted work. Returns ms until the next timer (or -1).
    void Pump();
    bool SendEvent(uint32_t evt, uint32_t w, uint32_t dw);
    void KeyDown(uint32_t avk);
    void KeyUp(uint32_t avk);
    void Reset();                 // restart the applet from scratch

    uint64_t NowMs() const;       // emulated uptime
    // Deterministic clock for headless runs: time only moves when advanced.
    void UseVirtualClock() { virtual_time_ = true; vnow_ = 0; }
    void AdvanceClock(uint64_t ms) { vnow_ += ms; }
    void SetSpeed(double s) { speed_ = s; }
    double speed() const { return speed_; }

    // ---- resources ----
    BarFile* Bar(const std::string& name);  // lookup relative to the applet dir (cached)
    const std::string& appDir() const { return app_dir_; }
    const std::string& dataDir() const { return data_dir_; }
    const ClassInfo& applet() const { return applet_; }
    BarFile* mif() { return mif_.get(); }

    // ---- services ----
    DeviceProfile& device() { return dev_; }
    Display* display() { return display_.get(); }
    SoundEngine* sound() { return sound_.get(); }
    FileSystem* fs() { return fs_.get(); }
    uint32_t shell() const { return shell_; }
    uint32_t applet_ptr() const { return applet_ptr_; }

    // ---- diagnostics ----
    bool verbose = false;
    bool trace_calls = false;
    std::function<void(const std::string&)> on_log;
    void Log(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
    void Fatal(const std::string& why);
    const std::string& fatal_reason() const { return fatal_; }
    std::map<std::string, uint64_t> call_counts;   // per HLE function (profiling)
    std::vector<std::string> unimplemented;
    uint64_t guest_calls = 0;
    std::function<void()> on_exit;  // applet closed itself
    // Modal UI (ISHELL_Prompt/MessageBox): return true to swallow a key before the applet sees it.
    std::function<bool(uint32_t avk, bool down)> key_filter;
    bool exit_requested = false;

private:
    friend void InstallShell(Runtime&);
    void OnSentinel(uint32_t pc);
    void SetupHelpers();
    void BuildMemoryMap();
    void ParseMif();

    DeviceProfile dev_;
    Cpu cpu_;
    GuestHeap heap_;
    struct Sentinel { std::string name; Fn fn; std::string iface, method; };
    std::vector<Sentinel> sentinels_;
    std::unordered_map<std::string, uint32_t> vtables_;
    uint32_t vt_ptr_ = mem::kVtables;
    std::unordered_map<uint32_t, std::shared_ptr<Object>> objects_;
    std::unordered_map<uint32_t, std::function<std::shared_ptr<Object>()>> classes_;

    struct Timer { uint64_t due; uint32_t pfn, user; uint64_t seq; };
    std::vector<Timer> timers_;
    uint64_t timer_seq_ = 0;
    std::vector<std::function<void()>> posted_;

    std::unique_ptr<Display> display_;
    std::unique_ptr<SoundEngine> sound_;
    std::unique_ptr<FileSystem> fs_;
    std::unordered_map<std::string, std::unique_ptr<BarFile>> bars_;
    std::unique_ptr<BarFile> mif_;

    std::string mod_path_, mif_path_, app_dir_, data_dir_;
    ClassInfo applet_;
    uint32_t shell_ = 0, module_ptr_ = 0, applet_ptr_ = 0, pfn_handle_ = 0;
    uint32_t helper_table_ = 0, mod_size_ = 0;
    bool running_ = false, paused_ = false, last_ok_ = true, mapped_ = false;
    std::string fatal_;
    uint64_t t0_ = 0, pause_started_ = 0, paused_total_ = 0;
    double speed_ = 1.0;
    uint64_t clock_base_ = 0;
    bool virtual_time_ = false;
    uint64_t vnow_ = 0;
};

} // namespace durendal
