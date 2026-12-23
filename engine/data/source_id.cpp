#include "engine/data/source_id.h"

namespace odl::data {

SourceId SourceId::of(std::span<const std::byte> file) {
    // FNV-1a, 64 bits.
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (const auto byte : file) {
        hash = (hash ^ static_cast<std::uint8_t>(byte)) * 0x100000001B3ULL;
    }
    return {file.size(), hash};
}

} // namespace odl::data
