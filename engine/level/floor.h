#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"

#include <optional>

namespace odl::level {

// In level units: how far before the plane it meets a thing that moves comes to rest.
inline constexpr float rest_before_a_plane = 1.0F / 32.0F;

// Where a thing that the game sets down at `place` comes to rest, in level units (1.5C
// `00416170`), in the hull that a thing as wide as a person moves in, with every model of the
// level where the file has it. A thing stored in the hull's solid is first moved out of it, by a
// tenth of a unit along x, back along x, along z, back along z, up or down, whichever is open
// first, then by twice as much and so on. It is lifted by 48 units, or as far as the ceiling lets
// it, and falls from there. Nothing for a thing that has no way out of the solid, or nothing
// under it.
std::optional<formats::Vec3> resting_place(const formats::LevelBsp& bsp, const formats::Vec3& place);

} // namespace odl::level
