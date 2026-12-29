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

// The ground and water of the whole overworld, in world units. A block is read the first time
// something on it is requested; all blocks together take 77 MB. Safe to call from any thread, as
// creatures run pathfinding on threads of their own.
class Land {
public:
    struct Block {
        formats::TerrainGrid grid;
        formats::TerrainQuadtree quadtree;
    };
    // May throw: the block is then flat, at a height of 0 and without water.
    using ReadBlock = std::function<Block(std::size_t number)>;

    explicit Land(ReadBlock read) : read_(std::move(read)) {}

    // The block at a position. For a position outside the overworld, the nearest block.
    static std::uint32_t block_at(double x, double z);
    double height_at(double x, double z) const;
    bool under_water(const formats::Vec3& feet) const;
    // Same contract as `ShadeAt`.
    std::optional<std::uint8_t> shade_at(std::int32_t x, std::int32_t z) const;
    // The floor height for a creature that steps to `feet`. In a block whose props are not among
    // the obstacles, a creature more than one step above the ground is taken to stand on a prop and
    // keeps its height.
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
