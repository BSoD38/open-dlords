#include "engine/formats/level_textures.h"

#include "engine/formats/level_reading.h"

#include <algorithm>

namespace odl::formats {

namespace {

constexpr std::int32_t mip_chain_marker = -666;
constexpr std::size_t mip_chain_levels = 4;
constexpr std::size_t name_size = 80;
constexpr std::size_t texture_header_size = name_size + 8;

} // namespace

LevelTextures LevelTextures::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    auto count = reader.read<std::uint32_t>();
    std::size_t mip_levels = 1;
    if (static_cast<std::int32_t>(count) == mip_chain_marker) {
        mip_levels = mip_chain_levels;
        count = reader.read<std::uint32_t>();
    }
    if (count > reader.remaining() / texture_header_size) {
        throw FormatError("level textures: texture count exceeds file size");
    }

    LevelTextures result;
    result.textures.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        // The name is a file name whose dot was overwritten with a NUL.
        const auto name = reader.read_bytes(name_size);
        Texture texture;
        texture.name = c_string(name);
        texture.extension = c_string(name.subspan(std::min(texture.name.size() + 1, name_size)));
        texture.size = reader.read<std::uint32_t>();
        const auto height = reader.read<std::uint32_t>();
        if (texture.size != height || (texture.size != 512 && texture.size != 256 && texture.size != 128)) {
            throw FormatError("level textures: unsupported texture size");
        }
        for (std::size_t level = 0; level < mip_levels; ++level) {
            const std::size_t side = texture.size >> level;
            texture.mips.push_back(read_u16_array(reader, side * side));
        }
        result.textures.push_back(std::move(texture));
    }
    if (!reader.at_end()) {
        throw FormatError("level textures: data after the last texture");
    }
    return result;
}

} // namespace odl::formats
