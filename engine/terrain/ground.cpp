#include "engine/terrain/ground.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/mip_levels.h"
#include "engine/formats/rgb565.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace odl::terrain {

namespace {

using formats::FormatError;
using formats::Terrain;
using Quadtree = formats::TerrainQuadtree;

constexpr std::size_t tiles_per_block = Quadtree::tiles_per_side * Quadtree::tiles_per_side;
constexpr std::size_t cells_per_tile = 2;
// Cell offsets of the eight points on a tile's edge, starting at the corner of lowest x and z and
// going towards higher x first.
constexpr std::array<std::array<std::size_t, 2>, 8> tile_edge_points{
    {{0, 0}, {1, 0}, {2, 0}, {2, 1}, {2, 2}, {1, 2}, {0, 2}, {0, 1}}};

static_assert(GroundMesh::points_per_side * GroundMesh::points_per_side <= 0x10000);
static_assert(sizeof(GroundPoint) == 12);

constexpr float noise_strength = 0.140625F;
constexpr float noise_centre = 18.0F;
constexpr unsigned water_red = 108;
constexpr unsigned water_green = 162;
constexpr unsigned water_blue = 135;

} // namespace

std::array<std::uint8_t, 3> noise_at(const formats::IndexedImage& noise, std::size_t x, std::size_t z) {
    const std::size_t width = noise.width;
    const std::size_t height = noise.height;
    if (width == 0 || height == 0 || noise.indices.size() != width * height) {
        throw FormatError("terrain: a noise image without its pixels");
    }
    const std::size_t last_row_offset = (height - z % height + 1) * width - x % width;
    return {noise.indices[(z % height) * width + x % width], noise.indices[(x % height) * width + z % width],
            noise.indices[last_row_offset % noise.indices.size()]};
}

std::array<float, 3> colour_of(std::uint8_t shade, const std::array<std::uint8_t, 3>& noise) {
    const auto part = [shade](std::uint8_t number) {
        return std::clamp(static_cast<float>(shade) + static_cast<float>(number) * noise_strength - noise_centre,
                          0.0F, 255.0F);
    };
    return {part(noise[0]), part(noise[1]), part(noise[2])};
}

std::array<std::uint8_t, 3> water_colour(std::uint8_t shade) {
    const auto part = [shade](unsigned full) { return static_cast<std::uint8_t>(full * shade / 255); };
    return {part(water_red), part(water_green), part(water_blue)};
}

std::array<float, 2> tile_texture_coordinates(float across, float up, std::uint8_t turns, bool flipped, float inset) {
    float u = flipped ? 1.0F - across : across;
    float v = 1.0F - up;
    for (unsigned turn = 0; turn < (turns & 3U); ++turn) {
        const float before = u;
        u = flipped ? 1.0F - v : v;
        v = flipped ? before : 1.0F - before;
    }
    const float kept = 1.0F - 2.0F * inset;
    return {inset + u * kept, inset + v * kept};
}

std::vector<std::uint16_t> GroundMesh::indices() {
    std::vector<std::uint16_t> indices;
    indices.reserve(tiles_per_block * indices_per_tile);
    for (std::size_t tile_z = 0; tile_z < Quadtree::tiles_per_side; ++tile_z) {
        for (std::size_t tile_x = 0; tile_x < Quadtree::tiles_per_side; ++tile_x) {
            const auto round = [&](std::size_t point) {
                const auto& cells = tile_edge_points[point % tile_edge_points.size()];
                return static_cast<std::uint16_t>((tile_z * cells_per_tile + cells[1]) * points_per_side +
                                                  tile_x * cells_per_tile + cells[0]);
            };
            for (std::size_t point = 0; point < tile_edge_points.size(); ++point) {
                indices.push_back(static_cast<std::uint16_t>(centre_of(tile_x, tile_z)));
                indices.push_back(round(point + 1));
                indices.push_back(round(point));
            }
        }
    }
    return indices;
}

float height_at(const formats::TerrainGrid& grid, float x, float z) {
    const auto cell_of = [](float along) {
        constexpr float last_cell = static_cast<float>(formats::Terrain::cells_per_block - 1);
        return static_cast<std::size_t>(std::clamp(std::floor(along / formats::Terrain::cell_size), 0.0F, last_cell));
    };
    const std::size_t cell_x = cell_of(x);
    const std::size_t cell_z = cell_of(z);
    const float across = std::clamp(x / formats::Terrain::cell_size - static_cast<float>(cell_x), 0.0F, 1.0F);
    const float up = std::clamp(z / formats::Terrain::cell_size - static_cast<float>(cell_z), 0.0F, 1.0F);
    const float low = grid.at(cell_x, cell_z).height;
    const float along_x = grid.at(cell_x + 1, cell_z).height;
    const float along_z = grid.at(cell_x, cell_z + 1).height;
    const float high = grid.at(cell_x + 1, cell_z + 1).height;
    // The centre of a tile has odd coordinates, and each cell is split along the diagonal towards it.
    if (cell_x % 2 == cell_z % 2) {
        return across > up ? low + (along_x - low) * across + (high - along_x) * up
                           : low + (high - along_z) * across + (along_z - low) * up;
    }
    return across + up <= 1.0F ? low + (along_x - low) * across + (along_z - low) * up
                               : high + (along_z - high) * (1.0F - across) + (along_x - high) * (1.0F - up);
}

std::optional<float> water_height_at(const formats::TerrainGrid& grid, const formats::TerrainQuadtree& quadtree,
                                     float x, float z) {
    const auto place = [](float along) {
        constexpr float tiles = static_cast<float>(formats::TerrainQuadtree::tiles_per_side);
        constexpr float tile_size = static_cast<float>(cells_per_tile) * formats::Terrain::cell_size;
        const float at = std::clamp(along / tile_size, 0.0F, tiles);
        const float tile = std::min(std::floor(at), tiles - 1.0F);
        return std::pair(static_cast<std::size_t>(tile), at - tile);
    };
    const auto [tile_x, across] = place(x);
    const auto [tile_z, up] = place(z);
    if (!quadtree.tile(tile_x, tile_z).water) {
        return std::nullopt;
    }
    const auto corner = [&](std::size_t right, std::size_t far) {
        return grid.at((tile_x + right) * cells_per_tile, (tile_z + far) * cells_per_tile).water_height;
    };
    return std::lerp(std::lerp(corner(0, 0), corner(1, 0), across), std::lerp(corner(0, 1), corner(1, 1), across), up);
}

std::vector<std::uint16_t> GroundMesh::water_indices() {
    std::vector<std::uint16_t> indices;
    indices.reserve(tiles_per_block * indices_per_water_quad);
    for (std::size_t sheet = 0; sheet < tiles_per_block; ++sheet) {
        const std::size_t first = sheet * vertices_per_water_quad;
        for (const std::size_t corner : {0, 1, 2, 1, 2, 3}) {
            indices.push_back(static_cast<std::uint16_t>(first + corner));
        }
    }
    return indices;
}

std::vector<std::vector<std::uint16_t>> ground_mip_levels(std::span<const std::uint16_t> pixels) {
    std::uint32_t side = 0;
    while (std::size_t{side} * side < pixels.size()) {
        ++side;
    }
    if (side == 0 || std::size_t{side} * side != pixels.size()) {
        throw formats::FormatError("a ground texture that is not a square");
    }
    formats::Image base{side, side, false, {}};
    base.rgba.reserve(pixels.size() * 4);
    for (const auto pixel : pixels) {
        const auto rgb = formats::rgb565_to_rgb888(pixel);
        base.rgba.insert(base.rgba.end(), {std::byte{rgb[0]}, std::byte{rgb[1]}, std::byte{rgb[2]}, std::byte{255}});
    }
    const auto images = formats::mip_levels(base);
    std::vector<std::vector<std::uint16_t>> levels{{pixels.begin(), pixels.end()}};
    for (std::size_t level = 1; level < images.size(); ++level) {
        const auto& rgba = images[level].rgba;
        auto& smaller = levels.emplace_back();
        smaller.reserve(rgba.size() / 4);
        for (std::size_t at = 0; at + 3 < rgba.size(); at += 4) {
            smaller.push_back(formats::rgb888_to_rgb565(std::to_integer<std::uint8_t>(rgba[at]),
                                                        std::to_integer<std::uint8_t>(rgba[at + 1]),
                                                        std::to_integer<std::uint8_t>(rgba[at + 2])));
        }
    }
    return levels;
}

GroundMesh build_ground(const formats::TerrainGrid& grid, const formats::TerrainQuadtree& quadtree,
                        const formats::IndexedImage& noise) {
    if (grid.points.size() != Terrain::points_per_side * Terrain::points_per_side ||
        quadtree.tiles.size() != tiles_per_block) {
        throw FormatError("terrain: not the grid and the tiles of a block");
    }
    GroundMesh mesh;
    mesh.points.reserve(grid.points.size());
    for (std::size_t z = 0; z < Terrain::points_per_side; ++z) {
        for (std::size_t x = 0; x < Terrain::points_per_side; ++x) {
            const auto& at = grid.at(x, z);
            mesh.points.push_back({at.height, noise_at(noise, x, z), at.shade});
        }
    }
    const auto place = [](std::size_t x, std::size_t z, float height) {
        return formats::Vec3{static_cast<float>(x) * Terrain::cell_size, height,
                             static_cast<float>(z) * Terrain::cell_size};
    };
    for (std::size_t tile_z = 0; tile_z < Quadtree::tiles_per_side; ++tile_z) {
        for (std::size_t tile_x = 0; tile_x < Quadtree::tiles_per_side; ++tile_x) {
            const auto& tile = quadtree.tile(tile_x, tile_z);
            auto& centre = mesh.points[GroundMesh::centre_of(tile_x, tile_z)];
            centre.texture = tile.texture;
            centre.orientation = GroundPoint::orientation_of(tile.quarter_turns, tile.flipped);
            if (tile.road && tile.road->piece < Quadtree::road_pieces) {
                centre.road = tile.road->piece;
                const auto road_orientation = GroundPoint::orientation_of(tile.road->quarter_turns, tile.road->flipped);
                centre.orientation |= static_cast<std::uint8_t>(road_orientation << GroundPoint::road_shift);
                ++mesh.road_tiles;
            }
            if (!tile.water) {
                continue;
            }
            const std::size_t low_x = tile_x * cells_per_tile;
            const std::size_t low_z = tile_z * cells_per_tile;
            for (const auto& [x, z] : {std::pair{low_x, low_z + cells_per_tile},
                                       std::pair{low_x + cells_per_tile, low_z + cells_per_tile},
                                       std::pair{low_x, low_z}, std::pair{low_x + cells_per_tile, low_z}}) {
                const auto& at = grid.at(x, z);
                mesh.water.push_back({place(x, z, at.water_height), at.height, at.shade});
            }
        }
    }
    return mesh;
}

} // namespace odl::terrain
