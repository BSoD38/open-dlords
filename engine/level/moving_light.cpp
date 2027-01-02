#include "engine/level/moving_light.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace odl::level {

namespace {

using formats::Vec3;

constexpr float min_radius = 1.0F;
constexpr float min_range = 1.0F;

// For the player's light, in level units. Heights are above the player's position.
constexpr float wall_light_height = 64.0F;
constexpr float wall_light_ahead = 80.0F;
constexpr float min_extra = 32.0F;
constexpr float chest_height = 32.0F;
constexpr float head_height = 1766.0F / 16.0F;
constexpr float head_side_offset = 32.0F;

} // namespace

Vec3 towards(const Vec3& from, float heading, float distance) {
    return {from.x + std::sin(heading) * distance, from.y, from.z + std::cos(heading) * distance};
}

Vec3 player_light_position(const Vec3& head, const Vec3& camera, float distance) {
    constexpr float camera_rotation = std::numbers::pi_v<float> / 8.0F;
    // Directly above or below, the game takes the camera to be along +Z.
    const bool overhead = camera.x == head.x && camera.z == head.z;
    const float to_camera = overhead ? 0.0F : std::atan2(camera.x - head.x, camera.z - head.z);
    return towards(head, to_camera + camera_rotation, distance);
}

Colour MovingLight::on(const formats::LevelBsp::Plane& plane, const formats::LightmapAxes& axes,
                       const Vec3& point) const {
    const float full_range = std::max(radius, min_radius);
    const float from_plane = dot(plane.normal, position) - plane.distance;
    const float range = std::min(full_range, full_range - std::abs(from_plane) + extra);
    if (!(range >= min_range)) {
        return {};
    }
    const Vec3 foot = position - plane.normal * from_plane;
    const float along_s = std::abs(component(foot, axes.s) - component(point, axes.s));
    const float along_t = std::abs(component(foot, axes.t) - component(point, axes.t));
    // The game's distance metric between a point and the foot of the light.
    const float from_foot = std::max(along_s, along_t) + std::min(along_s, along_t) * 0.5F;
    if (!(from_foot < range)) {
        return {};
    }
    const float share = (range - from_foot) / full_range;
    return {colour[0] * share, colour[1] * share, colour[2] * share};
}

MovingLight PlayerLight::on_walls(const formats::LevelBsp& bsp, const Vec3& feet, float heading, unsigned flicker,
                                  std::span<const ModelPlacement> placements) const {
    const Vec3 from{feet.x, feet.y + wall_light_height, feet.z};
    return {trace(bsp, from, towards(from, heading, wall_light_ahead), placements), radius,
            min_extra + static_cast<float>(flicker % flickers), colour};
}

PointLight PlayerLight::on_objects(const formats::LevelBsp& bsp, const Vec3& feet, const Vec3& camera,
                                   std::span<const ModelPlacement> placements) const {
    const Vec3 head = trace(bsp, {feet.x, feet.y + chest_height, feet.z}, {feet.x, feet.y + head_height, feet.z},
                            placements);
    const auto position = trace(bsp, head, player_light_position(head, camera, head_side_offset), placements);
    return {position, radius, colour, false, true};
}

} // namespace odl::level
