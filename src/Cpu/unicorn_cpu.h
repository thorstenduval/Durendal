#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <unicorn/unicorn.h>

namespace durendal {

class ArmCpu {
public:
    ArmCpu() = default;
    ~ArmCpu();
    ArmCpu(const ArmCpu&) = delete;
    ArmCpu& operator=(const ArmCpu&) = delete;

    // Open an ARM little-endian engine. Returns false on failure.
    bool Init();

    // Map a guest memory region. perms is a combination of UC_PROT_* flags.
    bool Map(uint64_t addr, size_t size, uint32_t perms);

    // Read/write guest memory
    bool Write(uint64_t addr, const void* data, size_t n);
    bool Read(uint64_t addr, void* out, size_t n);

    // Read/write registers
    void SetReg(int reg_id, uint32_t value);
    uint32_t GetReg(int reg_id);

    // Run emulation from begin until pc reaches until
    bool Run(uint64_t begin, uint64_t until, uint64_t timeout_us = 0, size_t count = 0);

    // Flush TB cache (useful after writing new instructions)
    void FlushTb();

    uc_engine* raw() const { return uc_; }
    const std::string& last_error() const { return last_error_; }

    struct Region {
        uint64_t addr;
        uint64_t size;
        uint32_t perms;
    };
    const std::vector<Region>& regions() const { return regions_; }

private:
    bool Check(uc_err err, const char* what);

    uc_engine* uc_ = nullptr;
    std::string last_error_;
    std::vector<Region> regions_;
};

// Simple CPU verification test
bool RunCpuSelfTest();

} // namespace durendal
