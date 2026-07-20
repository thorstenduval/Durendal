#include "Loader/mif_parser.h"
#include "Loader/bar_parser.h"
#include <iostream>

namespace durendal {

uint32_t ParseMifClassId(const std::string& mif_path) {
    BarParser parser;
    if (!parser.Load(mif_path)) {
        std::cerr << "MifParser: failed to load mif " << mif_path << std::endl;
        return 0;
    }

    constexpr uint16_t RESTYPE_BINARY = 0x5000;
    std::vector<uint32_t> ids = parser.GetResourceIds(RESTYPE_BINARY);

    uint32_t app_class_id = 0;
    for (uint32_t id : ids) {
        std::vector<uint8_t> data;
        if (parser.GetResource(RESTYPE_BINARY, id, data)) {
            if (data.size() >= 4) {
                uint32_t clsid = static_cast<uint32_t>(data[0] | (data[1] << 8) | (data[2] << 16) | (data[3] << 24));
                // Applet ClassIDs are typically >= 0x01000000.
                if (clsid >= 0x01000000 && clsid > app_class_id) {
                    app_class_id = clsid;
                }
            }
        }
    }

    return app_class_id;
}

} // namespace durendal
