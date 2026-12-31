#include "engine/terrain/player_light.h"

#include "engine/level/moving_light.h"
#include "engine/terrain/day.h"

#include <cmath>

namespace odl::terrain {

namespace {

using formats::Vec3;

constexpr float full = 255.0F;
// Offsets from the player's position.
constexpr float ground_light_height = 1024.0F;
constexpr float ground_light_ahead = 1280.0F;
constexpr float head_height = 1766.0F;
constexpr float aside_of_the_head = 512.0F;

} // namespace

std::array<float, 3> PlayerLight::colour_at(float hour) const {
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

GroundLight PlayerLight::on_ground(const Vec3& feet, float heading, float hour) const {
    return {level::towards({feet.x, feet.y + ground_light_height, feet.z}, heading, ground_light_ahead), ground_radius,
            colour_at(hour)};
}

ObjectLight PlayerLight::on_objects(const Vec3& feet, const Vec3& camera, float hour) const {
    const Vec3 head{feet.x, feet.y + head_height, feet.z};
    const auto of_it = colour_at(hour);
    ObjectLight light{level::beside_the_head(head, camera, aside_of_the_head), object_range, {}, true};
    for (std::size_t part = 0; part < 3; ++part) {
        light.colour[part] = (by_the_hour ? std::floor(of_it[part] * 0.5F) : of_it[part]) / full;
    }
    return light;
}

} // namespace odl::terrain
