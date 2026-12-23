#include "engine/level/moving_light.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace odl::level {

namespace {

using formats::Vec3;

constexpr float least_radius = 1.0F;
constexpr float least_reach = 1.0F;

// Of the party's light, over where the member stands and in level units.
constexpr float wall_light_height = 64.0F;
constexpr float wall_light_ahead = 80.0F;
constexpr float least_extra = 32.0F;
constexpr float chest_height = 32.0F;
constexpr float head_height = 1766.0F / 16.0F;
constexpr float aside_of_the_head = 32.0F;
constexpr float turn_from_the_camera = std::numbers::pi_v<float> / 8.0F;

float component(const Vec3& point, int axis) {
    return axis == 0 ? point.x : axis == 1 ? point.y : point.z;
}

Vec3 towards(const Vec3& from, float heading, float distance) {
    return {from.x + std::sin(heading) * distance, from.y, from.z + std::cos(heading) * distance};
}

} // namespace

Colour MovingLight::on(const formats::LevelBsp::Plane& plane, const formats::LightmapAxes& axes,
                       const Vec3& point) const {
    const float full_reach = std::max(radius, least_radius);
    const float from_plane =
        plane.normal.x * position.x + plane.normal.y * position.y + plane.normal.z * position.z - plane.distance;
    const float reach = std::min(full_reach, full_reach - std::abs(from_plane) + extra);
    if (!(reach >= least_reach)) {
        return {};
    }
    const Vec3 foot{position.x - from_plane * plane.normal.x, position.y - from_plane * plane.normal.y,
                    position.z - from_plane * plane.normal.z};
    const float along_s = std::abs(component(foot, axes.s) - component(point, axes.s));
    const float along_t = std::abs(component(foot, axes.t) - component(point, axes.t));
    // The game's measure of how far a point is from the foot of the light.
    const float from_foot = std::max(along_s, along_t) + std::min(along_s, along_t) * 0.5F;
    if (!(from_foot < reach)) {
        return {};
    }
    const float share = (reach - from_foot) / full_reach;
    return {colour[0] * share, colour[1] * share, colour[2] * share};
}

MovingLight PartyLight::on_walls(const formats::LevelBsp& bsp, const Vec3& feet, float heading, unsigned flicker,
                                 std::span<const ModelPlacement> placements) const {
    const Vec3 from{feet.x, feet.y + wall_light_height, feet.z};
    return {reached(bsp, from, towards(from, heading, wall_light_ahead), placements), radius,
            least_extra + static_cast<float>(flicker % flickers), colour};
}

PointLight PartyLight::on_things(const formats::LevelBsp& bsp, const Vec3& feet, const Vec3& camera,
                                 std::span<const ModelPlacement> placements) const {
    const Vec3 head = reached(bsp, {feet.x, feet.y + chest_height, feet.z}, {feet.x, feet.y + head_height, feet.z},
                              placements);
    // Straight above or below, the game takes the camera to stand along +Z.
    const bool overhead = camera.x == head.x && camera.z == head.z;
    const float to_camera = overhead ? 0.0F : std::atan2(camera.x - head.x, camera.z - head.z);
    const Vec3 beside = towards(head, to_camera + turn_from_the_camera, aside_of_the_head);
    return {reached(bsp, head, beside, placements), radius, colour, false, true};
}

} // namespace odl::level
