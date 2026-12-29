#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/image.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::level {

// Texture flags of the faces that the game passes to its water renderer and does not draw as walls.
constexpr std::uint32_t liquid_flags = 0x8000 | 0x2000;
// The flag among these that makes a face water, if the face's normal is its plane's normal. Water is double-sided, so
// the face with the opposite normal is skipped.
constexpr std::uint32_t water_flag = 0x8000;
// The game's wave bump map covers this many level units in each direction, and wraps.
constexpr float wave_texture_span = 1024.0F;
// Texture flag: longer texture axes scale the texture up, not down.
constexpr std::uint32_t stretched_flag = 0x20000;

// The game draws a face only with a lightmap of at most this many samples in each dimension.
constexpr std::int32_t max_lightmap_size = 16;
// The level compiler took sample k of a lightmap 0.25 steps past grid point k, and the game
// draws it 0.5 steps past. Added to a lightmap coordinate, this puts the samples where they
// were taken.
constexpr float lightmap_correction = 0.25F;

// The texture coordinates (UV) of a point of a face, normalised by the texture's size.
std::array<float, 2> texture_coordinates(const formats::LevelBsp::TextureInfo& info, formats::Vec3 point,
                                         std::uint32_t texture_size);

// A lightmap sample as the game stores it once a level is loaded.
std::uint16_t brightened(std::uint16_t sample);

struct Vertex {
    formats::Vec3 position; // in level units
    // Water only: the vertex's UV in the wave bump map, from its x and z, as for a level placed at the world origin.
    std::array<float, 2> texture_coordinates{};
    // In texels of the mesh's lightmap, as the game maps a face's samples: grid point k of the
    // face lies on the edge between samples k - 1 and k.
    std::array<float, 2> lightmap_coordinates{};
    // The normal of the face's plane, and the axes (0 = x, 1 = y, 2 = z) that the face's lightmap runs along. A
    // moving light needs both to light the face.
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

// The rectangle of a face's samples in the mesh's lightmap atlas.
struct LightmapPatch {
    std::uint32_t face = 0;
    // The position of the face's first sample, in texels.
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    // In samples.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // The position of the first sample along the face's lightmap axes, in level units.
    std::int32_t s_min = 0;
    std::int32_t t_min = 0;

    bool operator==(const LightmapPatch&) const = default;
};

// The faces of a level that the game draws as walls and as water, each triangulated as a fan.
// In the game's left-handed world space a front-facing triangle winds clockwise, the reverse of
// the face's vertex order in the file. Doors are untransformed, as the file has them.
struct LevelMesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches; // of the walls: sorted by model, then by texture
    // The water of all models, after the walls. The game leaves a door's water where the file has it. A water vertex
    // samples the lightmap at the height of the highest vertex of its face.
    std::uint32_t first_water_index = 0;
    std::uint32_t water_index_count = 0;
    // The lightmap atlas: the samples of every drawn face, brightened and packed side by side. The lightmap
    // coordinates of a face without samples point to the centre of a white patch.
    formats::Image lightmap;
    // One for each drawn face that has samples, sorted by face.
    std::vector<LightmapPatch> patches;
    std::size_t drawn_faces = 0; // walls
    std::size_t water_faces = 0;
    // Faces with a liquid flag, including those drawn as water.
    std::size_t liquid_faces = 0;
    std::size_t faces_without_texture = 0;
    std::size_t faces_with_too_large_a_lightmap = 0;

    // `texture_sizes[i]` is the width and height of texture i of the level's .twd. Without
    // `lightmaps` no face has samples. Throws a FormatError when a face references something the
    // level, its textures or its lightmaps do not have.
    static LevelMesh build(const formats::LevelBsp& bsp, std::span<const std::uint32_t> texture_sizes,
                           const formats::LevelLightmaps* lightmaps = nullptr);
};

// A texture's mip levels, largest first.
std::vector<formats::Image> images(const formats::LevelTextures::Texture& texture);

} // namespace odl::level
