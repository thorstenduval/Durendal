#include "Loader/mod_loader.h"
#include "Cpu/unicorn_cpu.h"
#include <cstdio>
#include <vector>
#include <iostream>

namespace durendal {

uint32_t LoadModFile(ArmCpu& cpu, const std::string& mod_path, uint32_t base_addr, uint32_t helper_table_addr) {
    std::FILE* f = std::fopen(mod_path.c_str(), "rb");
    if (!f) {
        std::cerr << "ModLoader: failed to open .mod file: " << mod_path << std::endl;
        return 0;
    }

    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);

    if (size <= 0) {
        std::fclose(f);
        std::cerr << "ModLoader: .mod file is empty: " << mod_path << std::endl;
        return 0;
    }

    std::vector<uint8_t> mod_data(size);
    if (std::fread(mod_data.data(), 1, size, f) != static_cast<size_t>(size)) {
        std::fclose(f);
        std::cerr << "ModLoader: failed to read .mod file: " << mod_path << std::endl;
        return 0;
    }
    std::fclose(f);

    // Map memory for the module. Size includes 8 byte prefix.
    size_t total_size = size + 8;
    // Align up to a page boundary (4KB)
    size_t aligned_size = (total_size + 4095) & ~4095;

    if (!cpu.Map(base_addr, aligned_size, UC_PROT_ALL)) {
        std::cerr << "ModLoader: failed to map module memory: " << cpu.last_error() << std::endl;
        return 0;
    }

    // Write prefix:
    // Offset 0: AEESTDLIB_VER = 0x00010000
    uint32_t stdlib_ver = 0x00010000;
    if (!cpu.Write(base_addr, &stdlib_ver, sizeof(stdlib_ver))) {
        std::cerr << "ModLoader: failed to write version to base: " << cpu.last_error() << std::endl;
        return 0;
    }

    // Offset 4: Pointer to AEEHelperFuncs table
    if (!cpu.Write(base_addr + 4, &helper_table_addr, sizeof(helper_table_addr))) {
        std::cerr << "ModLoader: failed to write helper table pointer to base+4: " << cpu.last_error() << std::endl;
        return 0;
    }

    // Offset 8: Code of the .mod file
    if (!cpu.Write(base_addr + 8, mod_data.data(), size)) {
        std::cerr << "ModLoader: failed to write .mod data to base+8: " << cpu.last_error() << std::endl;
        return 0;
    }

    cpu.FlushTb();

    std::printf("[loader] Loaded %s (%ld bytes) at 0x%08x\n", mod_path.c_str(), size, base_addr);
    std::printf("         └─ helper_ver: 0x%08x, helper_ptr: 0x%08x, entry: 0x%08x\n", stdlib_ver, helper_table_addr, base_addr + 8);

    return base_addr + 8;
}

} // namespace durendal
