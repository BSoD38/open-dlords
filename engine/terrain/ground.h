#pragma once

#include "engine/formats/picture.h"
#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::terrain {

// The numbers that the game's noise picture, `terrmap/RGBBUMPMAP.BMP`, adds to the red, green and
// blue of the grid point at cell (x, z) of a block (1.5C `00536760`). The game counts the cells
// from the corner of the blocks it holds, which comes to the same for a picture whose sides
// divide a block's. It reads the blue of one row in a picture's height from past the picture's
// end; here the picture goes round to its start.
std::array<std::uint8_t, 3> noise_at(const formats::IndexedPicture& noise, std::size_t x, std::size_t z);

// A point's own colour, red, green and blue of 255: its shade with the noise laid over it.
std::array<float, 3> colour_of(std::uint8_t shade, const std::array<std::uint8_t, 3>& noise);

// The colour of the water over a point of that shade, before the daylight (1.5C `0051b6a0`).
std::array<std::uint8_t, 3> water_colour(std::uint8_t shade);

// Where a place in a tile falls in a picture laid on the tile with that many quarter turns,
// mirrored or not (1.5C `00410c20`). `across` and `up` run from 0 to 1 along x and z from the
// tile's corner of lowest x and z, and v counts from the picture's top. The picture is cut
// `inset` short of each of its edges.
std::array<float, 2> laid_on_tile(float across, float up, std::uint8_t turns, bool flipped, float inset);

// A point of a block's grid. The point in the middle of a tile also says what covers the tile:
// every triangle of a tile is drawn with what its middle says.
struct GroundPoint {
    static constexpr std::uint8_t no_road = 0xFF;
    static constexpr std::uint8_t mirrored = 4;
    static constexpr unsigned road_shift = 3;

    // Quarter turns in the two low bits, and `mirrored`.
    static constexpr std::uint8_t laying_of(std::uint8_t turns, bool flipped) {
        return static_cast<std::uint8_t>((turns & 3U) | (flipped ? mirrored : 0U));
    }

    float height = 0;
    std::array<std::uint8_t, 3> noise{};
    std::uint8_t shade = 0;
    std::uint16_t texture = 0;   // a number of TERRDATA.TEX
    std::uint8_t road = no_road; // a frame of roadway/roadway.al8
    // How the texture lies, and `road_shift` bits up how the road does.
    std::uint8_t laying = 0;

    bool operator==(const GroundPoint&) const = default;
};

struct WaterVertex {
    formats::Vec3 position;
    // Before the daylight.
    std::array<std::uint8_t, 3> colour{};
    std::uint8_t unused = 0;

    bool operator==(const WaterVertex&) const = default;
};

// The height of the ground at a place of a block, `x` and `z` world units from the block's corner
// of lowest x and z: on the triangle of a tile's fan that lies under the place (1.5C `00533c80`).
// A place outside the block is taken to its nearest edge.
float height_at(const formats::TerrainGrid& grid, float x, float z);

// A ground texture at each level of detail: the file's own, then each half as wide as the one
// before it and a mean of it, down to one pixel. All are RGB565 by rows from the top. Throws a
// FormatError for pixels that are not those of a square.
std::vector<std::vector<std::uint16_t>> texture_levels(std::span<const std::uint16_t> pixels);

// One block of the overworld at its finest: the points of its grid, which its tiles share.
struct GroundMesh {
    static constexpr std::size_t points_per_side = formats::Terrain::points_per_side;
    static constexpr std::size_t indices_per_tile = 24;
    static constexpr std::size_t vertices_per_sheet = 4;
    static constexpr std::size_t indices_per_sheet = 6;

    // The number of the point in the middle of a tile.
    static constexpr std::size_t middle_of(std::size_t tile_x, std::size_t tile_z) {
        return (tile_z * 2 + 1) * points_per_side + tile_x * 2 + 1;
    }

    // By rows along x, `points_per_side` to a row; a point's place is in its number.
    std::vector<GroundPoint> points;
    // Four for each tile with water, tile after tile: the corners at higher z before those at
    // lower z, each time the one at lower x first.
    std::vector<WaterVertex> water;
    std::size_t road_tiles = 0;

    const GroundPoint& tile(std::size_t x, std::size_t z) const { return points[middle_of(x, z)]; }

    // Every block has the same triangles, of the numbers of its points. A tile is a fan of
    // eight about its middle, each clockwise when seen from above: the triangles the game
    // draws, so that the colours of the points spread between them as the game's do. Each
    // names the tile's middle first.
    static std::vector<std::uint16_t> indices();
    // A sheet of water is two triangles that meet between its corners of lowest and of highest
    // x and z. These are the triangles of as many sheets as a block has tiles.
    static std::vector<std::uint16_t> water_indices();
};

// Throws a FormatError for a grid or a quadtree that is not a block's, or a noise picture
// without pixels.
GroundMesh build_ground(const formats::TerrainGrid& grid, const formats::TerrainQuadtree& quadtree,
                        const formats::IndexedPicture& noise);

} // namespace odl::terrain
