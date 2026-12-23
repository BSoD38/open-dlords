#pragma once

#include "odl/formats/level_bsp.h"
#include "odl/formats/level_textures.h"
#include "odl/formats/picture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::level {

// Texture flags of a face that the game hands to its water and does not draw as a wall.
constexpr std::uint32_t liquid_flags = 0x8000 | 0x2000;
// Texture flag: the longer the texture's axes, the larger the texture is laid, not the smaller.
constexpr std::uint32_t stretched_flag = 0x20000;

// Where a point of a face falls in the face's texture, counted in sides of the texture.
std::array<float, 2> texture_coordinates(const formats::LevelBsp::TextureInfo& info, formats::Vec3 point,
                                         std::uint32_t texture_size);

struct Vertex {
    formats::Vec3 position; // in level units
    std::array<float, 2> texture_coordinates{};

    bool operator==(const Vertex&) const = default;
};

// The triangles of one model of the level that have the same texture.
struct Batch {
    std::uint32_t model = 0;
    std::uint32_t texture = 0;
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;

    bool operator==(const Batch&) const = default;
};

// The faces of a level that the game draws as walls, each cut into a fan of triangles. In the
// game's left-handed world a triangle turns clockwise seen from the side its face looks to, which
// is the other way round from the corners of the face in the file. Doors stand as the file has
// them.
struct LevelMesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches; // by model, then by texture
    std::size_t drawn_faces = 0;
    std::size_t liquid_faces = 0;
    std::size_t faces_without_texture = 0;

    // `texture_sizes[i]` is the side of texture i of the level's .twd. Throws a FormatError when
    // a face names something the level or its textures do not have.
    static LevelMesh build(const formats::LevelBsp& bsp, std::span<const std::uint32_t> texture_sizes);
};

// A texture's levels of detail, largest first.
std::vector<formats::Picture> pictures(const formats::LevelTextures::Texture& texture);

} // namespace odl::level
