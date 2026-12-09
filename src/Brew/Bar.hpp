// BREW resource files (.bar / .mif share the same container format).
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace durendal {

enum : uint16_t { RESTYPE_STRING = 1, RESTYPE_IMAGE = 6, RESTYPE_BINARY = 0x5000 };

class BarFile {
public:
    bool Load(const std::string& path);
    const std::vector<uint8_t>* Get(uint16_t type, uint32_t id) const;
    // Resource of any type with this id (first match), e.g. for LoadResObject.
    const std::vector<uint8_t>* GetAny(uint32_t id, uint16_t* type = nullptr) const;
    std::vector<uint32_t> Ids(uint16_t type) const;
    std::optional<std::string> GetString(uint32_t id) const;      // UTF-8
    std::optional<std::u16string> GetWString(uint32_t id) const;  // UTF-16
    // Strip the AEEResBlob header from an image/binary blob. Returns mime type via `mime`.
    static bool Unblob(const std::vector<uint8_t>& blob, const uint8_t** data, size_t* size, std::string* mime);
    const std::string& path() const { return path_; }
    size_t count() const { return res_.size(); }
private:
    std::string path_;
    std::map<uint64_t, std::vector<uint8_t>> res_;
};

std::string Utf16ToUtf8(const std::u16string& s);
std::u16string Utf8ToUtf16(const std::string& s);

} // namespace durendal
