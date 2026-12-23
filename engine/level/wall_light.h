#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"
#include "engine/level/level_mesh.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace odl::level {

// A light that the game paints once on the walls around it (`0044f560`), in level units.
struct WallLight {
    formats::Vec3 position;
    // A wall this far from the light takes nothing of it.
    float reach = 0;
    std::array<std::uint8_t, 3> colour{};

    bool operator==(const WallLight&) const = default;
};

// Raises the samples of the mesh's lightmap to what the light gives the walls of the level's
// first model, as docs/systems/level-drawing.md has it. Gives the number of samples raised.
std::size_t paint(LevelMesh& mesh, const formats::LevelBsp& bsp, const WallLight& light);

} // namespace odl::level
