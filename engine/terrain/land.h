#pragma once

#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"
#include "engine/simulation/obstacles.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <utility>

namespace odl::terrain {

// The ground and the water of the whole overworld, in world units. A block is read when something
// on it is first asked for: 77 MB once all were. Any thread may ask, as creatures look for ways on
// threads of their own.
class Land {
public:
    struct Block {
        formats::TerrainGrid grid;
        formats::TerrainQuadtree quadtree;
    };
    // May throw: such a block is flat, at a height of 0 and without water.
    using ReadBlock = std::function<Block(std::size_t number)>;

    explicit Land(ReadBlock read) : read_(std::move(read)) {}

    // Of a place outside the overworld, the nearest.
    static std::uint32_t block_at(double x, double z);
    double height_at(double x, double z) const;
    bool under_water(const formats::Vec3& feet) const;
    // As `ShadeAt` has it.
    std::optional<std::uint8_t> shade_at(std::int32_t x, std::int32_t z) const;
    // The ground for a creature that steps to `feet`. Where the props of a block are not among the
    // obstacles, one that is over the ground is on one of them, and stays as high.
    float floor_under(const formats::Vec3& feet, const simulation::Obstacles& obstacles) const;

private:
    struct Loaded {
        std::once_flag read;
        Block block;
    };

    const Block& block(std::size_t number) const;

    ReadBlock read_;
    mutable std::array<Loaded, formats::Terrain::block_count> blocks_;
};

} // namespace odl::terrain
