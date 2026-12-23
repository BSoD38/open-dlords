#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// .twd: the wall textures of one level, in the order the .bsp numbers them.
struct LevelTextures {
    struct Texture {
        std::string name; // source bitmap without its extension, folders included
        std::string extension;
        std::uint32_t size = 0; // width and height
        std::vector<std::vector<std::uint16_t>> mips; // RGB565 rows, largest level first
    };

    std::vector<Texture> textures;

    static LevelTextures parse(std::span<const std::byte> data);
};

} // namespace odl::formats
