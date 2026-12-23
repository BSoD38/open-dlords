#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/picture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::level {

// Texture flags of a face that the game hands to its water and does not draw as a wall.
constexpr std::uint32_t liquid_flags = 0x8000 | 0x2000;
// The one of them that makes water of a face, when the face looks the way its plane does. The
// water is seen from both sides, and the face that looks the other way is not drawn.
constexpr std::uint32_t water_flag = 0x8000;
// The game's wave picture covers this many level units each way, and goes on without end.
constexpr float wave_picture_span = 1024.0F;
// Texture flag: the longer the texture's axes, the larger the texture is laid, not the smaller.
constexpr std::uint32_t stretched_flag = 0x20000;

// The game draws a face only with a lightmap of at most this many samples each way.
constexpr std::int32_t largest_lightmap_side = 16;
// The level compiler took sample k of a lightmap 0.25 steps past place k of its grid, and the
// game draws it 0.5 steps past. Added to a lightmap coordinate, this puts the samples where they
// were taken.
constexpr float lightmap_correction = 0.25F;

// Where a point of a face falls in the face's texture, counted in sides of the texture.
std::array<float, 2> texture_coordinates(const formats::LevelBsp::TextureInfo& info, formats::Vec3 point,
                                         std::uint32_t texture_size);

// A lightmap sample as the game has it once a level is loaded.
std::uint16_t brightened(std::uint16_t sample);

struct Vertex {
    formats::Vec3 position; // in level units
    // Of water: where the corner falls in the wave picture of a level that stands at the world's
    // origin, by its x and z.
    std::array<float, 2> texture_coordinates{};
    // In texels of the mesh's lightmap, as the game lays a face's samples on it: place k of the
    // face's grid on the edge between samples k - 1 and k.
    std::array<float, 2> lightmap_coordinates{};
    // Of the face's plane, and the axes (0 = x, 1 = y, 2 = z) that the face's lightmap runs
    // along: what a moving light on the face goes by.
    formats::Vec3 normal{};
    std::array<std::uint16_t, 2> lightmap_axes{};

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

// Where the samples of a face lie in the mesh's lightmap.
struct LightmapPatch {
    std::uint32_t face = 0;
    // Of the face's first sample, in texels.
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    // In samples.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // Where the first sample lies on the face's lightmap axes, in level units.
    std::int32_t s_min = 0;
    std::int32_t t_min = 0;

    bool operator==(const LightmapPatch&) const = default;
};

// The faces of a level that the game draws as walls and as water, each cut into a fan of
// triangles. In the game's left-handed world a triangle turns clockwise seen from the side its
// face looks to, which is the other way round from the corners of the face in the file. Doors
// stand as the file has them.
struct LevelMesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches; // of the walls: by model, then by texture
    // The water of every model, after the walls. The game leaves a door's water where the file
    // has it. The light of a corner is the light at the height of its face's highest corner.
    std::uint32_t first_water_index = 0;
    std::uint32_t water_index_count = 0;
    // The samples of every face drawn, side by side and brightened. A face without samples has
    // its coordinates in the middle of a white patch.
    formats::Picture lightmap;
    // Of the faces drawn that have samples, in the order of the faces.
    std::vector<LightmapPatch> patches;
    std::size_t drawn_faces = 0; // walls
    std::size_t water_faces = 0;
    // Faces with a liquid flag, those drawn as water among them.
    std::size_t liquid_faces = 0;
    std::size_t faces_without_texture = 0;
    std::size_t faces_with_too_large_a_lightmap = 0;

    // `texture_sizes[i]` is the side of texture i of the level's .twd. Without `lightmaps` no
    // face has samples. Throws a FormatError when a face names something the level, its textures
    // or its lightmaps do not have.
    static LevelMesh build(const formats::LevelBsp& bsp, std::span<const std::uint32_t> texture_sizes,
                           const formats::LevelLightmaps* lightmaps = nullptr);
};

// A texture's levels of detail, largest first.
std::vector<formats::Picture> pictures(const formats::LevelTextures::Texture& texture);

} // namespace odl::level
