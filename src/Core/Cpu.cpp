#include "Core/Cpu.hpp"
#include <cstdio>

namespace durendal {

Cpu::~Cpu() { if (uc_) uc_close(uc_); }

bool Cpu::Init() {
    if (uc_open(UC_ARCH_ARM, UC_MODE_ARM, &uc_) != UC_ERR_OK) return false;
    uc_ctl_set_cpu_model(uc_, UC_CPU_ARM_926);
    uc_hook h;
    uc_hook_add(uc_, &h, UC_HOOK_MEM_READ_UNMAPPED | UC_HOOK_MEM_WRITE_UNMAPPED | UC_HOOK_MEM_FETCH_UNMAPPED,
                (void*)OnUnmapped, this, 1, 0);
    return true;
}

bool Cpu::OnUnmapped(uc_engine* uc, uc_mem_type type, uint64_t addr, int size, int64_t, void* user) {
    auto* self = static_cast<Cpu*>(user);
    const char* what = type == UC_MEM_FETCH_UNMAPPED ? "fetch from unmapped"
                     : type == UC_MEM_WRITE_UNMAPPED ? "write to unmapped" : "read from unmapped";
    if (self->fault_) self->fault_(what, (uint32_t)addr);
    return false;
}

bool Cpu::Map(uint32_t addr, uint32_t size, uint32_t perms) {
    return uc_mem_map(uc_, addr, size, perms) == UC_ERR_OK;
}
bool Cpu::Write(uint32_t addr, const void* d, size_t n) { return uc_mem_write(uc_, addr, d, n) == UC_ERR_OK; }
bool Cpu::Read(uint32_t addr, void* o, size_t n) const { return uc_mem_read(uc_, addr, o, n) == UC_ERR_OK; }

uint32_t Cpu::Reg(int id) const { uint32_t v = 0; uc_reg_read(uc_, id, &v); return v; }
void Cpu::SetReg(int id, uint32_t v) { uc_reg_write(uc_, id, &v); }

void Cpu::HookRange(uint32_t begin, uint32_t end, CodeHook hook) {
    code_ = std::move(hook);
    uc_hook h;
    uc_hook_add(uc_, &h, UC_HOOK_CODE, (void*)+[](uc_engine*, uint64_t addr, uint32_t, void* u) {
        auto* self = static_cast<Cpu*>(u);
        self->code_((uint32_t)addr);
    }, this, begin, end - 1);
}

void Cpu::SetTrace(bool on) {
    if (on && !trace_hook_) {
        uc_hook_add(uc_, &trace_hook_, UC_HOOK_CODE, (void*)+[](uc_engine* uc, uint64_t addr, uint32_t sz, void*) {
            uint32_t r0, r1, lr; uc_reg_read(uc, UC_ARM_REG_R0, &r0); uc_reg_read(uc, UC_ARM_REG_R1, &r1);
            uc_reg_read(uc, UC_ARM_REG_LR, &lr);
            std::fprintf(stderr, "  [trace] %08llx (%u) r0=%08x r1=%08x lr=%08x\n", (unsigned long long)addr, sz, r0, r1, lr);
        }, nullptr, 1, 0);
    } else if (!on && trace_hook_) { uc_hook_del(uc_, trace_hook_); trace_hook_ = 0; }
}

bool Cpu::Run(uint32_t pc, uint32_t until, uint64_t timeout_us, std::string* err) {
    uc_err e = uc_emu_start(uc_, pc, until, timeout_us, 0);
    if (e != UC_ERR_OK) {
        if (err) *err = uc_strerror(e);
        return false;
    }
    // A timeout stops emulation silently; detect by checking pc.
    if (Reg(UC_ARM_REG_PC) != until) { if (err) *err = "timeout"; return false; }
    return true;
}

void Cpu::Stop() { uc_emu_stop(uc_); }

} // namespace durendal
