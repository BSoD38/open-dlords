#pragma once

#include "engine/formats/byte_reader.h"
#include "engine/formats/vec3.h"

#include <bit>
#include <cstdint>
#include <cstring>
#include <vector>

namespace odl::formats {

inline Vec3 read_vec3(ByteReader& reader) {
    Vec3 value;
    value.x = reader.read<float>();
    value.y = reader.read<float>();
    value.z = reader.read<float>();
    return value;
}

inline std::vector<std::uint16_t> read_u16_array(ByteReader& reader, std::size_t count) {
    if (count > reader.remaining() / 2) {
        throw FormatError("range outside data");
    }
    const auto bytes = reader.read_bytes(count * 2);
    std::vector<std::uint16_t> values(count);
    if constexpr (std::endian::native == std::endian::little) {
        if (count != 0) {
            std::memcpy(values.data(), bytes.data(), bytes.size());
        }
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            values[i] = static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[i * 2]) |
                                                   (std::to_integer<unsigned>(bytes[i * 2 + 1]) << 8));
        }
    }
    return values;
}

} // namespace odl::formats
