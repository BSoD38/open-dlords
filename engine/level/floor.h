#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"

#include <cstddef>
#include <optional>
#include <span>

namespace odl::level {

// In level units: how far short of the plane it hits a moving object comes to rest.
inline constexpr float rest_before_a_plane = 1.0F / 32.0F;

// How far something in the collision hull of an object as wide as a person gets on a straight way.
struct Sweep {
    formats::Vec3 end;
    // What part of the way that is.
    float share = 1.0F;
    // Of the plane that stops it, towards where it comes from. Nothing when it gets all the way.
    std::optional<formats::Vec3> normal;
};
// In level units. A model that it starts in does not stop it.
Sweep sweep(const formats::LevelBsp& bsp, const formats::Vec3& from, const formats::Vec3& to,
            std::span<const ModelPlacement> placements = {});

// Whether a straight way passes through the solid of one model of a level, in that hull, where
// `placement` has the model. In level units.
bool passes_through(const formats::LevelBsp& bsp, std::size_t model, const ModelPlacement& placement,
                    const formats::Vec3& from, const formats::Vec3& to);

// The nearest place out of the solid of that hull, in level units: see `resting_position`.
std::optional<formats::Vec3> out_of_the_solid(const formats::LevelBsp& bsp, const formats::Vec3& position,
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

// Whether a point, in level units, is in the open space that the game looks for before it sets
// a prop down (1.5C `004173f0`): in that hull of the level's first model alone, the one that
// does not move. A point on a plane counts as behind it.
bool in_open_space(const formats::LevelBsp& bsp, const formats::Vec3& point);

} // namespace odl::level
