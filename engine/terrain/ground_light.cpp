#include "engine/terrain/ground_light.h"

#include "engine/formats/terrain.h"
#include "engine/terrain/day.h"

#include <algorithm>
#include <cmath>

namespace odl::terrain {

namespace {

using formats::Terrain;
using formats::Vec3;

constexpr float full = 255.0F;

// How much of a light reaches a point: all of it at the light, none from its radius on.
float reaching(const GroundLight& light, const Vec3& point) {
    const Vec3 away{point.x - light.position.x, point.y - light.position.y, point.z - light.position.z};
    const float distance = std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z);
    return light.radius > 0.0F && distance <= light.radius ? 1.0F - distance / light.radius : 0.0F;
}

// The weight out of 255 of what a light source blends into the ground.
float blended(const Rules& rules, std::uint8_t light, float hour) {
    return rules.light_sources_tint ? static_cast<float>(light) * (1.0F - share_of_the_day(hour))
                                    : static_cast<float>(light);
}

std::array<float, 3> tinted(const std::array<float, 3>& in_daylight, float weight) {
    std::array<float, 3> colour{};
    for (std::size_t part = 0; part < 3; ++part) {
        colour[part] = weight > 0.0F ? std::floor((weight * light_source_tint[part] +
                                                   (full - weight) * in_daylight[part]) / full)
                                     : std::floor(in_daylight[part]);
    }
    return colour;
}

} // namespace

float raised_to(const GroundLight& light) {
    return std::clamp(std::max({light.colour[0], light.colour[1], light.colour[2]}), 0.0F, full);
}

LitGround lit(const Rules& rules, std::span<const GroundLight> lights, const Vec3& point, std::uint8_t shade) {
    LitGround ground{shade, 0};
    for (const auto& light : lights) {
        const float reaches = reaching(light, point);
        if (!rules.light_sources_tint) {
            ground.shade = std::max(ground.shade, static_cast<std::uint8_t>(raised_to(light) * reaches));
        }
        ground.light = std::max(ground.light, static_cast<std::uint8_t>(full * reaches));
    }
    return ground;
}

LitGround lit_under(const Rules& rules, std::span<const GroundLight> lights, float x, float z, float ground,
                    std::uint8_t shade) {
    constexpr int own_weight = 8;
    constexpr int weights = 16;
    const auto corner = [](float along) { return std::max(std::trunc(along / Terrain::cell_size), 0.0F); };
    const auto at = [&](int aside_x, int aside_z) {
        return lit(rules, lights,
                   {(corner(x) + static_cast<float>(aside_x)) * Terrain::cell_size, ground,
                    (corner(z) + static_cast<float>(aside_z)) * Terrain::cell_size},
                   0);
    };
    const LitGround own = at(0, 0);
    int raised = own.shade * own_weight;
    for (const int aside_z : {-1, 0, 1}) {
        for (const int aside_x : {-1, 0, 1}) {
            if (aside_x != 0 || aside_z != 0) {
                raised += at(aside_x, aside_z).shade;
            }
        }
    }
    return {std::max(shade, static_cast<std::uint8_t>(raised / weights)), own.light};
}

std::array<float, 3> ground_colour(const Rules& rules, const std::array<float, 3>& own,
                                   const std::array<float, 3>& day, std::uint8_t light, float hour) {
    const float weight = blended(rules, light, hour);
    std::array<float, 3> in_daylight{};
    for (std::size_t part = 0; part < 3; ++part) {
        in_daylight[part] = own[part] * day[part] / full;
    }
    if (rules.light_sources_tint) {
        return tinted(in_daylight, weight);
    }
    std::array<float, 3> colour{};
    for (std::size_t part = 0; part < 3; ++part) {
        colour[part] = std::floor(in_daylight[part]);
        if (weight > 0.0F) {
            colour[part] = std::floor((weight * own[part] + (full - weight) * colour[part]) / full);
        }
    }
    return colour;
}

std::array<float, 3> cover_colour(const Rules& rules, std::uint8_t shade, const std::array<float, 3>& day,
                                  std::uint8_t light, float hour) {
    const auto grey = static_cast<float>(shade);
    return ground_colour(rules, {grey, grey, grey}, day, light, hour);
}

} // namespace odl::terrain
