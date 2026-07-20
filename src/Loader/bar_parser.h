#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>

namespace durendal {

struct BarResource {
    uint16_t type;
    uint32_t id;
    std::vector<uint8_t> data;
};

class BarParser {
public:
    BarParser() = default;
    
    // Loads and parses a BREW .BAR file
    bool Load(const std::string& filepath);
    
    // Get resource by type and ID
    bool GetResource(uint16_t type, uint32_t id, std::vector<uint8_t>& out_data) const;
    
    // Check if resource exists
    bool HasResource(uint16_t type, uint32_t id) const;

    // Get all resource IDs for a given type
    std::vector<uint32_t> GetResourceIds(uint16_t type) const;

    // Find resource type by ID
    uint16_t FindResourceType(uint32_t id) const;

private:
    static uint64_t MakeKey(uint16_t type, uint32_t id) {
        return (static_cast<uint64_t>(type) << 32) | id;
    }

    // Key is combined type and ID
    std::unordered_map<uint64_t, std::vector<uint8_t>> resources_;
};

} // namespace durendal
