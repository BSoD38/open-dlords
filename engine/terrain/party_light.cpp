#include "engine/terrain/party_light.h"

#include "engine/terrain/day.h"

#include <cmath>
#include <numbers>

namespace odl::terrain {

namespace {

using formats::Vec3;

constexpr float full = 255.0F;
// Above the member's position.
constexpr float ground_light_height = 1024.0F;
constexpr float ground_light_ahead = 1280.0F;
constexpr float head_height = 1766.0F;
constexpr float aside_of_the_head = 512.0F;
constexpr float rotation_from_the_camera = std::numbers::pi_v<float> / 8.0F;

Vec3 towards(const Vec3& from, float heading, float distance) {
    return {from.x + std::sin(heading) * distance, from.y, from.z + std::cos(heading) * distance};
}

} // namespace

std::array<float, 3> PartyLight::colour_at(float hour) const {
    if (!by_the_hour) {
        return colour;
    }
    const float of_the_day = share_of_the_day(hour);
    std::array<float, 3> mixed{};
    for (std::size_t part = 0; part < 3; ++part) {
        mixed[part] = colour[part] * of_the_day + light_source_tint[part] * (1.0F - of_the_day);
    }
    return mixed;
}

GroundLight PartyLight::on_ground(const Vec3& feet, float heading, float hour) const {
    return {towards({feet.x, feet.y + ground_light_height, feet.z}, heading, ground_light_ahead), ground_radius,
            colour_at(hour)};
}

ObjectLight PartyLight::on_objects(const Vec3& feet, const Vec3& camera, float hour) const {
    const Vec3 head{feet.x, feet.y + head_height, feet.z};
    // Directly above or below, the game takes the camera to be along +Z.
    const bool overhead = camera.x == head.x && camera.z == head.z;
    const float to_camera = overhead ? 0.0F : std::atan2(camera.x - head.x, camera.z - head.z);
    const auto of_it = colour_at(hour);
    ObjectLight light{towards(head, to_camera + rotation_from_the_camera, aside_of_the_head), object_range, {}, true};
    for (std::size_t part = 0; part < 3; ++part) {
        light.colour[part] = (by_the_hour ? std::floor(of_it[part] * 0.5F) : of_it[part]) / full;
    }
    return light;
}

} // namespace odl::terrain
