#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/walking.h"

#include <cstdint>
#include <optional>

namespace odl::simulation {

// How an upright body as wide as a person moves through a level or over the overworld, in world units. In a level,
// only the feet and the top of the head collide with walls, as in the game.

struct Floor {
    float height = 0;
    formats::Vec3 normal{0.0F, 1.0F, 0.0F};
};

// The position reached by a body at `feet` that moves `by` over the ground (1.5C `00416170` and `00406e90`). It
// slides along walls, and climbs steps no higher than `highest_step`.
formats::Vec3 slide(const Paths& paths, const Body& body, const formats::Vec3& feet, const formats::Vec3& by,
                    float highest_step);
// How far it can move straight up, at most `rise`.
float headroom(const Paths& paths, const Body& body, const formats::Vec3& feet, float rise);
// The floor or the top of a prop under a place, at most `below` under it. A prop top may also be at most `above` over
// it.
std::optional<Floor> floor_near(const Paths& paths, const formats::Vec3& feet, float above, float below);
// The position reached by a body that falls by `drop`. It slides down surfaces that are too steep to be a floor.
formats::Vec3 fallen(const Paths& paths, const formats::Vec3& feet, float drop);
// Moves a body that went from `from` to `to` out of the props and creatures that it overlaps. Nothing when there is
// no room beside them. `number` is the body's own obstacle number.
std::optional<formats::Vec3> out_of_the_way(const Paths& paths, std::uint32_t number, const Body& body,
                                            const formats::Vec3& from, const formats::Vec3& to, float highest_step);
// The position to which a door that moves `by` pushes or carries a body. Nothing when the body cannot move that far.
std::optional<formats::Vec3> pushed(const Paths& paths, const Body& body, const formats::Vec3& feet,
                                    const formats::Vec3& by);

} // namespace odl::simulation
