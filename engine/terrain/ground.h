#pragma once

#include "engine/formats/image.h"
#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace odl::terrain {

// The values that the game's noise image, `terrmap/RGBBUMPMAP.BMP`, adds to the red, green and
// blue of the grid point at cell (x, z) of a block (1.5C `00536760`). The game counts the cells
// from the corner of the blocks it holds, which comes to the same for an image whose dimensions
// divide a block's. It reads the blue of one row in an image's height from past the image's
// end; here the image wraps to its start.
std::array<std::uint8_t, 3> noise_at(const formats::IndexedImage& noise, std::size_t x, std::size_t z);

// A point's own colour, red, green and blue out of 255: its shade offset by the noise.
std::array<float, 3> colour_of(std::uint8_t shade, const std::array<std::uint8_t, 3>& noise);

// The colour of the water over a point of that shade, before the daylight (1.5C `0051b6a0`).
std::array<std::uint8_t, 3> water_colour(std::uint8_t shade);

// The texture coordinates of a point of a tile whose texture is rotated by that many 90-degree
// steps, mirrored or not (1.5C `00410c20`). `across` and `up` run from 0 to 1 along x and z from
// the tile's corner of lowest x and z, and v counts from the texture's top. The coordinates stay
// `inset` short of each of the texture's edges.
std::array<float, 2> tile_texture_coordinates(float across, float up, std::uint8_t turns, bool flipped, float inset);

// A point of a block's grid. The point at the centre of a tile also says what covers the tile:
// every triangle of a tile is drawn with what its centre says.
struct GroundPoint {
    static constexpr std::uint8_t no_road = 0xFF;
    static constexpr std::uint8_t mirrored = 4;
    static constexpr unsigned road_shift = 3;

    // 90-degree rotations in the two low bits, and `mirrored`.
    static constexpr std::uint8_t orientation_of(std::uint8_t turns, bool flipped) {
        return static_cast<std::uint8_t>((turns & 3U) | (flipped ? mirrored : 0U));
    }

    float height = 0;
    std::array<std::uint8_t, 3> noise{};
    std::uint8_t shade = 0;
    std::uint16_t texture = 0;   // a number of TERRDATA.TEX
    std::uint8_t road = no_road; // a frame of roadway/roadway.al8
    // The texture's orientation, and `road_shift` bits up the road's.
    std::uint8_t orientation = 0;

    bool operator==(const GroundPoint&) const = default;
};

struct WaterVertex {
    formats::Vec3 position;
    // The height and the shade of the ground's point under it: `water_colour` of the shade is
    // its colour before the daylight.
    float ground = 0;
    std::uint8_t shade = 0;

    bool operator==(const WaterVertex&) const = default;
};

// The height of the ground at a point of a block, `x` and `z` world units from the block's corner
// of lowest x and z: on the triangle of a tile's fan that lies under the point (1.5C `00533c80`).
// A point outside the block is clamped to its nearest edge.
float height_at(const formats::TerrainGrid& grid, float x, float z);
// Likewise that of the water's surface, over a tile that has water.
std::optional<float> water_height_at(const formats::TerrainGrid& grid, const formats::TerrainQuadtree& quadtree,
                                     float x, float z);

// The mip levels of a ground texture: the file's own, then each half the size of the one before
// it and averaged from it, down to one pixel. All are RGB565, top row first. Throws a
// FormatError for pixels that are not those of a square.
std::vector<std::vector<std::uint16_t>> ground_mip_levels(std::span<const std::uint16_t> pixels);

// One block of the overworld at its finest level of detail: the points of its grid, which its tiles share.
struct GroundMesh {
    static constexpr std::size_t points_per_side = formats::Terrain::points_per_side;
    static constexpr std::size_t indices_per_tile = 24;
    static constexpr std::size_t vertices_per_water_quad = 4;
    static constexpr std::size_t indices_per_water_quad = 6;

    // The index of the point at the centre of a tile.
    static constexpr std::size_t centre_of(std::size_t tile_x, std::size_t tile_z) {
        return (tile_z * 2 + 1) * points_per_side + tile_x * 2 + 1;
    }

    // Row-major along x, `points_per_side` to a row; a point's position follows from its index.
    std::vector<GroundPoint> points;
    // Four for each tile with water, tile after tile: the corners at higher z before those at
    // lower z, each time the one at lower x first.
    std::vector<WaterVertex> water;
    std::size_t road_tiles = 0;

    const GroundPoint& tile(std::size_t x, std::size_t z) const { return points[centre_of(x, z)]; }

    // Every block has the same index buffer over its points. A tile is a fan of eight triangles
    // about its centre, each wound clockwise when seen from above: the triangles the game draws,
    // so that the vertex colours interpolate across them as the game's do. Each has the tile's
    // centre as its first vertex.
    static std::vector<std::uint16_t> indices();
    // A water quad is two triangles that share the diagonal between its corners of lowest and of
    // highest x and z. These are the indices of as many quads as a block has tiles.
    static std::vector<std::uint16_t> water_indices();
};

// Throws a FormatError for a grid or a quadtree that is not a block's, or a noise image
// without pixels.
GroundMesh build_ground(const formats::TerrainGrid& grid, const formats::TerrainQuadtree& quadtree,
                        const formats::IndexedImage& noise);

} // namespace odl::terrain
