#pragma once

#include <string>
#include <cstdint>

namespace durendal {

// Parse the ClassID of the applet from its MIF file.
// Returns 0 on failure.
uint32_t ParseMifClassId(const std::string& mif_path);

} // namespace durendal
