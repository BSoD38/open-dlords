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
constexpr float head_side_offset = 512.0F;

} // namespace

std::array<float, 3> PlayerLight::colour_at(float hour) const {
    if (!is_hour_tinted) {
        return colour;
    }
    const float day_share = day_fraction(hour);
    std::array<float, 3> mixed{};
    for (std::size_t part = 0; part < 3; ++part) {
        mixed[part] = colour[part] * day_share + light_source_tint[part] * (1.0F - day_share);
    }
    return mixed;
}

GroundLight PlayerLight::on_ground(const Vec3& feet, float heading, float hour) const {
    return {level::towards({feet.x, feet.y + ground_light_height, feet.z}, heading, ground_light_ahead), ground_radius,
            colour_at(hour)};
}

ObjectLight PlayerLight::on_objects(const Vec3& feet, const Vec3& camera, float hour) const {
    const Vec3 head{feet.x, feet.y + head_height, feet.z};
    const auto light_colour = colour_at(hour);
    ObjectLight light{level::player_light_position(head, camera, head_side_offset), object_range, {}, true};
    for (std::size_t part = 0; part < 3; ++part) {
        light.colour[part] = (is_hour_tinted ? std::floor(light_colour[part] * 0.5F) : light_colour[part]) / full;
    }
    return light;
}

} // namespace odl::terrain
