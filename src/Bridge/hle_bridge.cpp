#include "Bridge/hle_bridge.h"
#include "Cpu/unicorn_cpu.h"
#include "Loader/bar_parser.h"
#include <SDL.h>
#include <filesystem>
namespace fs = std::filesystem;
#include <cstdio>
#include <cstring>
#include <iostream>
#include <chrono>
#include <random>

#include <sys/stat.h>

namespace durendal {

static const uint8_t font5x7[96][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // space
    {0x00, 0x00, 0x4f, 0x00, 0x00}, // !
    {0x00, 0x07, 0x00, 0x07, 0x00}, // "
    {0x14, 0x7f, 0x14, 0x7f, 0x14}, // #
    {0x24, 0x2a, 0x7f, 0x2a, 0x12}, // $
    {0x23, 0x13, 0x08, 0x64, 0x62}, // %
    {0x36, 0x49, 0x55, 0x22, 0x50}, // &
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '\''
    {0x00, 0x1c, 0x22, 0x41, 0x00}, // (
    {0x00, 0x41, 0x22, 0x1c, 0x00}, // )
    {0x14, 0x08, 0x3e, 0x08, 0x14}, // *
    {0x08, 0x08, 0x3e, 0x08, 0x08}, // +
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ,
    {0x08, 0x08, 0x08, 0x08, 0x08}, // -
    {0x00, 0x60, 0x60, 0x00, 0x00}, // .
    {0x20, 0x10, 0x08, 0x04, 0x02}, // /
    {0x3e, 0x51, 0x49, 0x45, 0x3e}, // 0
    {0x00, 0x42, 0x7f, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4b, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7f, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3c, 0x4a, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1e}, // 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, // :
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ;
    {0x08, 0x14, 0x22, 0x41, 0x00}, // <
    {0x14, 0x14, 0x14, 0x14, 0x14}, // =
    {0x00, 0x41, 0x22, 0x14, 0x08}, // >
    {0x02, 0x01, 0x51, 0x09, 0x06}, // ?
    {0x32, 0x49, 0x79, 0x41, 0x3e}, // @
    {0x7e, 0x11, 0x11, 0x11, 0x7e}, // A
    {0x7f, 0x49, 0x49, 0x49, 0x36}, // B
    {0x3e, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7f, 0x41, 0x41, 0x22, 0x1c}, // D
    {0x7f, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7f, 0x09, 0x09, 0x09, 0x01}, // F
    {0x3e, 0x41, 0x49, 0x49, 0x7a}, // G
    {0x7f, 0x08, 0x08, 0x08, 0x7f}, // H
    {0x00, 0x41, 0x7f, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3f, 0x01}, // J
    {0x7f, 0x08, 0x14, 0x22, 0x41}, // K
    {0x7f, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7f, 0x02, 0x0c, 0x02, 0x7f}, // M
    {0x7f, 0x04, 0x08, 0x10, 0x7f}, // N
    {0x3e, 0x41, 0x41, 0x41, 0x3e}, // O
    {0x7f, 0x09, 0x09, 0x09, 0x06}, // P
    {0x3e, 0x41, 0x51, 0x21, 0x5e}, // Q
    {0x7f, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7f, 0x01, 0x01}, // T
    {0x3f, 0x40, 0x40, 0x40, 0x3f}, // U
    {0x1f, 0x20, 0x40, 0x20, 0x1f}, // V
    {0x3f, 0x40, 0x38, 0x40, 0x3f}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
    {0x61, 0x51, 0x49, 0x45, 0x43}, // Z
    {0x00, 0x7f, 0x41, 0x41, 0x00}, // [
    {0x02, 0x04, 0x08, 0x10, 0x20}, // \.
    {0x00, 0x41, 0x41, 0x7f, 0x00}, // ]
    {0x04, 0x02, 0x01, 0x02, 0x04}, // ^
    {0x40, 0x40, 0x40, 0x40, 0x40}, // _
    {0x00, 0x01, 0x02, 0x04, 0x00}, // `
    {0x20, 0x54, 0x54, 0x54, 0x78}, // a
    {0x7f, 0x48, 0x44, 0x44, 0x38}, // b
    {0x38, 0x44, 0x44, 0x44, 0x20}, // c
    {0x38, 0x44, 0x44, 0x48, 0x7f}, // d
    {0x38, 0x54, 0x54, 0x54, 0x18}, // e
    {0x08, 0x7e, 0x09, 0x01, 0x02}, // f
    {0x0c, 0x52, 0x52, 0x52, 0x3e}, // g
    {0x7f, 0x08, 0x04, 0x04, 0x78}, // h
    {0x00, 0x44, 0x7d, 0x40, 0x00}, // i
    {0x20, 0x40, 0x44, 0x3d, 0x00}, // j
    {0x7f, 0x10, 0x28, 0x44, 0x00}, // k
    {0x00, 0x41, 0x7f, 0x40, 0x00}, // l
    {0x7c, 0x04, 0x18, 0x04, 0x78}, // m
    {0x7c, 0x08, 0x04, 0x04, 0x78}, // n
    {0x38, 0x44, 0x44, 0x44, 0x38}, // o
    {0x7c, 0x14, 0x14, 0x14, 0x08}, // p
    {0x08, 0x14, 0x14, 0x18, 0x7c}, // q
    {0x7c, 0x08, 0x04, 0x04, 0x08}, // r
    {0x48, 0x54, 0x54, 0x54, 0x20}, // s
    {0x04, 0x3f, 0x44, 0x40, 0x20}, // t
    {0x3c, 0x40, 0x40, 0x20, 0x7c}, // u
    {0x1c, 0x20, 0x40, 0x20, 0x1c}, // v
    {0x3c, 0x40, 0x30, 0x40, 0x3c}, // w
    {0x44, 0x28, 0x10, 0x28, 0x44}, // x
    {0x0c, 0x50, 0x50, 0x50, 0x3c}, // y
    {0x44, 0x64, 0x54, 0x4c, 0x44}, // z
    {0x00, 0x08, 0x36, 0x41, 0x00}, // {
    {0x00, 0x00, 0x7f, 0x00, 0x00}, // |
    {0x00, 0x41, 0x36, 0x08, 0x00}, // }
    {0x08, 0x0c, 0x0e, 0x0c, 0x08}, // ~
    {0x00, 0x00, 0x00, 0x00, 0x00}  // DEL / unknown
};

void HleBridge::DrawChar(char c, int x, int y, uint32_t color) {
    if (c < 32 || c > 127) c = 127;
    uint32_t idx = c - 32;
    for (int col = 0; col < 5; ++col) {
        uint8_t line = font5x7[idx][col];
        for (int row = 0; row < 7; ++row) {
            if (line & (1 << row)) {
                int px = x + col;
                int py = y + row;
                if (px >= 0 && px < 120 && py >= 0 && py < 160) {
                    fb_[py * 120 + px] = color;
                }
            }
        }
    }
}

// --- GuestHeap Implementation ---

GuestHeap::GuestHeap(uint32_t base, uint32_t size) {
    free_blocks_.push_back({base, size});
}

uint32_t GuestHeap::Malloc(uint32_t size) {
    if (size == 0) return 0;
    uint32_t aligned_size = (size + 7) & ~7u; // 8-byte alignment

    for (auto it = free_blocks_.begin(); it != free_blocks_.end(); ++it) {
        if (it->size >= aligned_size) {
            uint32_t addr = it->addr;
            if (it->size > aligned_size) {
                it->addr += aligned_size;
                it->size -= aligned_size;
            } else {
                free_blocks_.erase(it);
            }
            allocated_[addr] = aligned_size;
            return addr;
        }
    }
    std::cerr << "[heap] OUT OF MEMORY trying to allocate " << size << " bytes!" << std::endl;
    return 0;
}

void GuestHeap::Free(uint32_t addr) {
    if (addr == 0) return;
    auto it = allocated_.find(addr);
    if (it == allocated_.end()) {
        std::cerr << "[heap] warning: freeing unallocated or invalid address 0x" << std::hex << addr << std::dec << std::endl;
        return;
    }

    uint32_t size = it->second;
    allocated_.erase(it);

    free_blocks_.push_back({addr, size});
    Merge();
}

uint32_t GuestHeap::Realloc(uint32_t addr, uint32_t size) {
    if (addr == 0) return Malloc(size);
    if (size == 0) {
        Free(addr);
        return 0;
    }

    auto it = allocated_.find(addr);
    if (it == allocated_.end()) {
        return Malloc(size);
    }

    uint32_t old_size = it->second;
    uint32_t aligned_size = (size + 7) & ~7u;

    if (aligned_size <= old_size) {
        if (old_size - aligned_size >= 8) {
            it->second = aligned_size;
            free_blocks_.push_back({addr + aligned_size, old_size - aligned_size});
            Merge();
        }
        return addr;
    }

    // Allocate new block, caller will copy and free.
    return 0; // Handled in bridge
}

uint32_t GuestHeap::GetFreeSize() const {
    uint32_t total = 0;
    for (const auto& block : free_blocks_) {
        total += block.size;
    }
    return total;
}

uint32_t GuestHeap::GetAllocatedSize(uint32_t addr) const {
    auto it = allocated_.find(addr);
    return it == allocated_.end() ? 0u : it->second;
}

void GuestHeap::Merge() {
    std::sort(free_blocks_.begin(), free_blocks_.end(), [](const Block& a, const Block& b) {
        return a.addr < b.addr;
    });

    for (size_t i = 0; i + 1 < free_blocks_.size();) {
        if (free_blocks_[i].addr + free_blocks_[i].size == free_blocks_[i+1].addr) {
            free_blocks_[i].size += free_blocks_[i+1].size;
            free_blocks_.erase(free_blocks_.begin() + i + 1);
        } else {
            ++i;
        }
    }
}


// --- HleBridge Implementation ---

HleBridge::HleBridge(ArmCpu& cpu) : cpu_(cpu), fb_(120 * 160, 0x000000FFu) { // Initialize with black pixels
    heap_ = std::make_unique<GuestHeap>(0x40000000, 128ull * 1024 * 1024); // 128 MB heap
}

HleBridge::~HleBridge() {
    for (auto* surface : images_) {
        if (surface) {
            SDL_FreeSurface(surface);
        }
    }
    for (auto* f : files_) {
        if (f) {
            std::fclose(f);
        }
    }
}

bool HleBridge::LoadBar(const std::string& path) {
    fs::path p(path);
    res_folder_ = p.parent_path().string();
    std::string filename = p.filename().string();

    auto bar = std::make_shared<BarParser>();
    if (bar->Load(path)) {
        bar_cache_[filename] = bar;
        std::printf("[bridge] Loaded game resource BAR: %s (folder: %s)\n", path.c_str(), res_folder_.c_str());
        return true;
    }
    return false;
}

void HleBridge::SetSdl(SDL_Window* win, SDL_Renderer* ren, SDL_Texture* tex) {
    sdl_win_ = win;
    sdl_ren_ = ren;
    sdl_tex_ = tex;
}

void HleBridge::PollTimers() {
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    std::vector<GuestTimer> expired;
    for (auto it = timers_.begin(); it != timers_.end(); ) {
        if (now >= static_cast<int64_t>(it->expiration)) {
            expired.push_back(*it);
            it = timers_.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto& timer : expired) {
        if (timer.pfn == 0) continue;

        if (verbose_) {
            std::printf("[HLE] Timer Fire: pfn = 0x%08X, pUser = 0x%08X\n", timer.pfn, timer.pUser);
        }
        cpu_.SetReg(UC_ARM_REG_R0, timer.pUser);
        constexpr uint32_t kExitSentinel = 0xFFFFFFF0;
        cpu_.SetReg(UC_ARM_REG_LR, kExitSentinel);

        // Run guest CPU to execute timer callback
        if (!cpu_.Run(timer.pfn, kExitSentinel)) {
            std::cerr << "[HLE] Error during timer callback execution: " << cpu_.last_error() << std::endl;
        }
    }
}

bool HleBridge::Setup() {
    // Map HLE Sentinel range (Read/Write/Execute — we plant real BX LR instructions here)
    if (!cpu_.Map(0x10000000, 0x10000000, UC_PROT_ALL)) {
        std::cerr << "hle_bridge: failed to map sentinel range: " << cpu_.last_error() << std::endl;
        return false;
    }

    // Map HLE Objects range (Read/Write)
    if (!cpu_.Map(0x30000000, 0x00100000, UC_PROT_READ | UC_PROT_WRITE)) {
        std::cerr << "hle_bridge: failed to map HLE objects segment: " << cpu_.last_error() << std::endl;
        return false;
    }

    // Map Stack range (Read/Write)
    if (!cpu_.Map(0x70000000, 0x00100000, UC_PROT_READ | UC_PROT_WRITE)) {
        std::cerr << "hle_bridge: failed to map stack segment: " << cpu_.last_error() << std::endl;
        return false;
    }

    // Map Heap range (Read/Write)
    if (!cpu_.Map(0x40000000, 128ull * 1024 * 1024, UC_PROT_READ | UC_PROT_WRITE)) {
        std::cerr << "hle_bridge: failed to map heap segment: " << cpu_.last_error() << std::endl;
        return false;
    }

    // Configure stack pointer (SP) to top of stack
    cpu_.SetReg(UC_ARM_REG_SP, 0x700FFF00);

    // Install Unicorn code execution hook over HLE Sentinel range
    uc_hook h;
    uc_err err = uc_hook_add(cpu_.raw(), &h, UC_HOOK_CODE,
                             reinterpret_cast<void*>(&HleBridge::OnCodeHook), this,
                             0x10000000, 0x1FFFFFFF);
    if (err != UC_ERR_OK) {
        std::cerr << "hle_bridge: failed to register code hook: " << uc_strerror(err) << std::endl;
        return false;
    }

    return true;
}

void HleBridge::OnCodeHook(void*, uint64_t addr, uint32_t, void* user) {
    auto* self = static_cast<HleBridge*>(user);
    self->HandleCodeHook(addr);
}

void HleBridge::HandleCodeHook(uint64_t addr) {
    uint32_t a = static_cast<uint32_t>(addr);
    auto it = sentinels_.find(a);
    if (it == sentinels_.end()) {
        std::cerr << "[HLE] warning: trapped unregistered sentinel address 0x" << std::hex << a << std::dec << std::endl;
        cpu_.SetReg(UC_ARM_REG_R0, 0);
        ForceReturn();
        return;
    }

    // AAPCS: read arguments r0-r3
    std::vector<uint32_t> args;
    args.push_back(cpu_.GetReg(UC_ARM_REG_R0));
    args.push_back(cpu_.GetReg(UC_ARM_REG_R1));
    args.push_back(cpu_.GetReg(UC_ARM_REG_R2));
    args.push_back(cpu_.GetReg(UC_ARM_REG_R3));

    // Also read first 16 stack arguments just in case
    uint32_t sp = cpu_.GetReg(UC_ARM_REG_SP);
    for (int i = 0; i < 16; ++i) {
        uint32_t stack_val = 0;
        cpu_.Read(sp + i * 4, &stack_val, sizeof(stack_val));
        args.push_back(stack_val);
    }

    if (verbose_) {
        std::printf("[HLE] Call: %s(0x%08x, 0x%08x, 0x%08x, 0x%08x)\n",
                    it->second.name.c_str(), args[0], args[1], args[2], args[3]);
    }

    // Call the native handler
    uint64_t ret = it->second.handler(args);

    cpu_.SetReg(UC_ARM_REG_R0, static_cast<uint32_t>(ret & 0xFFFFFFFFu));
    if (it->second.name == "AEEHelper_f_op") {
        cpu_.SetReg(UC_ARM_REG_R1, static_cast<uint32_t>(ret >> 32));
    }

    // The sentinel address holds a real ARM `BX LR` instruction planted by Register().
    // Let Unicorn execute it naturally — that gets the ARM/Thumb interworking right
    // via the CPU's own mode-switch on LR bit 0, avoiding any PC/CPSR fiddling here.
}

void HleBridge::ForceReturn() {
    uint32_t lr = cpu_.GetReg(UC_ARM_REG_LR);
    uint32_t cpsr = cpu_.GetReg(UC_ARM_REG_CPSR);
    if (lr & 1u) {
        cpu_.SetReg(UC_ARM_REG_PC, lr & ~1u);
        cpu_.SetReg(UC_ARM_REG_CPSR, cpsr | (1u << 5)); // Switch to Thumb
    } else {
        cpu_.SetReg(UC_ARM_REG_PC, lr);
        cpu_.SetReg(UC_ARM_REG_CPSR, cpsr & ~(1u << 5)); // Switch to ARM
    }
}

uint32_t HleBridge::Register(const std::string& name, HleHandler handler) {
    uint32_t addr = next_sentinel_addr_;
    next_sentinel_addr_ += 4;
    sentinels_[addr] = {name, handler};
    // Plant `BX LR` (ARM, 0xE12FFF1E) at the sentinel address so Unicorn returns
    // to the caller naturally after the code hook runs.
    uint32_t bx_lr = 0xE12FFF1Eu;
    cpu_.Write(addr, &bx_lr, sizeof(bx_lr));
    return addr;
}

uint32_t HleBridge::ScratchAlloc(uint32_t size) {
    uint32_t aligned = (size + 3) & ~3u; // 4-byte alignment
    uint32_t addr = scratch_ptr_;
    scratch_ptr_ += aligned;
    return addr;
}

// Memory R/W helpers
void HleBridge::WriteU32(uint32_t addr, uint32_t val) {
    cpu_.Write(addr, &val, sizeof(val));
}

uint32_t HleBridge::ReadU32(uint32_t addr) {
    uint32_t val = 0;
    cpu_.Read(addr, &val, sizeof(val));
    return val;
}

std::string HleBridge::ReadStr(uint32_t addr) {
    if (addr == 0) return "";
    std::string s;
    char c = 0;
    uint32_t cur = addr;
    while (true) {
        cpu_.Read(cur, &c, 1);
        if (c == 0) break;
        s += c;
        cur++;
    }
    return s;
}

void HleBridge::WriteStr(uint32_t addr, const std::string& str) {
    cpu_.Write(addr, str.c_str(), str.size() + 1);
}

std::vector<uint16_t> HleBridge::ReadWStr(uint32_t addr) {
    if (addr == 0) return {};
    std::vector<uint16_t> w;
    uint16_t c = 0;
    uint32_t cur = addr;
    while (true) {
        cpu_.Read(cur, &c, 2);
        if (c == 0) break;
        w.push_back(c);
        cur += 2;
    }
    return w;
}

void HleBridge::WriteWStr(uint32_t addr, const std::vector<uint16_t>& wstr) {
    for (size_t i = 0; i < wstr.size(); ++i) {
        cpu_.Write(addr + i * 2, &wstr[i], 2);
    }
    uint16_t zero = 0;
    cpu_.Write(addr + wstr.size() * 2, &zero, 2);
}

// Format string helper for dbgprintf
static std::string FormatGuestStr(HleBridge* br, const std::string& fmt, const std::vector<uint32_t>& args, int arg_start_idx) {
    std::string res;
    int arg_idx = arg_start_idx;
    for (size_t i = 0; i < fmt.size(); ++i) {
        if (fmt[i] == '%' && i + 1 < fmt.size()) {
            char type = fmt[i+1];
            if (type == '%') {
                res += '%';
                i++;
                continue;
            }
            if (arg_idx >= static_cast<int>(args.size())) {
                res += "%[missing]";
                i++;
                continue;
            }
            uint32_t val = args[arg_idx++];
            char buf[128];
            if (type == 'd') {
                std::sprintf(buf, "%d", static_cast<int32_t>(val));
                res += buf;
            } else if (type == 'u') {
                std::sprintf(buf, "%u", val);
                res += buf;
            } else if (type == 'x' || type == 'X') {
                std::sprintf(buf, type == 'x' ? "%x" : "%X", val);
                res += buf;
            } else if (type == 's') {
                res += br->ReadStr(val);
            } else if (type == 'c') {
                res += static_cast<char>(val);
            } else {
                res += "%";
                res += type;
            }
            i++;
        } else {
            res += fmt[i];
        }
    }
    return res;
}

static std::vector<uint16_t> FormatGuestWStr(HleBridge* br, const std::vector<uint16_t>& fmt_w, const std::vector<uint32_t>& args, int arg_start_idx) {
    std::vector<uint16_t> res;
    int arg_idx = arg_start_idx;
    for (size_t i = 0; i < fmt_w.size(); ++i) {
        if (fmt_w[i] == '%' && i + 1 < fmt_w.size()) {
            uint16_t type = fmt_w[i+1];
            if (type == '%') {
                res.push_back('%');
                i++;
                continue;
            }
            if (arg_idx >= static_cast<int>(args.size())) {
                res.push_back('['); res.push_back('m'); res.push_back(']');
                i++;
                continue;
            }
            uint32_t val = args[arg_idx++];
            char buf[128];
            if (type == 'd') {
                std::sprintf(buf, "%d", static_cast<int32_t>(val));
                for (char c : std::string(buf)) res.push_back(c);
            } else if (type == 'u') {
                std::sprintf(buf, "%u", val);
                for (char c : std::string(buf)) res.push_back(c);
            } else if (type == 'x' || type == 'X') {
                std::sprintf(buf, type == 'x' ? "%x" : "%X", val);
                for (char c : std::string(buf)) res.push_back(c);
            } else if (type == 's') {
                std::vector<uint16_t> wstr = br->ReadWStr(val);
                res.insert(res.end(), wstr.begin(), wstr.end());
            } else if (type == 'c') {
                res.push_back(static_cast<uint16_t>(val));
            } else {
                res.push_back('%');
                res.push_back(type);
            }
            i++;
        } else {
            res.push_back(fmt_w[i]);
        }
    }
    return res;
}

uint32_t HleBridge::SetupHelperTable() {
    std::vector<uint32_t> table;

    // 1. memmove
    table.push_back(Register("AEEHelper_memmove", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t src = args[1]; uint32_t size = args[2];
        if (size > 0 && dst != src) {
            std::vector<uint8_t> tmp(size);
            cpu_.Read(src, tmp.data(), size);
            cpu_.Write(dst, tmp.data(), size);
        }
        return dst;
    }));

    // 2. memset
    table.push_back(Register("AEEHelper_memset", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t val = args[1]; uint32_t size = args[2];
        if (size > 0) {
            std::vector<uint8_t> tmp(size, static_cast<uint8_t>(val));
            cpu_.Write(dst, tmp.data(), size);
        }
        return dst;
    }));

    // 3. strcpy
    table.push_back(Register("AEEHelper_strcpy", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t src = args[1];
        std::string s = ReadStr(src);
        WriteStr(dst, s);
        return dst;
    }));

    // 4. strcat
    table.push_back(Register("AEEHelper_strcat", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t src = args[1];
        std::string d = ReadStr(dst);
        std::string s = ReadStr(src);
        WriteStr(dst, d + s);
        return dst;
    }));

    // 5. strcmp
    table.push_back(Register("AEEHelper_strcmp", [this](auto& args) {
        uint32_t s1 = args[0]; uint32_t s2 = args[1];
        return static_cast<uint32_t>(std::strcmp(ReadStr(s1).c_str(), ReadStr(s2).c_str()));
    }));

    // 6. strlen
    table.push_back(Register("AEEHelper_strlen", [this](auto& args) {
        uint32_t s = args[0];
        return static_cast<uint32_t>(ReadStr(s).size());
    }));

    // 7. strchr
    table.push_back(Register("AEEHelper_strchr", [this](auto& args) {
        uint32_t s = args[0]; char c = static_cast<char>(args[1]);
        std::string str = ReadStr(s);
        auto pos = str.find(c);
        return (pos == std::string::npos) ? 0u : (s + static_cast<uint32_t>(pos));
    }));

    // 8. strrchr
    table.push_back(Register("AEEHelper_strrchr", [this](auto& args) {
        uint32_t s = args[0]; char c = static_cast<char>(args[1]);
        std::string str = ReadStr(s);
        auto pos = str.rfind(c);
        return (pos == std::string::npos) ? 0u : (s + static_cast<uint32_t>(pos));
    }));

    // 9. sprintf
    table.push_back(Register("AEEHelper_sprintf", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t fmt_addr = args[1];
        std::string fmt = ReadStr(fmt_addr);
        std::string res = FormatGuestStr(this, fmt, args, 2);
        WriteStr(dst, res);
        return static_cast<uint32_t>(res.size());
    }));

    // 10. wstrcpy
    table.push_back(Register("AEEHelper_wstrcpy", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t src = args[1];
        std::vector<uint16_t> w = ReadWStr(src);
        WriteWStr(dst, w);
        return dst;
    }));

    // 11. wstrcat
    table.push_back(Register("AEEHelper_wstrcat", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t src = args[1];
        std::vector<uint16_t> d = ReadWStr(dst);
        std::vector<uint16_t> s = ReadWStr(src);
        d.insert(d.end(), s.begin(), s.end());
        WriteWStr(dst, d);
        return dst;
    }));

    // 12. wstrcmp
    table.push_back(Register("AEEHelper_wstrcmp", [this](auto& args) {
        uint32_t s1 = args[0]; uint32_t s2 = args[1];
        std::vector<uint16_t> w1 = ReadWStr(s1);
        std::vector<uint16_t> w2 = ReadWStr(s2);
        size_t m = std::min(w1.size(), w2.size());
        for (size_t i = 0; i < m; ++i) {
            if (w1[i] != w2[i]) return static_cast<uint32_t>(w1[i] - w2[i]);
        }
        return static_cast<uint32_t>(w1.size() - w2.size());
    }));

    // 13. wstrlen
    table.push_back(Register("AEEHelper_wstrlen", [this](auto& args) {
        uint32_t s = args[0];
        return static_cast<uint32_t>(ReadWStr(s).size());
    }));

    // 14-24. Wide strings/Conversions stubs
    auto stub_handler = [](auto& args) { (void)args; return 0u; };
    table.push_back(Register("AEEHelper_wstrchr", [this](auto& args) {
        uint32_t s_addr = args[0];
        uint16_t c = static_cast<uint16_t>(args[1]);
        if (verbose_) {
            std::printf("[HLE] AEEHelper_wstrchr: s = 0x%08X, c = 0x%04X\n", s_addr, c);
        }
        if (s_addr == 0) return 0ull;
        uint32_t cur = s_addr;
        while (true) {
            uint16_t val = 0;
            cpu_.Read(cur, &val, 2);
            if (val == c) return static_cast<uint64_t>(cur);
            if (val == 0) break;
            cur += 2;
        }
        return 0ull;
    }));
    table.push_back(Register("AEEHelper_wstrrchr", [this](auto& args) {
        uint32_t s_addr = args[0];
        uint16_t c = static_cast<uint16_t>(args[1]);
        if (s_addr == 0) return 0ull;
        uint32_t cur = s_addr;
        uint32_t last_found = 0;
        while (true) {
            uint16_t val = 0;
            cpu_.Read(cur, &val, 2);
            if (val == c) last_found = cur;
            if (val == 0) break;
            cur += 2;
        }
        return static_cast<uint64_t>(last_found);
    }));
    table.push_back(Register("AEEHelper_wsprintf", [this](auto& args) {
        uint32_t pOut = args[0];
        uint32_t nLen = args[1];
        uint32_t pFmt = args[2];
        if (verbose_) {
            std::printf("[HLE] AEEHelper_wsprintf: pOut = 0x%08X, nLen = %u, pFmt = 0x%08X\n", pOut, nLen, pFmt);
        }
        if (pOut && pFmt && nLen > 0) {
            std::vector<uint16_t> fmt_w = ReadWStr(pFmt);
            std::vector<uint16_t> formatted = FormatGuestWStr(this, fmt_w, args, 3);
            if (formatted.size() >= nLen) {
                formatted.resize(nLen - 1);
            }
            WriteWStr(pOut, formatted);
        }
        return 0u;
    }));
    table.push_back(Register("AEEHelper_strtowstr", [this](auto& args) {
        uint32_t src = args[0]; uint32_t dst = args[1]; int size = static_cast<int>(args[2]);
        std::string s = ReadStr(src);
        std::vector<uint16_t> w(s.begin(), s.end());
        if (size > 0) {
            if (w.size() >= static_cast<size_t>(size)) w.resize(size - 1);
            WriteWStr(dst, w);
        }
        return dst;
    }));
    table.push_back(Register("AEEHelper_wstrtostr", [this](auto& args) {
        uint32_t src = args[0]; uint32_t dst = args[1]; int size = static_cast<int>(args[2]);
        std::vector<uint16_t> w = ReadWStr(src);
        std::string s(w.begin(), w.end());
        if (size > 0) {
            if (s.size() >= static_cast<size_t>(size)) s.resize(size - 1);
            WriteStr(dst, s);
        }
        return dst;
    }));
    table.push_back(Register("AEEHelper_wstrtofloat", stub_handler));
    table.push_back(Register("AEEHelper_floattowstr", stub_handler));
    table.push_back(Register("AEEHelper_utf8towstr", stub_handler));
    table.push_back(Register("AEEHelper_wstrtoutf8", stub_handler));
    table.push_back(Register("AEEHelper_wstrlower", stub_handler));
    table.push_back(Register("AEEHelper_wstrupper", stub_handler));
    table.push_back(Register("AEEHelper_chartype", stub_handler));
    table.push_back(Register("AEEHelper_SetupNativeImage", stub_handler));

    // 27. malloc
    table.push_back(Register("AEEHelper_malloc", [this](auto& args) {
        uint32_t size = args[0];
        return heap_->Malloc(size);
    }));

    // 28. free
    table.push_back(Register("AEEHelper_free", [this](auto& args) {
        uint32_t ptr = args[0];
        heap_->Free(ptr);
        return 0u;
    }));

    // 29. wstrdup
    table.push_back(Register("AEEHelper_wstrdup", [this](auto& args) {
        uint32_t s = args[0];
        std::vector<uint16_t> w = ReadWStr(s);
        uint32_t ptr = heap_->Malloc((w.size() + 1) * 2);
        if (ptr) WriteWStr(ptr, w);
        return ptr;
    }));

    // 30. realloc
    table.push_back(Register("AEEHelper_realloc", [this](auto& args) {
        uint32_t old_ptr = args[0]; uint32_t new_size = args[1];
        if (old_ptr == 0) return heap_->Malloc(new_size);
        if (new_size == 0) { heap_->Free(old_ptr); return 0u; }

        uint32_t old_size = heap_->GetAllocatedSize(old_ptr);
        uint32_t new_ptr = heap_->Malloc(new_size);
        if (new_ptr == 0) return 0u;

        uint32_t copy_size = std::min(old_size, new_size);
        if (copy_size > 0) {
            std::vector<uint8_t> tmp(copy_size);
            cpu_.Read(old_ptr, tmp.data(), copy_size);
            cpu_.Write(new_ptr, tmp.data(), copy_size);
        }
        heap_->Free(old_ptr);
        return new_ptr;
    }));

    // 31-35. Stubs
    table.push_back(Register("AEEHelper_wwritelongex", stub_handler));
    table.push_back(Register("AEEHelper_wstrsize", stub_handler));
    table.push_back(Register("AEEHelper_wstrncopyn", stub_handler));
    table.push_back(Register("AEEHelper_OEMStrLen", stub_handler));
    table.push_back(Register("AEEHelper_OEMStrSize", stub_handler));

    // 36. GetAEEVersion
    table.push_back(Register("AEEHelper_GetAEEVersion", [this](auto& args) {
        uint32_t fmt_ptr = args[0]; int size = static_cast<int>(args[1]);
        std::string ver = "1.1.0";
        if (fmt_ptr && size > 0) {
            if (ver.size() >= static_cast<size_t>(size)) ver.resize(size - 1);
            WriteStr(fmt_ptr, ver);
        }
        return 0x00010100; // BREW 1.1 version representation
    }));

    // 37. atoi
    table.push_back(Register("AEEHelper_atoi", [this](auto& args) {
        uint32_t s = args[0];
        return static_cast<uint32_t>(std::atoi(ReadStr(s).c_str()));
    }));

    // 38-39. Floating-point operations
    table.push_back(Register("AEEHelper_f_op", [this](auto& args) {
        uint64_t v1_bits = (static_cast<uint64_t>(args[1]) << 32) | args[0];
        uint64_t v2_bits = (static_cast<uint64_t>(args[3]) << 32) | args[2];
        double v1, v2;
        std::memcpy(&v1, &v1_bits, 8);
        std::memcpy(&v2, &v2_bits, 8);
        uint32_t nType = args[4];
        double res = 0.0;
        switch (nType) {
            case 0: res = v1 + v2; break;
            case 1: res = v1 - v2; break;
            case 2: res = v1 * v2; break;
            case 3: res = v1 / v2; break;
            default: std::cerr << "[math] Unknown f_op type " << nType << std::endl;
        }
        uint64_t res_bits;
        std::memcpy(&res_bits, &res, 8);
        return res_bits;
    }));
    table.push_back(Register("AEEHelper_f_cmp", [this](auto& args) {
        uint64_t v1_bits = (static_cast<uint64_t>(args[1]) << 32) | args[0];
        uint64_t v2_bits = (static_cast<uint64_t>(args[3]) << 32) | args[2];
        double v1, v2;
        std::memcpy(&v1, &v1_bits, 8);
        std::memcpy(&v2, &v2_bits, 8);
        uint32_t nType = args[4];
        bool res = false;
        switch (nType) {
            case 4: res = (v1 < v2); break;
            case 5: res = (v1 <= v2); break;
            case 6: res = (v1 == v2); break;
            case 7: res = (v1 > v2); break;
            case 8: res = (v1 >= v2); break;
            default: std::cerr << "[math] Unknown f_cmp type " << nType << std::endl;
        }
        return res ? 1u : 0u;
    }));

    // 40. dbgprintf
    table.push_back(Register("AEEHelper_dbgprintf", [this](auto& args) {
        uint32_t fmt_ptr = args[0];
        std::string fmt = ReadStr(fmt_ptr);
        std::string res = FormatGuestStr(this, fmt, args, 1);
        std::printf("[GAME] %s\n", res.c_str());
        return 0u;
    }));

    // 41. wstrcompress
    table.push_back(Register("AEEHelper_wstrcompress", stub_handler));

    // 42. LocalTimeOffset
    table.push_back(Register("AEEHelper_LocalTimeOffset", stub_handler));

    // 43. GetRand
    table.push_back(Register("AEEHelper_GetRand", [this](auto& args) {
        uint32_t buf = args[0]; int size = static_cast<int>(args[1]);
        if (buf && size > 0) {
            std::random_device rd;
            std::mt19937 gen(rd());
            std::uniform_int_distribution<> distrib(0, 255);
            std::vector<uint8_t> r(size);
            for (int i = 0; i < size; ++i) r[i] = distrib(gen);
            cpu_.Write(buf, r.data(), size);
        }
        return 0u;
    }));

    // 44. GetTimeMS
    table.push_back(Register("AEEHelper_GetTimeMS", [](auto& args) {
        (void)args;
        auto now = std::chrono::system_clock::now().time_since_epoch();
        return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
    }));

    // 45. GetUpTimeMS
    table.push_back(Register("AEEHelper_GetUpTimeMS", [](auto& args) {
        (void)args;
        static auto anchor = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::steady_clock::now() - anchor;
        return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
    }));

    // 46. GetTimeSeconds
    table.push_back(Register("AEEHelper_GetTimeSeconds", [](auto& args) {
        (void)args;
        auto now = std::chrono::system_clock::now().time_since_epoch();
        return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(now).count());
    }));

    // 47. GetJulianDate
    table.push_back(Register("AEEHelper_GetJulianDate", stub_handler));

    // 48. sysfree
    table.push_back(Register("AEEHelper_sysfree", [this](auto& args) {
        uint32_t ptr = args[0];
        heap_->Free(ptr);
        return 0u;
    }));

    // 49. GetAppInstance
    table.push_back(Register("AEEHelper_GetAppInstance", stub_handler));

    // 50. strtoul
    table.push_back(Register("AEEHelper_strtoul", [this](auto& args) {
        uint32_t nptr = args[0]; uint32_t endptr = args[1]; int base = static_cast<int>(args[2]);
        char* end;
        uint32_t val = static_cast<uint32_t>(std::strtoul(ReadStr(nptr).c_str(), &end, base));
        if (endptr) {
            uint32_t diff = static_cast<uint32_t>(end - ReadStr(nptr).c_str());
            WriteU32(endptr, nptr + diff);
        }
        return val;
    }));

    // 51. strncpy
    table.push_back(Register("AEEHelper_strncpy", [this](auto& args) {
        uint32_t dst = args[0]; uint32_t src = args[1]; uint32_t count = args[2];
        std::string s = ReadStr(src);
        if (s.size() >= count) s.resize(count);
        cpu_.Write(dst, s.c_str(), s.size());
        if (s.size() < count) {
            std::vector<uint8_t> zeroes(count - s.size(), 0);
            cpu_.Write(dst + s.size(), zeroes.data(), zeroes.size());
        }
        return dst;
    }));

    // 52. strncmp
    table.push_back(Register("AEEHelper_strncmp", [this](auto& args) {
        uint32_t s1 = args[0]; uint32_t s2 = args[1]; uint32_t count = args[2];
        return static_cast<uint32_t>(std::strncmp(ReadStr(s1).c_str(), ReadStr(s2).c_str(), count));
    }));

    // 53. stricmp
    table.push_back(Register("AEEHelper_stricmp", [this](auto& args) {
        uint32_t s1 = args[0]; uint32_t s2 = args[1];
        std::string str1 = ReadStr(s1);
        std::string str2 = ReadStr(s2);
        std::transform(str1.begin(), str1.end(), str1.begin(), ::tolower);
        std::transform(str2.begin(), str2.end(), str2.begin(), ::tolower);
        return static_cast<uint32_t>(std::strcmp(str1.c_str(), str2.c_str()));
    }));

    // 54. strnicmp
    table.push_back(Register("AEEHelper_strnicmp", [this](auto& args) {
        uint32_t s1 = args[0]; uint32_t s2 = args[1]; uint32_t count = args[2];
        std::string str1 = ReadStr(s1);
        std::string str2 = ReadStr(s2);
        std::transform(str1.begin(), str1.end(), str1.begin(), ::tolower);
        std::transform(str2.begin(), str2.end(), str2.begin(), ::tolower);
        return static_cast<uint32_t>(std::strncmp(str1.c_str(), str2.c_str(), count));
    }));

    // 55. strstr
    table.push_back(Register("AEEHelper_strstr", [this](auto& args) {
        uint32_t hay = args[0]; uint32_t needle = args[1];
        std::string h = ReadStr(hay);
        std::string n = ReadStr(needle);
        auto pos = h.find(n);
        return (pos == std::string::npos) ? 0u : (hay + static_cast<uint32_t>(pos));
    }));

    // 56. memcmp
    table.push_back(Register("AEEHelper_memcmp", [this](auto& args) {
        uint32_t p1 = args[0]; uint32_t p2 = args[1]; uint32_t count = args[2];
        if (count == 0) return 0u;
        std::vector<uint8_t> buf1(count), buf2(count);
        cpu_.Read(p1, buf1.data(), count);
        cpu_.Read(p2, buf2.data(), count);
        return static_cast<uint32_t>(std::memcmp(buf1.data(), buf2.data(), count));
    }));

    // 57. memchr
    table.push_back(Register("AEEHelper_memchr", [this](auto& args) {
        uint32_t p = args[0]; int c = static_cast<int>(args[1]); uint32_t count = args[2];
        if (count == 0) return 0u;
        std::vector<uint8_t> buf(count);
        cpu_.Read(p, buf.data(), count);
        auto* ptr = std::memchr(buf.data(), c, count);
        return ptr ? (p + static_cast<uint32_t>(static_cast<uint8_t*>(ptr) - buf.data())) : 0u;
    }));

    // 58-73. Conversions/Stubs
    table.push_back(Register("AEEHelper_strexpand", stub_handler));
    table.push_back(Register("AEEHelper_stristr", stub_handler));
    table.push_back(Register("AEEHelper_memstr", stub_handler));
    table.push_back(Register("AEEHelper_wstrncmp", stub_handler));
    table.push_back(Register("AEEHelper_strdup", [this](auto& args) {
        uint32_t s = args[0];
        std::string str = ReadStr(s);
        uint32_t ptr = heap_->Malloc(str.size() + 1);
        if (ptr) WriteStr(ptr, str);
        return ptr;
    }));
    table.push_back(Register("AEEHelper_strbegins", [this](auto& args) {
        uint32_t prefix = args[0]; uint32_t s = args[1];
        std::string p = ReadStr(prefix);
        std::string str = ReadStr(s);
        return (str.rfind(p, 0) == 0) ? 1u : 0u;
    }));
    table.push_back(Register("AEEHelper_strends", [this](auto& args) {
        uint32_t suffix = args[0]; uint32_t s = args[1];
        std::string suff = ReadStr(suffix);
        std::string str = ReadStr(s);
        if (str.length() >= suff.length()) {
            return (str.compare(str.length() - suff.length(), suff.length(), suff) == 0) ? 1u : 0u;
        }
        return 0u;
    }));
    table.push_back(Register("AEEHelper_strchrend", stub_handler));
    table.push_back(Register("AEEHelper_strchrsend", stub_handler));
    table.push_back(Register("AEEHelper_memrchr", stub_handler));
    table.push_back(Register("AEEHelper_memchrend", stub_handler));
    table.push_back(Register("AEEHelper_memrchrbegin", stub_handler));
    table.push_back(Register("AEEHelper_strlower", [this](auto& args) {
        uint32_t s = args[0];
        std::string str = ReadStr(s);
        std::transform(str.begin(), str.end(), str.begin(), ::tolower);
        WriteStr(s, str);
        return s;
    }));
    table.push_back(Register("AEEHelper_strupper", [this](auto& args) {
        uint32_t s = args[0];
        std::string str = ReadStr(s);
        std::transform(str.begin(), str.end(), str.begin(), ::toupper);
        WriteStr(s, str);
        return s;
    }));
    table.push_back(Register("AEEHelper_wstricmp", stub_handler));
    table.push_back(Register("AEEHelper_wstrnicmp", stub_handler));
    table.push_back(Register("AEEHelper_inet_aton", stub_handler));
    table.push_back(Register("AEEHelper_inet_ntoa", stub_handler));
    table.push_back(Register("AEEHelper_swapl", [](auto& args) {
        uint32_t val = args[0];
        return ((val & 0xFF000000) >> 24) | ((val & 0x00FF0000) >> 8) | ((val & 0x0000FF00) << 8) | ((val & 0x000000FF) << 24);
    }));
    table.push_back(Register("AEEHelper_swaps", [](auto& args) {
        uint16_t val = static_cast<uint16_t>(args[0]);
        return static_cast<uint32_t>(((val & 0xFF00) >> 8) | ((val & 0x00FF) << 8));
    }));

    // 78. GetFSFree
    table.push_back(Register("AEEHelper_GetFSFree", [this](auto& args) {
        uint32_t total = args[0];
        if (total) WriteU32(total, 64ull * 1024 * 1024); // Fake 64 MB EFS total
        return 32ull * 1024 * 1024; // Fake 32 MB free
    }));

    // 79. GetRAMFree
    table.push_back(Register("AEEHelper_GetRAMFree", [this](auto& args) {
        uint32_t total = args[0]; uint32_t largest = args[1];
        if (total) WriteU32(total, 128ull * 1024 * 1024);
        if (largest) WriteU32(largest, heap_->GetFreeSize());
        return heap_->GetFreeSize();
    }));

    // Write all sentinel addresses into the HLE AEEHelperFuncs struct
    helper_table_addr_ = ScratchAlloc(table.size() * 4);
    for (size_t i = 0; i < table.size(); ++i) {
        WriteU32(helper_table_addr_ + i * 4, table[i]);
    }

    std::printf("[bridge] Initialized helper table @ 0x%08x (%zu functions)\n", helper_table_addr_, table.size());
    return helper_table_addr_;
}

uint32_t HleBridge::SetupShell() {
    // Construct the IShell vtable. It contains 42 functions
    std::vector<uint32_t> vtable;

    // 1-2. IBase methods
    vtable.push_back(Register("IShell_AddRef", [](auto& args) {
        (void)args; return 1u;
    }));
    vtable.push_back(Register("IShell_Release", [](auto& args) {
        (void)args; return 1u;
    }));

    // 3. CreateInstance
    vtable.push_back(Register("IShell_CreateInstance", [this](auto& args) {
        uint32_t clsid = args[1]; uint32_t ppobj = args[2];
        std::printf("[HLE] IShell_CreateInstance: CLSID = 0x%08x\n", clsid);
        if (clsid == 0x01001001) { // AEECLSID_DISPLAY in BREW 1.1
            WriteU32(ppobj, display_addr_);
            return 0ull; // SUCCESS
        } else if (clsid == 0x0100100b) { // AEECLSID_SOUND in BREW 1.1
            uint32_t sound_obj = SetupSound();
            WriteU32(ppobj, sound_obj);
            return 0ull; // SUCCESS
        } else if (clsid == 0x01002000) { // AEECLSID_SOUNDPLAYER in BREW 1.1
            uint32_t player_obj = SetupSoundPlayer();
            WriteU32(ppobj, player_obj);
            return 0ull; // SUCCESS
        } else if (clsid == 0x0100100d) { // AEECLSID_FILEMGR in BREW 1.1
            uint32_t filemgr_obj = SetupFileMgr();
            WriteU32(ppobj, filemgr_obj);
            return 0ull; // SUCCESS
        }
        // Stub for now
        return 20ull; // EUNSUPPORTED
    }));

    // 4. QueryClass
    vtable.push_back(Register("IShell_QueryClass", [](auto& args) {
        (void)args; return 0u;
    }));

    // 5. GetDeviceInfo
    vtable.push_back(Register("IShell_GetDeviceInfo", [this](auto& args) {
        uint32_t dev_info_ptr = args[1];
        if (dev_info_ptr) {
            // AEEDeviceInfo structure (see AEEShell.h)
            // cxScreen (16-bit) -> +0
            // cyScreen (16-bit) -> +2
            // dspDepth (16-bit) -> +4
            // nColors (16-bit)  -> +6
            // ...
            WriteU32(dev_info_ptr, 120 | (160 << 16)); // Screen size: 120 x 160
            WriteU32(dev_info_ptr + 4, 16 | (65535 << 16)); // Depth 16, 65535 colors
        }
        return 0u;
    }));

    // 6. StartApplet
    vtable.push_back(Register("IShell_StartApplet", [](auto& args) { (void)args; return 0u; }));
    // 7. CloseApplet
    vtable.push_back(Register("IShell_CloseApplet", [](auto& args) { (void)args; return 0u; }));
    // 8. CanStartApplet
    vtable.push_back(Register("IShell_CanStartApplet", [](auto& args) { (void)args; return 0u; }));
    // 9. ActiveApplet
    vtable.push_back(Register("IShell_ActiveApplet", [](auto& args) { (void)args; return 0u; }));
    // 10. EnumAppletInit
    vtable.push_back(Register("IShell_EnumAppletInit", [](auto& args) { (void)args; return 0u; }));
    // 11. EnumNextApplet
    vtable.push_back(Register("IShell_EnumNextApplet", [](auto& args) { (void)args; return 0u; }));

    // 12. SetTimer
    vtable.push_back(Register("IShell_SetTimer", [this](auto& args) {
        uint32_t ms = args[1];
        uint32_t pfn = args[2];
        uint32_t pUser = args[3];

        if (verbose_) {
            std::printf("[HLE] IShell_SetTimer: ms = %u, pfn = 0x%08X, pUser = 0x%08X\n", ms, pfn, pUser);
        }

        if (pfn == 0) {
            return 0u;
        }

        timers_.erase(std::remove_if(timers_.begin(), timers_.end(), [pfn, pUser](const auto& t) {
            return t.pfn == pfn && t.pUser == pUser;
        }), timers_.end());

        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        timers_.push_back({ms, static_cast<uint64_t>(now + ms), pfn, pUser});

        return 0u;
    }));

    // 13. CancelTimer
    vtable.push_back(Register("IShell_CancelTimer", [this](auto& args) {
        uint32_t pfn = args[1];
        uint32_t pUser = args[2];

        timers_.erase(std::remove_if(timers_.begin(), timers_.end(), [pfn, pUser](const auto& t) {
            return t.pfn == pfn && t.pUser == pUser;
        }), timers_.end());

        if (verbose_) {
            std::printf("[HLE] IShell_CancelTimer: pfn = 0x%08X, pUser = 0x%08X\n", pfn, pUser);
        }
        return 0u;
    }));

    // 14. GetTimerExpiration
    vtable.push_back(Register("IShell_GetTimerExpiration", [](auto& args) { (void)args; return 0u; }));
    // 15. CreateDialog
    vtable.push_back(Register("IShell_CreateDialog", [](auto& args) { (void)args; return 0u; }));
    // 16. GetActiveDialog
    vtable.push_back(Register("IShell_GetActiveDialog", [](auto& args) { (void)args; return 0u; }));
    // 17. EndDialog
    vtable.push_back(Register("IShell_EndDialog", [](auto& args) { (void)args; return 0u; }));

    auto get_bar = [this](uint32_t res_file_ptr) -> std::shared_ptr<BarParser> {
        std::string res_file = ReadStr(res_file_ptr);
        std::string bar_key;
        if (!res_file.empty()) {
            fs::path rf_path(res_file);
            bar_key = rf_path.filename().string();
        } else if (!bar_cache_.empty()) {
            bar_key = bar_cache_.begin()->first;
        }

        if (!bar_key.empty() && bar_cache_.find(bar_key) == bar_cache_.end()) {
            fs::path full_path = fs::path(res_folder_) / bar_key;
            if (fs::exists(full_path)) {
                auto bar = std::make_shared<BarParser>();
                if (bar->Load(full_path.string())) {
                    bar_cache_[bar_key] = bar;
                    std::printf("[HLE] Loaded BAR dynamically: %s\n", full_path.string().c_str());
                }
            }
        }

        auto it = bar_cache_.find(bar_key);
        if (it != bar_cache_.end()) {
            return it->second;
        }
        return nullptr;
    };

    // 18. LoadResString
    vtable.push_back(Register("IShell_LoadResString", [this, get_bar](auto& args) {
        uint32_t res_file_ptr = args[1];
        uint32_t res_id = args[2];
        uint32_t buf_ptr = args[3];
        uint32_t size = args[4];

        if (verbose_) {
            std::printf("[HLE] IShell_LoadResString: id = %d, buf = 0x%08X, size = %d\n", res_id, buf_ptr, size);
        }

        if (size == 0) return 2u; // EFAILED

        auto bar = get_bar(res_file_ptr);
        if (!bar) return 2u;

        std::vector<uint8_t> data;
        if (!bar->GetResource(1, res_id, data)) {
            std::printf("[HLE]   Resource not found!\n");
            return 2u;
        }

        if (data.empty()) return 2u;

        uint8_t charset = data[0];
        std::vector<uint16_t> wstr;
        if (charset == 0xFF && data.size() >= 2 && data[1] == 0xFE) {
            for (size_t k = 2; k + 1 < data.size(); k += 2) {
                wstr.push_back(data[k] | (data[k+1] << 8));
            }
        } else {
            size_t start = (charset == 0x02 || charset == 0x03) ? 1 : 0;
            for (size_t k = start; k < data.size(); ++k) {
                wstr.push_back(data[k]);
            }
        }

        if (wstr.size() >= size) {
            wstr.resize(size - 1);
        }
        WriteWStr(buf_ptr, wstr);
        return 0u; // SUCCESS
    }));

    // 19. LoadResData
    vtable.push_back(Register("IShell_LoadResData", [this, get_bar](auto& args) {
        uint32_t res_file_ptr = args[1];
        uint32_t res_id = args[2];
        uint32_t res_type = args[3];

        if (verbose_) {
            std::printf("[HLE] IShell_LoadResData: id = %d, type = %d\n", res_id, res_type);
        }

        auto bar = get_bar(res_file_ptr);
        if (!bar) return 0u;

        std::vector<uint8_t> data;
        if (!bar->GetResource(res_type, res_id, data)) {
            std::printf("[HLE]   Resource not found!\n");
            return 0u;
        }

        uint32_t ptr = heap_->Malloc(data.size());
        if (ptr) {
            cpu_.Write(ptr, data.data(), data.size());
        }
        return ptr;
    }));

    // 20. LoadResObject
    vtable.push_back(Register("IShell_LoadResObject", [this](auto& args) {
        uint32_t res_file_ptr = args[1];
        uint32_t res_id = args[2];
        uint32_t clsid = args[3];

        std::string res_file = ReadStr(res_file_ptr);
        if (verbose_) {
            std::printf("[HLE] IShell_LoadResObject: res_file = '%s', res_id = %d, clsid = 0x%08X\n", res_file.c_str(), res_id, clsid);
        }

        std::string bar_key;
        if (!res_file.empty()) {
            fs::path rf_path(res_file);
            bar_key = rf_path.filename().string();
        } else if (!bar_cache_.empty()) {
            bar_key = bar_cache_.begin()->first;
        }

        // Dynamically load BAR file if requested and not yet cached
        if (!bar_key.empty() && bar_cache_.find(bar_key) == bar_cache_.end()) {
            fs::path full_path = fs::path(res_folder_) / bar_key;
            if (fs::exists(full_path)) {
                auto bar = std::make_shared<BarParser>();
                if (bar->Load(full_path.string())) {
                    bar_cache_[bar_key] = bar;
                    std::printf("[HLE] Loaded BAR dynamically: %s\n", full_path.string().c_str());
                }
            }
        }

        uint16_t res_type = 0;
        auto it = bar_cache_.find(bar_key);
        if (it != bar_cache_.end()) {
            if (clsid == 0 /* HTYPE_VIEWER */) {
                if (it->second->HasResource(6 /* RESTYPE_IMAGE */, res_id)) {
                    res_type = 6;
                } else {
                    res_type = it->second->FindResourceType(res_id);
                }
            } else {
                res_type = it->second->FindResourceType(res_id);
            }
        }

        // Default to Image if not found or if type is image
        if (res_type == 0 || res_type == 6 /* RESTYPE_IMAGE */) {
            uint32_t img_obj = CreateImageObject(res_id, bar_key);
            return static_cast<uint64_t>(img_obj);
        }

        std::printf("[HLE]   Unmanaged resource type %d for LoadResObject!\n", res_type);
        return static_cast<uint64_t>(0u); // Return 64-bit 0
    }));

    // 21. FreeResData
    vtable.push_back(Register("IShell_FreeResData", [this](auto& args) {
        uint32_t ptr = args[1];
        if (verbose_) {
            std::printf("[HLE] IShell_FreeResData: ptr = 0x%08X\n", ptr);
        }
        heap_->Free(ptr);
        return 0u;
    }));

    // 22-42. Other IShell methods (stubbed)
    auto stub_shell = [](auto& args) { (void)args; return 0u; };
    for (int i = 22; i <= 42; ++i) {
        if (i == 27) {
            vtable.push_back(Register("IShell_Prompt", [this](auto& args) {
                uint32_t pi_addr = args[1];
                std::printf("[HLE] IShell_Prompt: pi = 0x%08X\n", pi_addr);
                if (pi_addr == 0) return 1u;

                uint32_t pszRes = ReadU32(pi_addr);
                uint32_t pTitle = ReadU32(pi_addr + 4);
                uint32_t pText = ReadU32(pi_addr + 8);
                uint16_t wTitleID = ReadU32(pi_addr + 12) & 0xFFFF;
                uint16_t wTextID = ReadU32(pi_addr + 12) >> 16;
                uint16_t wDefBtn = ReadU32(pi_addr + 16) & 0xFFFF;
                uint32_t pBtnIDs = ReadU32(pi_addr + 20);

                std::string res_str = pszRes ? ReadStr(pszRes) : "";
                std::vector<uint16_t> title_w = pTitle ? ReadWStr(pTitle) : std::vector<uint16_t>{};
                std::vector<uint16_t> text_w = pText ? ReadWStr(pText) : std::vector<uint16_t>{};
                std::string title_s(title_w.begin(), title_w.end());
                std::string text_s(text_w.begin(), text_w.end());

                std::printf("[HLE]   pszRes = 0x%08X ('%s')\n", pszRes, res_str.c_str());
                std::printf("[HLE]   pTitle = 0x%08X ('%s')\n", pTitle, title_s.c_str());
                std::printf("[HLE]   pText = 0x%08X ('%s')\n", pText, text_s.c_str());
                std::printf("[HLE]   wTitleID = %d, wTextID = %d, wDefBtn = %d\n", wTitleID, wTextID, wDefBtn);

                auto load_res_string = [this, &res_str](uint16_t id) -> std::string {
                    if (id == 0 || res_str.empty()) return {};
                    auto it = bar_cache_.find(res_str);
                    if (it == bar_cache_.end()) return {};
                    std::vector<uint8_t> data;
                    if (!it->second->GetResource(1, id, data) || data.empty()) return {};
                    std::string out;
                    if (data.size() >= 2 && data[0] == 0xFF && data[1] == 0xFE) {
                        for (size_t k = 2; k + 1 < data.size(); k += 2) {
                            uint16_t wc = data[k] | (uint16_t(data[k + 1]) << 8);
                            if (wc == 0) break;
                            out += static_cast<char>(wc & 0xFF);
                        }
                    } else {
                        size_t start = (data[0] == 0x02 || data[0] == 0x03) ? 1 : 0;
                        for (size_t k = start; k < data.size(); ++k) {
                            if (data[k] == 0) break;
                            out += static_cast<char>(data[k]);
                        }
                    }
                    return out;
                };

                std::string title_final = !title_s.empty() ? title_s : load_res_string(wTitleID);
                std::string text_final = !text_s.empty() ? text_s : load_res_string(wTextID);

                prompt_title_ = title_final;
                prompt_desc_lines_.clear();
                {
                    std::string line;
                    for (char c : text_final) {
                        if (c == '\n' || c == '\r') { prompt_desc_lines_.push_back(line); line.clear(); }
                        else line += c;
                    }
                    if (!line.empty()) prompt_desc_lines_.push_back(line);
                }

                prompt_btn_ids_.clear();
                if (pBtnIDs) {
                    uint32_t btn_cur = pBtnIDs;
                    std::printf("[HLE]   pBtnIDs = 0x%08X: ", pBtnIDs);
                    for (int guard = 0; guard < 32; ++guard) {
                        uint16_t val = ReadU32(btn_cur) & 0xFFFF;
                        std::printf("%d, ", val);
                        if (val == 0) break;
                        prompt_btn_ids_.push_back(val);
                        btn_cur += 2;
                    }
                    std::printf("\n");
                }

                prompt_bar_file_ = res_str;
                prompt_def_btn_ = wDefBtn;
                prompt_selected_idx_ = 0;
                for (size_t k = 0; k < prompt_btn_ids_.size(); ++k) {
                    if (prompt_btn_ids_[k] == wDefBtn) { prompt_selected_idx_ = static_cast<int>(k); break; }
                }

                fb_backup_ = fb_;
                prompt_active_ = true;
                DrawPrompt();
                return 1u;
            }));
        } else {
            char name[64];
            std::sprintf(name, "IShell_Method%d", i);
            vtable.push_back(Register(name, stub_shell));
        }
    }

    // Allocate guest IShell object and write its vtable pointer
    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    shell_addr_ = ScratchAlloc(4);
    WriteU32(shell_addr_, vtbl_addr);

    std::printf("[bridge] Initialized virtual IShell @ 0x%08x (vtable @ 0x%08x)\n", shell_addr_, vtbl_addr);
    return shell_addr_;
}

uint32_t HleBridge::SetupModule() {
    // IModule vtable (4 functions)
    std::vector<uint32_t> vtable;

    // 1-2. IBase methods
    vtable.push_back(Register("IModule_AddRef", [](auto& args) {
        (void)args; return 1u;
    }));
    vtable.push_back(Register("IModule_Release", [](auto& args) {
        (void)args; return 1u;
    }));

    // 3. CreateInstance
    vtable.push_back(Register("IModule_CreateInstance", [this](auto& args) {
        uint32_t clsid = args[2]; uint32_t ppobj = args[3];
        std::printf("[HLE] IModule_CreateInstance: CLSID = 0x%08x\n", clsid);
        // Returns applet pointer. For the baseline, we can return a dummy applet address!
        // Let's allocate a dummy IApplet struct at 0x30005000
        static uint32_t applet_addr = 0;
        if (applet_addr == 0) {
            // Set up IApplet vtable
            std::vector<uint32_t> app_vtable;
            app_vtable.push_back(Register("IApplet_AddRef", [](auto& ar) { (void)ar; return 1u; }));
            app_vtable.push_back(Register("IApplet_Release", [](auto& ar) { (void)ar; return 1u; }));
            app_vtable.push_back(Register("IApplet_HandleEvent", [](auto& ar) {
                uint32_t evt = ar[1];
                std::printf("[HLE] Game HandleEvent: event = %u\n", evt);
                return 1u; // event handled
            }));

            uint32_t app_vtbl_addr = ScratchAlloc(app_vtable.size() * 4);
            for (size_t i = 0; i < app_vtable.size(); ++i) {
                WriteU32(app_vtbl_addr + i * 4, app_vtable[i]);
            }

            applet_addr = ScratchAlloc(4);
            WriteU32(applet_addr, app_vtbl_addr);
        }

        WriteU32(ppobj, applet_addr);
        return 0u; // SUCCESS
    }));

    // 4. FreeResources
    vtable.push_back(Register("IModule_FreeResources", [](auto& args) {
        (void)args; return 0u;
    }));

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    module_addr_ = ScratchAlloc(4);
    WriteU32(module_addr_, vtbl_addr);

    std::printf("[bridge] Initialized virtual IModule @ 0x%08x\n", module_addr_);
    return module_addr_;
}

uint32_t HleBridge::SetupDisplay() {
    std::vector<uint32_t> vtable;

    // 1-2. IBase
    vtable.push_back(Register("IDisplay_AddRef", [](auto& args) { (void)args; return 1u; }));
    vtable.push_back(Register("IDisplay_Release", [](auto& args) { (void)args; return 1u; }));

    // 3. GetFontMetrics
    vtable.push_back(Register("IDisplay_GetFontMetrics", [this](auto& args) {
        uint32_t ascent_ptr = args[2];
        uint32_t descent_ptr = args[3];
        if (ascent_ptr) WriteU32(ascent_ptr, 7);
        if (descent_ptr) WriteU32(descent_ptr, 1);
        return 0ull;
    }));

    // 4. MeasureTextEx
    vtable.push_back(Register("IDisplay_MeasureTextEx", [this](auto& args) {
        uint32_t text_ptr = args[2];
        int32_t nChars = static_cast<int32_t>(args[3]);
        int32_t nMaxWidth = static_cast<int32_t>(args[4]);
        uint32_t fits_ptr = args[5];

        int count = 0;
        if (text_ptr) {
            if (nChars >= 0) {
                count = nChars;
            } else {
                while (true) {
                    uint16_t ch = 0;
                    cpu_.Read(text_ptr + count * 2, &ch, 2);
                    if (ch == 0) break;
                    count++;
                }
            }
        }

        int width = count * 6;
        int fits = count;
        if (nMaxWidth >= 0 && width > nMaxWidth) {
            fits = nMaxWidth / 6;
            width = fits * 6;
        }

        if (fits_ptr) {
            WriteU32(fits_ptr, fits);
        }
        return static_cast<uint64_t>(width);
    }));

    // 5. DrawText
    vtable.push_back(Register("IDisplay_DrawText", [this](auto& args) {
        uint32_t text_ptr = args[2];
        int32_t nChars = static_cast<int32_t>(args[3]);
        int32_t x = static_cast<int32_t>(args[4]);
        int32_t y = static_cast<int32_t>(args[5]);

        std::string str_log;
        if (text_ptr) {
            int count = 0;
            while (true) {
                if (nChars >= 0 && count >= nChars) break;
                uint16_t ch = 0;
                cpu_.Read(text_ptr + count * 2, &ch, 2);
                if (ch == 0) break;

                char c = static_cast<char>(ch & 0x7F);
                str_log += c;
                DrawChar(c, x, y, current_color_);
                x += 6;
                count++;
            }
        }
        if (verbose_ && !str_log.empty()) {
            std::printf("[HLE] IDisplay_DrawText: x=%d, y=%d, text='%s'\n", x - static_cast<int>(str_log.length() * 6), y, str_log.c_str());
        }
        return 0ull;
    }));

    auto to_rgba = [](uint32_t rgb) -> uint32_t {
        uint32_t r = (rgb >> 16) & 0xFF;
        uint32_t g = (rgb >> 8) & 0xFF;
        uint32_t b = rgb & 0xFF;
        return (r << 24) | (g << 16) | (b << 8) | 0xFF;
    };

    // 6. DrawRect
    vtable.push_back(Register("IDisplay_DrawRect", [this, to_rgba](auto& args) {
        uint32_t rect_addr = args[1];
        uint32_t clrFrame = args[2];
        uint32_t clrFill = args[3];
        uint32_t flags = args[4];

        uint32_t color_frame = to_rgba(clrFrame);
        uint32_t color_fill = to_rgba(clrFill);

        if (rect_addr == 0) {
            if (flags & 0x00000002u /* IDF_RECT_FILL */) {
                std::fill(fb_.begin(), fb_.end(), color_fill);
            }
            return 0u;
        }

        int16_t x = 0, y = 0, dx = 0, dy = 0;
        cpu_.Read(rect_addr, &x, 2);
        cpu_.Read(rect_addr + 2, &y, 2);
        cpu_.Read(rect_addr + 4, &dx, 2);
        cpu_.Read(rect_addr + 6, &dy, 2);

        int x_end = x + dx;
        int y_end = y + dy;

        if (flags & 0x00000002u /* IDF_RECT_FILL */) {
            for (int py = y; py < y_end; ++py) {
                for (int px = x; px < x_end; ++px) {
                    if (px >= 0 && px < 120 && py >= 0 && py < 160) {
                        fb_[py * 120 + px] = color_fill;
                    }
                }
            }
        }

        if (flags & 0x00000001u /* IDF_RECT_FRAME */) {
            for (int px = x; px < x_end; ++px) {
                if (px >= 0 && px < 120) {
                    if (y >= 0 && y < 160) fb_[y * 120 + px] = color_frame;
                    if (y_end - 1 >= 0 && y_end - 1 < 160) fb_[(y_end - 1) * 120 + px] = color_frame;
                }
            }
            for (int py = y; py < y_end; ++py) {
                if (py >= 0 && py < 160) {
                    if (x >= 0 && x < 120) fb_[py * 120 + x] = color_frame;
                    if (x_end - 1 >= 0 && x_end - 1 < 120) fb_[py * 120 + (x_end - 1)] = color_frame;
                }
            }
        }

        return 0u;
    }));

    // 7. BitBlt
    vtable.push_back(Register("IDisplay_BitBlt", [](auto& args) {
        (void)args; return 0u;
    }));

    // 8. Update
    vtable.push_back(Register("IDisplay_Update", [this](auto& args) {
        (void)args;
        if (sdl_tex_ && sdl_ren_) {
            SDL_UpdateTexture(sdl_tex_, nullptr, fb_.data(), 120 * sizeof(uint32_t));
            SDL_RenderClear(sdl_ren_);
            SDL_RenderCopy(sdl_ren_, sdl_tex_, nullptr, nullptr);
            SDL_RenderPresent(sdl_ren_);
        }
        return 0u;
    }));

    // 9. SetAnnunciators
    vtable.push_back(Register("IDisplay_SetAnnunciators", [](auto& args) {
        (void)args; return 0u;
    }));

    // 10. Backlight
    vtable.push_back(Register("IDisplay_Backlight", [](auto& args) {
        (void)args; return 0u;
    }));

    // 11. SetColor
    vtable.push_back(Register("IDisplay_SetColor", [this, to_rgba](auto& args) {
        uint32_t clr = args[1];
        uint32_t rgb = args[2];
        current_color_ = to_rgba(rgb);
        return rgb;
    }));

    // 12. GetSymbol
    vtable.push_back(Register("IDisplay_GetSymbol", [](auto& args) {
        (void)args; return 0u;
    }));

    // 13. DrawFrame
    vtable.push_back(Register("IDisplay_DrawFrame", [](auto& args) {
        (void)args; return 0u;
    }));

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    display_addr_ = ScratchAlloc(4);
    WriteU32(display_addr_, vtbl_addr);

    std::printf("[bridge] Initialized virtual IDisplay @ 0x%08x\n", display_addr_);
    return display_addr_;
}

uint32_t HleBridge::SetupSound() {
    std::vector<uint32_t> vtable;
    vtable.push_back(Register("ISound_AddRef", [](auto& args) { (void)args; return 1ull; }));
    vtable.push_back(Register("ISound_Release", [](auto& args) { (void)args; return 1ull; }));

    auto stub_sound = [](auto& args) { (void)args; return 0ull; };
    for (int i = 2; i < 11; ++i) {
        char name[64];
        std::sprintf(name, "ISound_Method%d", i);
        vtable.push_back(Register(name, stub_sound));
    }

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    uint32_t obj_addr = ScratchAlloc(4);
    WriteU32(obj_addr, vtbl_addr);
    std::printf("[bridge] Initialized virtual ISound @ 0x%08x\n", obj_addr);
    return obj_addr;
}

uint32_t HleBridge::SetupSoundPlayer() {
    std::vector<uint32_t> vtable;
    vtable.push_back(Register("ISoundPlayer_AddRef", [](auto& args) { (void)args; return 1ull; }));
    vtable.push_back(Register("ISoundPlayer_Release", [](auto& args) { (void)args; return 1ull; }));

    auto stub_player = [](auto& args) { (void)args; return 0ull; };
    for (int i = 2; i < 18; ++i) {
        char name[64];
        std::sprintf(name, "ISoundPlayer_Method%d", i);
        vtable.push_back(Register(name, stub_player));
    }

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    uint32_t obj_addr = ScratchAlloc(4);
    WriteU32(obj_addr, vtbl_addr);
    std::printf("[bridge] Initialized virtual ISoundPlayer @ 0x%08x\n", obj_addr);
    return obj_addr;
}

uint32_t HleBridge::CreateImageObject(uint16_t res_id, const std::string& res_file) {
    std::vector<uint32_t> vtable;
    // 1-2. IBase
    vtable.push_back(Register("IImage_AddRef", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t ref = ReadU32(po + 12);
        ref++;
        WriteU32(po + 12, ref);
        return static_cast<uint64_t>(ref);
    }));
    vtable.push_back(Register("IImage_Release", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t ref = ReadU32(po + 12);
        if (ref > 0) ref--;
        WriteU32(po + 12, ref);
        if (ref == 0) {
            uint32_t img_index = ReadU32(po + 8);
            if (img_index < images_.size() && images_[img_index] != nullptr) {
                SDL_FreeSurface(images_[img_index]);
                images_[img_index] = nullptr;
            }
        }
        return static_cast<uint64_t>(ref);
    }));
    // 3. Draw
    vtable.push_back(Register("IImage_Draw", [this](auto& args) {
        uint32_t po = args[0];
        int32_t x = static_cast<int32_t>(args[1]);
        int32_t y = static_cast<int32_t>(args[2]);

        uint32_t img_index = ReadU32(po + 8);
        if (img_index < images_.size()) {
            SDL_Surface* surface = images_[img_index];
            if (surface) {
                int sw = surface->w;
                int sh = surface->h;
                uint32_t* pixels = static_cast<uint32_t*>(surface->pixels);
                uint32_t colorkey = pixels[0];
                uint32_t pitch_words = surface->pitch / 4;

                int32_t draw_cx = static_cast<int32_t>(ReadU32(po + 24));
                int32_t draw_cy = static_cast<int32_t>(ReadU32(po + 28));
                int32_t src_x   = static_cast<int32_t>(ReadU32(po + 32));
                int32_t src_y   = static_cast<int32_t>(ReadU32(po + 36));
                if (draw_cx <= 0) draw_cx = sw;
                if (draw_cy <= 0) draw_cy = sh;

                for (int sy = 0; sy < draw_cy; ++sy) {
                    int isy = src_y + sy;
                    if (isy < 0 || isy >= sh) continue;
                    for (int sx = 0; sx < draw_cx; ++sx) {
                        int isx = src_x + sx;
                        if (isx < 0 || isx >= sw) continue;
                        uint32_t color = pixels[isy * pitch_words + isx];
                        if ((color & 0xFFFFFF00) == (colorkey & 0xFFFFFF00)) continue;
                        color |= 0xFF;

                        int px = x + sx;
                        int py = y + sy;
                        if (px >= 0 && px < 120 && py >= 0 && py < 160) {
                            fb_[py * 120 + px] = color;
                        }
                    }
                }
            }
        }
        return 0ull;
    }));
    // 4. DrawFrame
    vtable.push_back(Register("IImage_DrawFrame", [this](auto& args) {
        uint32_t po = args[0];
        int32_t nFrame = static_cast<int32_t>(args[1]);
        int32_t x = static_cast<int32_t>(args[2]);
        int32_t y = static_cast<int32_t>(args[3]);

        uint32_t img_index = ReadU32(po + 8);
        if (img_index < images_.size()) {
            SDL_Surface* surface = images_[img_index];
            if (surface) {
                int sw = surface->w;
                int sh = surface->h;
                uint32_t* pixels = static_cast<uint32_t*>(surface->pixels);
                uint32_t pitch_words = surface->pitch / 4;

                uint32_t n_frames = ReadU32(po + 16);
                if (n_frames == 0) n_frames = 1;

                uint32_t frame_width = ReadU32(po + 20);
                if (frame_width == 0) frame_width = sw / n_frames;

                int32_t draw_cx = static_cast<int32_t>(ReadU32(po + 24));
                int32_t draw_cy = static_cast<int32_t>(ReadU32(po + 28));
                int32_t user_sx = static_cast<int32_t>(ReadU32(po + 32));
                int32_t user_sy = static_cast<int32_t>(ReadU32(po + 36));
                if (draw_cx <= 0 || draw_cx > static_cast<int32_t>(frame_width)) draw_cx = frame_width;
                if (draw_cy <= 0) draw_cy = sh;

                int32_t base_sx = nFrame * static_cast<int32_t>(frame_width) + user_sx;
                uint32_t colorkey = pixels[0];

                for (int sy = 0; sy < draw_cy; ++sy) {
                    int isy = user_sy + sy;
                    if (isy < 0 || isy >= sh) continue;
                    for (int sx = 0; sx < draw_cx; ++sx) {
                        int isx = base_sx + sx;
                        if (isx < 0 || isx >= sw) continue;
                        uint32_t color = pixels[isy * pitch_words + isx];
                        if ((color & 0xFFFFFF00) == (colorkey & 0xFFFFFF00)) continue;
                        color |= 0xFF;

                        int px = x + sx;
                        int py = y + sy;
                        if (px >= 0 && px < 120 && py >= 0 && py < 160) {
                            fb_[py * 120 + px] = color;
                        }
                    }
                }
            }
        }
        return 0ull;
    }));
    // 5. GetInfo
    vtable.push_back(Register("IImage_GetInfo", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t info_ptr = args[1];
        if (info_ptr) {
            uint32_t img_index = ReadU32(po + 8);
            int width = 120;
            int height = 160;
            if (img_index < images_.size() && images_[img_index] != nullptr) {
                width = images_[img_index]->w;
                height = images_[img_index]->h;
            }
            WriteU32(info_ptr, width | (height << 16));
        }
        return 0ull;
    }));
    // 6. SetParm
    vtable.push_back(Register("IImage_SetParm", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t nParm = args[1];
        uint32_t p1 = args[2];
        uint32_t p2 = args[3];

        if (nParm == 4 /* IPARM_NFRAMES */) {
            WriteU32(po + 16, p1);
        } else if (nParm == 2 /* IPARM_CXFRAME */) {
            WriteU32(po + 20, p1);
        } else if (nParm == 0 /* IPARM_SIZE */) {
            WriteU32(po + 24, p1); // draw_cx
            WriteU32(po + 28, p2); // draw_cy
        } else if (nParm == 1 /* IPARM_OFFSET */) {
            WriteU32(po + 32, p1); // src_x
            WriteU32(po + 36, p2); // src_y
        }
        return 0ull;
    }));
    // 7-11. Anim/Stream stubs
    vtable.push_back(Register("IImage_Start", [](auto& args) { (void)args; return 0ull; }));
    vtable.push_back(Register("IImage_Stop", [](auto& args) { (void)args; return 0ull; }));
    vtable.push_back(Register("IImage_SetStream", [](auto& args) { (void)args; return 0ull; }));
    vtable.push_back(Register("IImage_HandleEvent", [](auto& args) { (void)args; return 0ull; }));
    vtable.push_back(Register("IImage_Notify", [](auto& args) { (void)args; return 0ull; }));

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    // Try decoding actual BMP data
    SDL_Surface* decoded = nullptr;
    std::shared_ptr<BarParser> bar = nullptr;
    if (!res_file.empty()) {
        auto it = bar_cache_.find(res_file);
        if (it != bar_cache_.end()) {
            bar = it->second;
        }
    } else if (!bar_cache_.empty()) {
        bar = bar_cache_.begin()->second;
    }

    if (bar) {
        std::vector<uint8_t> data;
        if (bar->GetResource(6, res_id, data) && !data.empty()) {
            uint32_t offset = data[0]; // bDataOffset specifies where the BMP file starts!
            if (offset < data.size()) {
                SDL_RWops* rw = SDL_RWFromMem(data.data() + offset, data.size() - offset);
                if (rw) {
                    SDL_Surface* surface = SDL_LoadBMP_RW(rw, 1);
                    if (surface) {
                        decoded = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_RGBA8888, 0);
                        SDL_FreeSurface(surface);
                    } else {
                        std::printf("[HLE] SDL_LoadBMP_RW failed for res_id = %d: %s\n", res_id, SDL_GetError());
                    }
                }
            }
        }
    }

    uint32_t img_index = images_.size();
    images_.push_back(decoded);

    // Allocate 48 bytes for structure (12 words)
    uint32_t obj_addr = ScratchAlloc(48);
    WriteU32(obj_addr, vtbl_addr);
    WriteU32(obj_addr + 4, res_id);
    WriteU32(obj_addr + 8, img_index);
    WriteU32(obj_addr + 12, 1); // ref_count
    WriteU32(obj_addr + 16, 1); // n_frames
    WriteU32(obj_addr + 20, 0); // frame_width
    WriteU32(obj_addr + 24, 0); // draw_cx (0 = whole surface)
    WriteU32(obj_addr + 28, 0); // draw_cy
    WriteU32(obj_addr + 32, 0); // src_x
    WriteU32(obj_addr + 36, 0); // src_y

    if (verbose_) {
        std::printf("[HLE] Created virtual IImage @ 0x%08x for res_id = %d (decoded: %s)\n",
                    obj_addr, res_id, decoded ? "SUCCESS" : "FAILED");
    }
    return obj_addr;
}

uint32_t HleBridge::SetupFile(std::FILE* f, const std::string& path) {
    std::vector<uint32_t> vtable;

    // 0. AddRef
    vtable.push_back(Register("IFile_AddRef", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t ref = ReadU32(po + 12);
        ref++;
        WriteU32(po + 12, ref);
        return static_cast<uint64_t>(ref);
    }));

    // 1. Release
    vtable.push_back(Register("IFile_Release", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t ref = ReadU32(po + 12);
        if (ref > 0) ref--;
        WriteU32(po + 12, ref);
        if (ref == 0) {
            uint32_t f_idx = ReadU32(po + 4);
            if (f_idx < files_.size() && files_[f_idx] != nullptr) {
                std::fclose(files_[f_idx]);
                files_[f_idx] = nullptr;
            }
        }
        return static_cast<uint64_t>(ref);
    }));

    // 2. Readable
    vtable.push_back(Register("IFile_Readable", [](auto& args) {
        (void)args; return 0ull; // SUCCESS
    }));

    // 3. Read
    vtable.push_back(Register("IFile_Read", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t dest_ptr = args[1];
        uint32_t nWant = args[2];

        uint32_t f_idx = ReadU32(po + 4);
        if (f_idx >= files_.size() || files_[f_idx] == nullptr) {
            return 0ull;
        }

        std::vector<uint8_t> buffer(nWant);
        size_t nRead = std::fread(buffer.data(), 1, nWant, files_[f_idx]);
        if (nRead > 0) {
            cpu_.Write(dest_ptr, buffer.data(), nRead);
        }
        return static_cast<uint64_t>(nRead);
    }));

    // 4. Cancel
    vtable.push_back(Register("IFile_Cancel", [](auto& args) {
        (void)args; return 0ull;
    }));

    // 5. Write
    vtable.push_back(Register("IFile_Write", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t src_ptr = args[1];
        uint32_t count = args[2];

        uint32_t f_idx = ReadU32(po + 4);
        if (f_idx >= files_.size() || files_[f_idx] == nullptr) {
            return 0ull;
        }

        std::vector<uint8_t> buffer(count);
        cpu_.Read(src_ptr, buffer.data(), count);
        size_t nWritten = std::fwrite(buffer.data(), 1, count, files_[f_idx]);
        std::fflush(files_[f_idx]);
        return static_cast<uint64_t>(nWritten);
    }));

    // 6. GetInfo
    vtable.push_back(Register("IFile_GetInfo", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t info_ptr = args[1];

        uint32_t f_idx = ReadU32(po + 4);
        if (f_idx >= files_.size() || files_[f_idx] == nullptr) {
            return 2ull; // EFAILED
        }

        if (info_ptr) {
            std::FILE* f = files_[f_idx];
            long current = std::ftell(f);
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            std::fseek(f, current, SEEK_SET);

            WriteU32(info_ptr, size);
            WriteU32(info_ptr + 4, 0); // Date stub
            WriteU32(info_ptr + 8, 0); // Attrib stub
        }
        return 0ull; // SUCCESS
    }));

    // 7. Seek
    vtable.push_back(Register("IFile_Seek", [this](auto& args) {
        uint32_t po = args[0];
        uint32_t seek_type = args[1];
        int32_t position = static_cast<int32_t>(args[2]);

        uint32_t f_idx = ReadU32(po + 4);
        if (f_idx >= files_.size() || files_[f_idx] == nullptr) {
            return 2ull; // EFAILED
        }

        int origin = SEEK_SET;
        if (seek_type == 1 /* _SEEK_CURRENT */) origin = SEEK_CUR;
        else if (seek_type == 2 /* _SEEK_END */) origin = SEEK_END;

        int ret = std::fseek(files_[f_idx], position, origin);
        return ret == 0 ? 0ull : 2ull;
    }));

    // 8. Truncate
    vtable.push_back(Register("IFile_Truncate", [](auto& args) {
        (void)args; return 0ull;
    }));

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    uint32_t f_idx = files_.size();
    files_.push_back(f);

    uint32_t obj_addr = ScratchAlloc(16);
    WriteU32(obj_addr, vtbl_addr);
    WriteU32(obj_addr + 4, f_idx);
    WriteU32(obj_addr + 8, 0);
    WriteU32(obj_addr + 12, 1);

    return obj_addr;
}

uint32_t HleBridge::SetupFileMgr() {
    std::vector<uint32_t> vtable;

    // 0-1. IBase
    vtable.push_back(Register("IFileMgr_AddRef", [](auto& args) { (void)args; return 1ull; }));
    vtable.push_back(Register("IFileMgr_Release", [](auto& args) { (void)args; return 1ull; }));

    // 2. OpenFile
    vtable.push_back(Register("IFileMgr_OpenFile", [this](auto& args) {
        uint32_t path_ptr = args[1];
        uint32_t mode = args[2];

        std::string guest_path = ReadStr(path_ptr);
        
        std::string path = guest_path;
        if (path.rfind("fs:/", 0) == 0) {
            path = path.substr(4);
        } else if (path.rfind("fs:", 0) == 0) {
            path = path.substr(3);
        }
        while (!path.empty() && (path[0] == '/' || path[0] == '\\')) {
            path = path.substr(1);
        }
        mkdir("durendal_fs", 0777);
        std::string host_path = "durendal_fs/" + path;

        const char* host_mode = "rb";
        if (mode & 0x0004 /* _OFM_CREATE */) {
            host_mode = "w+b";
        } else if (mode & 0x0002 /* _OFM_READWRITE */) {
            std::FILE* test = std::fopen(host_path.c_str(), "rb");
            if (!test) {
                host_mode = "w+b";
            } else {
                std::fclose(test);
                host_mode = "r+b";
            }
        } else if (mode & 0x0008 /* _OFM_APPEND */) {
            host_mode = "a+b";
        }

        std::FILE* f = std::fopen(host_path.c_str(), host_mode);
        if (verbose_) {
            std::printf("[HLE] IFileMgr_OpenFile: guest='%s' -> host='%s' (mode: %s) -> %s\n",
                        guest_path.c_str(), host_path.c_str(), host_mode, f ? "SUCCESS" : "FAILED");
        }

        if (!f) {
            return 0ull;
        }

        uint32_t file_obj = SetupFile(f, host_path);
        return static_cast<uint64_t>(file_obj);
    }));

    // 3. GetInfo
    vtable.push_back(Register("IFileMgr_GetInfo", [this](auto& args) {
        uint32_t path_ptr = args[1];
        uint32_t info_ptr = args[2];

        std::string guest_path = ReadStr(path_ptr);
        std::string path = guest_path;
        if (path.rfind("fs:/", 0) == 0) path = path.substr(4);
        else if (path.rfind("fs:", 0) == 0) path = path.substr(3);
        while (!path.empty() && (path[0] == '/' || path[0] == '\\')) path = path.substr(1);
        std::string host_path = "durendal_fs/" + path;

        struct stat st;
        if (stat(host_path.c_str(), &st) == 0) {
            if (info_ptr) {
                WriteU32(info_ptr, st.st_size);
                WriteU32(info_ptr + 4, st.st_mtime);
                WriteU32(info_ptr + 8, S_ISDIR(st.st_mode) ? 0x10 : 0);
            }
            return 0ull;
        }
        return 2ull;
    }));

    // 4. Remove
    vtable.push_back(Register("IFileMgr_Remove", [this](auto& args) {
        uint32_t path_ptr = args[1];
        std::string guest_path = ReadStr(path_ptr);
        std::string path = guest_path;
        if (path.rfind("fs:/", 0) == 0) path = path.substr(4);
        else if (path.rfind("fs:", 0) == 0) path = path.substr(3);
        while (!path.empty() && (path[0] == '/' || path[0] == '\\')) path = path.substr(1);
        std::string host_path = "durendal_fs/" + path;

        int ret = std::remove(host_path.c_str());
        return ret == 0 ? 0ull : 2ull;
    }));

    // 5. MkDir
    vtable.push_back(Register("IFileMgr_MkDir", [this](auto& args) {
        uint32_t path_ptr = args[1];
        std::string guest_path = ReadStr(path_ptr);
        std::string path = guest_path;
        if (path.rfind("fs:/", 0) == 0) path = path.substr(4);
        else if (path.rfind("fs:", 0) == 0) path = path.substr(3);
        while (!path.empty() && (path[0] == '/' || path[0] == '\\')) path = path.substr(1);
        std::string host_path = "durendal_fs/" + path;

        int ret = mkdir(host_path.c_str(), 0777);
        return ret == 0 ? 0ull : 2ull;
    }));

    // 6-12. Other stubs
    auto stub = [](auto& args) { (void)args; return 0ull; };
    for (int i = 6; i <= 12; ++i) {
        vtable.push_back(Register("IFileMgr_Stub", stub));
    }

    uint32_t vtbl_addr = ScratchAlloc(vtable.size() * 4);
    for (size_t i = 0; i < vtable.size(); ++i) {
        WriteU32(vtbl_addr + i * 4, vtable[i]);
    }

    uint32_t obj_addr = ScratchAlloc(4);
    WriteU32(obj_addr, vtbl_addr);
    std::printf("[bridge] Initialized virtual IFileMgr @ 0x%08x\n", obj_addr);
    return obj_addr;
}

// --- Prompt Interactivity Implementation ---

static void DrawBox(std::vector<uint32_t>& fb, int x, int y, int w, int h, uint32_t fill_color, uint32_t border_color) {
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            int px = x + col;
            int py = y + row;
            if (px >= 0 && px < 120 && py >= 0 && py < 160) {
                if (row == 0 || row == h - 1 || col == 0 || col == w - 1) {
                    fb[py * 120 + px] = border_color;
                } else {
                    fb[py * 120 + px] = fill_color;
                }
            }
        }
    }
}

void HleBridge::DrawString(const std::string& str, int x, int y, uint32_t color) {
    int cur_x = x;
    for (char c : str) {
        DrawChar(c, cur_x, y, color);
        cur_x += 6;
    }
}

void HleBridge::DrawPrompt() {
    if (fb_.size() != fb_backup_.size()) {
        std::fill(fb_.begin(), fb_.end(), 0x000000FFu);
    } else {
        fb_ = fb_backup_;
    }

    uint32_t bg_color = 0x1A1A1AFFu;      // very dark gray
    uint32_t border_color = 0xCCCCCCFFu;  // light gray
    uint32_t text_color = 0xFFFFFFFFu;    // white
    uint32_t sel_bg_color = 0xAA5500FFu;  // dark orange/brown
    uint32_t sel_text_color = 0xFFFFFFFFu;
    uint32_t unsel_text_color = 0xAAAAAAFFu; // dim gray

    DrawBox(fb_, 4, 10, 112, 140, bg_color, border_color);
    DrawString(prompt_title_, 12, 16, 0x00FF00FFu); // green title
    
    for (int x = 8; x < 112; ++x) {
        fb_[26 * 120 + x] = border_color;
    }

    int cur_y = 32;
    for (const auto& line : prompt_desc_lines_) {
        if (line.empty()) continue;
        DrawString(line, 10, cur_y, text_color);
        cur_y += 10;
    }

    cur_y += 2;
    for (int x = 8; x < 112; ++x) {
        fb_[cur_y * 120 + x] = 0x444444FFu;
    }
    cur_y += 6;

    for (size_t i = 0; i < prompt_btn_ids_.size(); ++i) {
        uint16_t btn_id = prompt_btn_ids_[i];
        std::string btn_text = "Button " + std::to_string(btn_id);
        
        auto it = bar_cache_.find(prompt_bar_file_);
        if (it != bar_cache_.end()) {
            std::vector<uint8_t> data;
            if (it->second->GetResource(1, btn_id, data)) {
                if (!data.empty()) {
                    uint8_t charset = data[0];
                    std::string parsed;
                    if (charset == 0xFF && data.size() >= 2 && data[1] == 0xFE) {
                        for (size_t k = 2; k + 1 < data.size(); k += 2) {
                            parsed += static_cast<char>(data[k]);
                        }
                    } else {
                        size_t start = (charset == 0x02 || charset == 0x03) ? 1 : 0;
                        for (size_t k = start; k < data.size(); ++k) {
                            parsed += static_cast<char>(data[k]);
                        }
                    }
                    if (!parsed.empty()) btn_text = parsed;
                }
            }
        }

        if (static_cast<int>(i) == prompt_selected_idx_) {
            DrawBox(fb_, 8, cur_y - 1, 104, 9, sel_bg_color, sel_bg_color);
            DrawString("> " + btn_text, 10, cur_y, sel_text_color);
        } else {
            DrawString("  " + btn_text, 10, cur_y, unsel_text_color);
        }
        cur_y += 10;
    }

    if (sdl_tex_ && sdl_ren_) {
        SDL_UpdateTexture(sdl_tex_, nullptr, fb_.data(), 120 * sizeof(uint32_t));
        SDL_RenderClear(sdl_ren_);
        SDL_RenderCopy(sdl_ren_, sdl_tex_, nullptr, nullptr);
        SDL_RenderPresent(sdl_ren_);
    }
}

void HleBridge::HandlePromptKey(uint32_t avk) {
    if (!prompt_active_) return;

    if (avk == 0xE031) { // AVK_UP
        if (prompt_selected_idx_ > 0) {
            prompt_selected_idx_--;
            DrawPrompt();
        }
    } else if (avk == 0xE032) { // AVK_DOWN
        if (prompt_selected_idx_ < static_cast<int>(prompt_btn_ids_.size()) - 1) {
            prompt_selected_idx_++;
            DrawPrompt();
        }
    } else if (avk == 0xE035) { // AVK_SELECT
        if (prompt_selected_idx_ >= 0 && prompt_selected_idx_ < static_cast<int>(prompt_btn_ids_.size())) {
            pending_command_ = prompt_btn_ids_[prompt_selected_idx_];
            has_pending_command_ = true;
            prompt_active_ = false;
            
            fb_ = fb_backup_;
            if (sdl_tex_ && sdl_ren_) {
                SDL_UpdateTexture(sdl_tex_, nullptr, fb_.data(), 120 * sizeof(uint32_t));
                SDL_RenderClear(sdl_ren_);
                SDL_RenderCopy(sdl_ren_, sdl_tex_, nullptr, nullptr);
                SDL_RenderPresent(sdl_ren_);
            }
        }
    } else if (avk == 0xE030) { // AVK_CLR
        pending_command_ = prompt_def_btn_;
        has_pending_command_ = true;
        prompt_active_ = false;
        
        fb_ = fb_backup_;
        if (sdl_tex_ && sdl_ren_) {
            SDL_UpdateTexture(sdl_tex_, nullptr, fb_.data(), 120 * sizeof(uint32_t));
            SDL_RenderClear(sdl_ren_);
            SDL_RenderCopy(sdl_ren_, sdl_tex_, nullptr, nullptr);
            SDL_RenderPresent(sdl_ren_);
        }
    }
}

bool HleBridge::GetPendingPromptCommand(uint32_t& cmd) {
    if (has_pending_command_) {
        cmd = pending_command_;
        has_pending_command_ = false;
        return true;
    }
    return false;
}

} // namespace durendal
