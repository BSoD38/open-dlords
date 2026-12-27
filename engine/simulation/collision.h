#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/walking.h"

#include <cstdint>
#include <optional>

namespace odl::simulation {

// How an upright body as wide as a person gets through a level or over the overworld, in world
// units. Of a level, only the feet and the top of the head meet its walls, as in the game.

struct Floor {
    float height = 0;
    formats::Vec3 normal{0.0F, 1.0F, 0.0F};
};

// Where a body at `feet` that is to go `by` over the ground gets to (1.5C `00416170` and
// `00406e90`): along the walls that it meets, and up onto what is no higher than `highest_step`.
formats::Vec3 slide(const Paths& paths, const Body& body, const formats::Vec3& feet, const formats::Vec3& by,
                    float highest_step);
// How far it can go straight up, `rise` at most.
float headroom(const Paths& paths, const Body& body, const formats::Vec3& feet, float rise);
// The floor under a place, or the top of a prop: no higher over it than `above`, which holds for
// props alone, and no further under it than `below`.
std::optional<Floor> floor_near(const Paths& paths, const formats::Vec3& feet, float above, float below);
// Where a body that falls by `drop` gets to: down along what is too steep to be a floor.
formats::Vec3 fallen(const Paths& paths, const formats::Vec3& feet, float drop);
// Out of the props and the creatures that it is in, as it stands at `to` having come from `from`.
// Nothing when there is no room beside them. `number` is its own among the obstacles.
std::optional<formats::Vec3> out_of_the_way(const Paths& paths, std::uint32_t number, const Body& body,
                                            const formats::Vec3& from, const formats::Vec3& to, float highest_step);
// Where a door that goes `by` pushes or carries a body. Nothing when it cannot go so far.
std::optional<formats::Vec3> pushed(const Paths& paths, const Body& body, const formats::Vec3& feet,
                                    const formats::Vec3& by);

} // namespace odl::simulation
