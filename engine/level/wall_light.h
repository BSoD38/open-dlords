#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"
#include "engine/level/level_mesh.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace odl::level {

// A light that the game bakes once into the walls' lightmaps around it (`0044f560`), in level units.
struct WallLight {
    formats::Vec3 position;
    // The distance from the light at which a wall gets none of it.
    float range = 0;
    std::array<std::uint8_t, 3> colour{};

    bool operator==(const WallLight&) const = default;
};

// Raises the lightmap samples of the walls of the level's first model to what the light gives them, as
// docs/systems/level-drawing.md describes. Returns the number of samples raised.
std::size_t paint(LevelMesh& mesh, const formats::LevelBsp& bsp, const WallLight& light);

} // namespace odl::level
