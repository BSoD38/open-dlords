#include "engine/formats/text_pak.h"

#include "engine/formats/byte_reader.h"

namespace odl::formats {

TextPak TextPak::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    const auto count = reader.read<std::uint32_t>();
    if (count > reader.remaining() / 12) {
        throw FormatError("text pak: entry count exceeds file size");
    }

    TextPak pak;
    pak.entries.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto id = reader.read<std::uint32_t>();
        const auto offset = reader.read<std::uint32_t>();
        const auto size = reader.read<std::uint32_t>();
        pak.entries.push_back({id, c_string(reader.slice(offset, size))});
    }
    return pak;
}

} // namespace odl::formats
