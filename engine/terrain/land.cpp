#include "engine/terrain/land.h"

#include "engine/simulation/walking.h"
#include "engine/terrain/ground.h"

#include <algorithm>
#include <exception>

namespace odl::terrain {

using formats::Terrain;

namespace {

constexpr double block_size = Terrain::block_size;
constexpr double overworld_size = block_size * Terrain::blocks_per_side;

double within(double place) { return std::clamp(place, 0.0, overworld_size - 1.0); }

struct PlaceInBlock {
    std::uint32_t block = 0;
    // Relative to the block's corner of lowest x and z.
    float x = 0;
    float z = 0;
};

PlaceInBlock place_in_block(double x, double z) {
    const auto block = Land::block_at(x, z);
    const double corner_x = static_cast<double>(block % Terrain::blocks_per_side) * block_size;
    const double corner_z = static_cast<double>(block / Terrain::blocks_per_side) * block_size;
    return {block, static_cast<float>(within(x) - corner_x), static_cast<float>(within(z) - corner_z)};
}

} // namespace

std::uint32_t Land::block_at(double x, double z) {
    const auto along = [](double place) { return static_cast<std::uint32_t>(within(place) / block_size); };
    return along(z) * std::uint32_t{Terrain::blocks_per_side} + along(x);
}

const Land::Block& Land::block(std::size_t number) const {
    auto& loaded = blocks_[number];
    std::call_once(loaded.read, [&] {
        try {
            loaded.block = read_(number);
        } catch (const std::exception&) {
            loaded.block.grid.points.assign(Terrain::points_per_side * Terrain::points_per_side, {});
            loaded.block.quadtree.tiles.assign(
                formats::TerrainQuadtree::tiles_per_side * formats::TerrainQuadtree::tiles_per_side, {});
        }
    });
    return loaded.block;
}

double Land::height_at(double x, double z) const {
    const auto place = place_in_block(x, z);
    return terrain::height_at(block(place.block).grid, place.x, place.z);
}

bool Land::under_water(const formats::Vec3& feet) const {
    const auto place = place_in_block(feet.x, feet.z);
    const auto& [grid, quadtree] = block(place.block);
    const auto surface = water_height_at(grid, quadtree, place.x, place.z);
    return surface && feet.y < *surface;
}

std::optional<std::uint8_t> Land::shade_at(std::int32_t x, std::int32_t z) const {
    constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
    constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);
    if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
        return std::nullopt;
    }
    return block(static_cast<std::size_t>((z / cells) * side + x / cells))
        .grid.at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells))
        .shade;
}

float Land::floor_under(const formats::Vec3& feet, const simulation::Obstacles& obstacles) const {
    const auto ground = static_cast<float>(height_at(feet.x, feet.z));
    const bool on_a_prop =
        feet.y - ground > simulation::Walk::highest_step && !obstacles.has_props(block_at(feet.x, feet.z));
    return on_a_prop ? feet.y : ground;
}

} // namespace odl::terrain
