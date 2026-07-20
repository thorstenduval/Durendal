#include "Cpu/unicorn_cpu.h"
#include <cstdio>

namespace durendal {

ArmCpu::~ArmCpu() {
    if (uc_) {
        uc_close(uc_);
    }
}

bool ArmCpu::Check(uc_err err, const char* what) {
    if (err == UC_ERR_OK) return true;
    last_error_ = std::string(what) + ": " + uc_strerror(err);
    return false;
}

bool ArmCpu::Init() {
    // ARMv5TE core, little-endian mode
    return Check(uc_open(UC_ARCH_ARM, UC_MODE_ARM, &uc_), "uc_open");
}

bool ArmCpu::Map(uint64_t addr, size_t size, uint32_t perms) {
    // Ensure size is page-aligned (4KB pages in Unicorn)
    size_t aligned_size = (size + 0xfff) & ~0xfff;
    if (!Check(uc_mem_map(uc_, addr, aligned_size, perms), "uc_mem_map")) {
        return false;
    }
    regions_.push_back({addr, aligned_size, perms});
    return true;
}

bool ArmCpu::Write(uint64_t addr, const void* data, size_t n) {
    return Check(uc_mem_write(uc_, addr, data, n), "uc_mem_write");
}

bool ArmCpu::Read(uint64_t addr, void* out, size_t n) {
    return Check(uc_mem_read(uc_, addr, out, n), "uc_mem_read");
}

void ArmCpu::SetReg(int reg_id, uint32_t value) {
    uc_reg_write(uc_, reg_id, &value);
}

uint32_t ArmCpu::GetReg(int reg_id) {
    uint32_t value = 0;
    uc_reg_read(uc_, reg_id, &value);
    return value;
}

bool ArmCpu::Run(uint64_t begin, uint64_t until, uint64_t timeout_us, size_t count) {
    return Check(uc_emu_start(uc_, begin, until, timeout_us, count), "uc_emu_start");
}

void ArmCpu::FlushTb() {
    uc_ctl_flush_tb(uc_);
}

bool RunCpuSelfTest() {
    constexpr uint64_t kBase = 0x1000;
    ArmCpu cpu;
    if (!cpu.Init()) {
        std::fprintf(stderr, "[selftest] CPU Init failed: %s\n", cpu.last_error().c_str());
        return false;
    }
    if (!cpu.Map(kBase, 0x1000, UC_PROT_ALL)) {
        std::fprintf(stderr, "[selftest] CPU Map failed: %s\n", cpu.last_error().c_str());
        return false;
    }

    // Hand-assembled ARMv5 instructions:
    // mov r0, #42       -> 0xe3a0002a
    // add r0, r0, #1    -> 0xe2800001
    const uint32_t code[] = { 0xe3a0002a, 0xe2800001 };
    if (!cpu.Write(kBase, code, sizeof(code))) {
        std::fprintf(stderr, "[selftest] CPU Write failed: %s\n", cpu.last_error().c_str());
        return false;
    }

    if (!cpu.Run(kBase, kBase + sizeof(code))) {
        std::fprintf(stderr, "[selftest] CPU Run failed: %s\n", cpu.last_error().c_str());
        return false;
    }

    uint32_t r0 = cpu.GetReg(UC_ARM_REG_R0);
    std::printf("[selftest] CPU self-test: r0 = %u (expected 43)\n", r0);
    return r0 == 43;
}

} // namespace durendal
