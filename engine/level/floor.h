#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"

#include <cstddef>
#include <optional>
#include <span>

namespace odl::level {

// How far in front of a hit plane a moving object stops, in level units.
inline constexpr float plane_rest_distance = 1.0F / 32.0F;

// The result of sweeping the collision hull of a person-sized object along a straight line.
struct Sweep {
    formats::Vec3 end;
    // The fraction of the line that is covered.
    float share = 1.0F;
    // The normal of the plane that stops the sweep, facing the start side. Empty when the sweep reaches the end.
    std::optional<formats::Vec3> normal;
};
// In level units. A model that the sweep starts inside does not stop it.
Sweep sweep(const formats::LevelBsp& bsp, const formats::Vec3& from, const formats::Vec3& to,
            std::span<const ModelPlacement> placements = {});

// Whether a straight line passes through the solid of one level model, in that hull, with the model at `placement`.
// In level units.
bool passes_through(const formats::LevelBsp& bsp, std::size_t model, const ModelPlacement& placement,
                    const formats::Vec3& from, const formats::Vec3& to);

// The nearest position outside the solid of that hull, in level units: see `resting_position`.
std::optional<formats::Vec3> nearest_free_position(const formats::LevelBsp& bsp, const formats::Vec3& position,
                                                   std::span<const ModelPlacement> placements = {});

// The position at which an object that the game sets down at `position` comes to rest, in level
// units (1.5C `00416170`), in the collision hull of an object as wide as a person, with every
// model of the level where the file has it, or else where `placements` has it. An object stored
// in the hull's solid is first moved out of it, by a tenth of a unit along +x, -x, +z, -z, up or
// down, whichever is open first, then by twice as much and so on. It is lifted by 48 units, or as
// far as the ceiling lets it, and falls from there. Nothing for an object that has no way out of
// the solid, or nothing under it.
std::optional<formats::Vec3> resting_position(const formats::LevelBsp& bsp, const formats::Vec3& position,
                                              std::span<const ModelPlacement> placements = {});

// Whether a point, in level units, is in open space, which the game requires before it puts a prop down (1.5C
// `004173f0`). Only that hull of the level's first model, which does not move, is tested. A point on a plane counts
// as behind it.
bool in_open_space(const formats::LevelBsp& bsp, const formats::Vec3& point);

} // namespace odl::level
