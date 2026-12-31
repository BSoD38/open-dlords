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
// slides along walls, and climbs steps no higher than `max_step_height`.
formats::Vec3 slide(const Paths& paths, const Body& body, const formats::Vec3& feet, const formats::Vec3& by,
                    float max_step_height);
// Where a body at `feet`, which touches a wall ahead of it, stands once it has pulled itself up the ledge on that wall.
// `step` is how far it goes in this step. Nothing where it finds no ledge in reach with room to stand on, or one so low
// that it can jump onto it, and nothing on the overworld (1.5C `00541140`).
std::optional<formats::Vec3> ledge_ahead(const Paths& paths, std::uint32_t number, const Body& body,
                                         const formats::Vec3& feet, float heading, float step);
// How far it can move straight up, at most `rise`.
float headroom(const Paths& paths, const Body& body, const formats::Vec3& feet, float rise);
// The floor or the top of a prop under a place, at most `below` under it. A prop top may also be at most `above` over
// it.
std::optional<Floor> floor_near(const Paths& paths, const formats::Vec3& feet, float above, float below);
// The position reached by a body that falls by `drop`. It slides down surfaces that are too steep to be a floor.
formats::Vec3 fallen(const Paths& paths, const formats::Vec3& feet, float drop);
// The height of the ground under a place, however far down, or of the prop on it. Nothing where a level has no floor.
std::optional<float> ground_below(const Paths& paths, const formats::Vec3& feet, float above);
// Whether a body at `feet` has the floor so far under it that it falls there. False where no floor is under it at all.
bool has_a_drop_under(const Paths& paths, const formats::Vec3& feet);
// How far the surface of `liquid` is above the feet, at most the height of the body. 0 when the feet are not in it.
float depth_in(Liquid liquid, const Paths& paths, const Body& body, const formats::Vec3& feet);

// The highest step that a body gets onto while it falls or jumps.
inline constexpr float max_step_height_in_the_air = 384.0F;
// `drop_between` for a body that falls without having jumped.
inline constexpr float drop_in_a_fall = 12288.0F;
// The distance fallen between two moments of a fall, in seconds since its start. The fall speed is `drop` times the
// square of twice the time (1.5C `005419f0`).
float drop_between(float drop, float from, float to);
// The position reached by a body in the air or in water that moves up by `climb`, or down when that is negative.
struct Climbed {
    formats::Vec3 feet;
    // Set when it comes down on a floor or the top of a prop.
    std::optional<Floor> floor{};
    bool hits_its_head = false;
};
Climbed climbed(const Paths& paths, const Body& body, const formats::Vec3& feet, float climb, float max_step_height);
// Moves a body that went from `from` to `to` out of the props and creatures that it overlaps. Nothing when there is
// no room beside them. `number` is the body's own obstacle number.
std::optional<formats::Vec3> out_of_the_way(const Paths& paths, std::uint32_t number, const Body& body,
                                            const formats::Vec3& from, const formats::Vec3& to, float max_step_height);
// The position to which a door that moves `by` pushes or carries a body. Nothing when the body cannot move that far.
std::optional<formats::Vec3> pushed(const Paths& paths, const Body& body, const formats::Vec3& feet,
                                    const formats::Vec3& by);

} // namespace odl::simulation
