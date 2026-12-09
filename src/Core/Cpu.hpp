// Thin C++ wrapper over Unicorn for a little-endian ARM (ARM/Thumb) core.
#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <string>
#include <unicorn/unicorn.h>

namespace durendal {

class Cpu {
public:
    using CodeHook = std::function<void(uint32_t pc)>;
    using FaultHook = std::function<void(const std::string& what, uint32_t addr)>;

    Cpu() = default;
    ~Cpu();
    Cpu(const Cpu&) = delete;
    Cpu& operator=(const Cpu&) = delete;

    bool Init();
    bool Map(uint32_t addr, uint32_t size, uint32_t perms = UC_PROT_ALL);
    bool Write(uint32_t addr, const void* data, size_t n);
    bool Read(uint32_t addr, void* out, size_t n) const;

    uint32_t Reg(int id) const;
    void SetReg(int id, uint32_t v);

    // Run from `pc` until it reaches `until`. `pc` bit0 selects Thumb.
    // Returns false on a fault or when the instruction budget/timeout trips.
    bool Run(uint32_t pc, uint32_t until, uint64_t timeout_us, std::string* err = nullptr);
    void Stop();

    // Fire `hook` whenever execution reaches an address in [begin, end).
    void HookRange(uint32_t begin, uint32_t end, CodeHook hook);
    void SetFaultHook(FaultHook h) { fault_ = std::move(h); }
    // Optional full instruction trace (slow).
    void SetTrace(bool on);

    uc_engine* raw() const { return uc_; }
    uint64_t instructions() const { return insn_count_; }

private:
    static bool OnUnmapped(uc_engine*, uc_mem_type, uint64_t, int, int64_t, void*);
    uc_engine* uc_ = nullptr;
    CodeHook code_;
    FaultHook fault_;
    uc_hook trace_hook_ = 0;
    uint64_t insn_count_ = 0;
};

} // namespace durendal
