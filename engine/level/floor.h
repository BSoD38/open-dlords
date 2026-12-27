#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"

#include <optional>
#include <span>

namespace odl::level {

// In level units: how far short of the plane it hits a moving object comes to rest.
inline constexpr float rest_before_a_plane = 1.0F / 32.0F;

// The position at which an object that the game sets down at `position` comes to rest, in level
// units (1.5C `00416170`), in the collision hull of an object as wide as a person, with every
// model of the level where the file has it, or else where `placements` has it. An object stored
// in the hull's solid is first moved out of it, by a tenth of a unit along +x, -x, +z, -z, up or
// down, whichever is open first, then by twice as much and so on. It is lifted by 48 units, or as
// far as the ceiling lets it, and falls from there. Nothing for an object that has no way out of
// the solid, or nothing under it.
std::optional<formats::Vec3> resting_position(const formats::LevelBsp& bsp, const formats::Vec3& position,
                                              std::span<const ModelPlacement> placements = {});

// Whether a point, in level units, is in the open space that the game looks for before it sets
// a prop down (1.5C `004173f0`): in that hull of the level's first model alone, the one that
// does not move. A point on a plane counts as behind it.
bool in_open_space(const formats::LevelBsp& bsp, const formats::Vec3& point);

} // namespace odl::level
