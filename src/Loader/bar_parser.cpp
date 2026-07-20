#include "Loader/bar_parser.h"
#include <cstdio>
#include <vector>
#include <cstring>
#include <iostream>

namespace durendal {
namespace {

uint16_t Read16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t Read32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

} // namespace

bool BarParser::Load(const std::string& filepath) {
    std::FILE* f = std::fopen(filepath.c_str(), "rb");
    if (!f) {
        std::cerr << "BarParser: failed to open file " << filepath << std::endl;
        return false;
    }

    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);

    if (size < 28) { // Minimum BAR header size is 28 bytes
        std::fclose(f);
        std::cerr << "BarParser: file too small " << filepath << std::endl;
        return false;
    }

    std::vector<uint8_t> buffer(size);
    if (std::fread(buffer.data(), 1, size, f) != static_cast<size_t>(size)) {
        std::fclose(f);
        std::cerr << "BarParser: failed to read file " << filepath << std::endl;
        return false;
    }
    std::fclose(f);

    const uint8_t* header = buffer.data();
    if (header[0] != 0x11) {
        std::cerr << "BarParser: invalid BAR magic: " << std::hex << static_cast<int>(header[0]) << std::dec << std::endl;
        return false;
    }

    uint16_t num_map_entries = Read16(&header[6]);
    uint32_t offset_to_map = Read32(&header[8]);
    uint32_t map_size = Read32(&header[12]);
    uint32_t offset_to_offsets = Read32(&header[16]);
    uint32_t num_offsets = Read32(&header[20]);
    uint32_t offset_to_rsc_data = Read32(&header[24]);
    uint32_t rsc_data_size = Read32(&header[28]); // Wait, let's verify if the size of header is 32 bytes!
    // Yes! Let's check BREW_BAR_FORMAT.md:
    // struct bar_header_t {
    //     uint8_t file_type; // 1 byte (0)
    //     uint8_t padding; // 1 byte (1)
    //     uint16_t version; // 2 bytes (2)
    //     uint16_t oldest_version; // 2 bytes (4)
    //     uint16_t num_map_entries; // 2 bytes (6)
    //     uint32_t offset_to_map; // 4 bytes (8)
    //     uint32_t map_size; // 4 bytes (12)
    //     uint32_t offset_to_offsets; // 4 bytes (16)
    //     uint32_t num_offsets; // 4 bytes (20)
    //     uint32_t offset_to_rsc_data; // 4 bytes (24)
    //     uint32_t rsc_data_size; // 4 bytes (28)
    // }; -> total size = 32 bytes. Correct!

    if (offset_to_map + num_map_entries * 8 > static_cast<uint32_t>(size) ||
        offset_to_offsets + num_offsets * 4 > static_cast<uint32_t>(size)) {
        std::cerr << "BarParser: invalid offset table or map bounds" << std::endl;
        return false;
    }

    std::vector<uint32_t> offset_table(num_offsets);
    for (uint32_t i = 0; i < num_offsets; ++i) {
        offset_table[i] = Read32(&buffer[offset_to_offsets + i * 4]);
    }

    for (uint16_t i = 0; i < num_map_entries; ++i) {
        const uint8_t* entry = &buffer[offset_to_map + i * 8];
        uint16_t resource_type = Read16(&entry[0]);
        uint16_t first_id = Read16(&entry[2]);
        uint16_t add_ids = Read16(&entry[4]);
        uint16_t offset_table_idx = Read16(&entry[6]);

        for (uint32_t j = 0; j <= add_ids; ++j) {
            uint32_t cur_id = first_id + j;
            uint32_t cur_offset_idx = offset_table_idx + j;
            if (cur_offset_idx >= num_offsets) {
                break;
            }

            uint32_t offset = offset_table[cur_offset_idx];
            uint32_t next_offset = (cur_offset_idx + 1 >= num_offsets) ? static_cast<uint32_t>(size) : offset_table[cur_offset_idx + 1];

            if (offset > static_cast<uint32_t>(size) || next_offset > static_cast<uint32_t>(size) || offset > next_offset) {
                continue;
            }

            uint32_t res_size = next_offset - offset;
            std::vector<uint8_t> res_data(buffer.begin() + offset, buffer.begin() + offset + res_size);

            // If it is RESTYPE_IMAGE (6), it has an AEEResBlob header where the first byte is data offset.
            // But let's check: does Durendal's HLE API expect us to strip the AEEResBlob header, or do we keep it?
            // Wait! The actual resource file in BAR format has the header. If the game accesses the resource via 
            // IShell_LoadResImage or similar, does it expect the raw image data or the whole blob?
            // Actually, the game receives the resource block as a pointer. Let's keep the raw bytes exactly as is,
            // or provide a helper to extract. To remain fully generic, our BarParser should store the RAW bytes 
            // of the resource block including any headers. That way the HLE implementation can decide what to strip.
            // This is cleaner and more correct because it preserves the exact bytes stored in the BAR.
            resources_[MakeKey(resource_type, cur_id)] = std::move(res_data);
        }
    }

    return true;
}

bool BarParser::GetResource(uint16_t type, uint32_t id, std::vector<uint8_t>& out_data) const {
    auto it = resources_.find(MakeKey(type, id));
    if (it == resources_.end()) {
        return false;
    }
    out_data = it->second;
    return true;
}

bool BarParser::HasResource(uint16_t type, uint32_t id) const {
    return resources_.find(MakeKey(type, id)) != resources_.end();
}

std::vector<uint32_t> BarParser::GetResourceIds(uint16_t type) const {
    std::vector<uint32_t> ids;
    for (auto const& [key, data] : resources_) {
        uint16_t res_type = static_cast<uint16_t>(key >> 32);
        uint32_t res_id = static_cast<uint32_t>(key & 0xFFFFFFFF);
        if (res_type == type) {
            ids.push_back(res_id);
        }
    }
    return ids;
}

uint16_t BarParser::FindResourceType(uint32_t id) const {
    for (const auto& [key, data] : resources_) {
        if ((key & 0xFFFFFFFFu) == id) {
            return static_cast<uint16_t>(key >> 32);
        }
    }
    return 0;
}

} // namespace durendal
