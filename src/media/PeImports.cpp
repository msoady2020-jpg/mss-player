#include "mss/media/PeImports.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace mss::media {
namespace {

uint32_t read16(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 2 > data.size()) return 0;
    uint16_t value = 0;
    std::memcpy(&value, data.data() + offset, 2);
    return value;
}

uint32_t read32(const std::vector<uint8_t>& data, size_t offset) {
    if (offset + 4 > data.size()) return 0;
    uint32_t value = 0;
    std::memcpy(&value, data.data() + offset, 4);
    return value;
}

}  // namespace

std::vector<std::string> peImportNames(const std::string& path) {
    std::vector<std::string> names;
    std::ifstream in(path, std::ios::binary);
    if (!in) return names;
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.size() < 0x100) return names;

    const size_t peOffset = read32(data, 0x3C);
    if (peOffset + 24 > data.size() || read32(data, peOffset) != 0x00004550) return names;  // "PE\0\0"
    const size_t sections = read16(data, peOffset + 6);
    const size_t optionalSize = read16(data, peOffset + 20);
    const size_t optionalOffset = peOffset + 24;
    const size_t magic = read16(data, optionalOffset);
    size_t directoryOffset = 0;
    if (magic == 0x20B) {         // PE32+
        directoryOffset = optionalOffset + 112;
    } else if (magic == 0x10B) {  // PE32
        directoryOffset = optionalOffset + 96;
    } else {
        return names;
    }
    const uint32_t importRva = read32(data, directoryOffset + 8);  // data directory 1 = imports
    if (importRva == 0) return names;

    const size_t sectionTable = optionalOffset + optionalSize;
    auto rvaToOffset = [&](uint32_t rva, size_t& offset) {
        for (size_t i = 0; i < sections; ++i) {
            const size_t entry = sectionTable + i * 40;
            if (entry + 40 > data.size()) return false;
            const uint32_t virtualAddress = read32(data, entry + 12);
            const uint32_t rawSize = read32(data, entry + 16);
            const uint32_t rawPointer = read32(data, entry + 20);
            if (rva >= virtualAddress && rva < virtualAddress + (rawSize == 0 ? 1 : rawSize)) {
                offset = static_cast<size_t>(rawPointer) + (rva - virtualAddress);
                return offset < data.size();
            }
        }
        return false;
    };

    size_t descriptor = 0;
    if (!rvaToOffset(importRva, descriptor)) return names;
    for (size_t index = 0; index < 512; ++index, descriptor += 20) {
        if (descriptor + 20 > data.size()) break;
        const uint32_t nameRva = read32(data, descriptor + 12);
        if (nameRva == 0) break;
        size_t nameOffset = 0;
        if (!rvaToOffset(nameRva, nameOffset)) continue;
        std::string name;
        while (nameOffset < data.size() && data[nameOffset] != 0 && name.size() < 128) {
            name.push_back(static_cast<char>(data[nameOffset++]));
        }
        if (!name.empty()) names.push_back(name);
    }
    return names;
}

}  // namespace mss::media
