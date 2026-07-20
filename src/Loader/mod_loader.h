#pragma once

#include <string>
#include <cstdint>

namespace durendal {

class ArmCpu;

// Loads a .mod file into the CPU at the specified base address.
// Leaves 8 bytes prefix for helper version and helper pointer.
// Returns the entry point address (base_addr + 8) or 0 on failure.
uint32_t LoadModFile(ArmCpu& cpu, const std::string& mod_path, uint32_t base_addr, uint32_t helper_table_addr);

} // namespace durendal
