#include "engine/terrain/object_light.h"

#include <algorithm>
#include <cmath>

namespace odl::terrain {

namespace {

constexpr float min_range = 1.0F;
// What the ambient light takes of a light at the object's centre, and how much of that a
// special main light adds.
constexpr float in_ambient = 0.33F;
constexpr float ambient_under_a_special_light = 0.7F;

struct InRange {
    std::size_t source = 0;
    float range = 0;
    level::Colour at_centre{};
    float strength = -1.0F;
};

} // namespace

BesideTheSun lights_beside_the_sun(std::span<const ObjectLight> lights, const formats::Vec3& centre, float radius,
                                   const data::LightFactors& factors) {
    const auto in_range = [&](std::size_t i) {
        const auto& light = lights[i];
        const formats::Vec3 away{light.position.x - centre.x, light.position.y - centre.y,
                                 light.position.z - centre.z};
        const float distance = std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z);
        InRange found;
        if (!(distance - radius < light.range)) {
            return found;
        }
        found = {i, std::max(light.range, min_range), {}, 0.0F};
        const float left = std::max(found.range - distance, 0.0F);
        for (std::size_t part = 0; part < 3; ++part) {
            found.at_centre[part] = left * light.colour[part] / found.range;
        }
        found.strength = std::sqrt(found.at_centre[0] * found.at_centre[0] + found.at_centre[1] * found.at_centre[1] +
                                   found.at_centre[2] * found.at_centre[2]);
        return found;
    };
    InRange special;
    for (std::size_t i = 0; i < lights.size(); ++i) {
        if (lights[i].special) {
            if (const auto found = in_range(i); found.strength > special.strength) {
                special = found;
            }
        }
    }
    const bool special_main = special.strength >= 0.0F;
    std::array<InRange, BesideTheSun::max_lights> others{};
    for (std::size_t i = 0; i < lights.size(); ++i) {
        if (special_main && i == special.source) {
            continue;
        }
        const auto found = in_range(i);
        if (found.strength > others[0].strength) {
            others[1] = others[0];
            others[0] = found;
        } else if (found.strength > others[1].strength) {
            others[1] = found;
        }
    }

    BesideTheSun beside;
    const auto take = [&](const InRange& found) {
        const auto& colour = lights[found.source].colour;
        beside.lights[beside.count++] = {found.source,
                                         found.range,
                                         {colour[0] * factors.diffuse, colour[1] * factors.diffuse,
                                          colour[2] * factors.diffuse}};
    };
    if (special_main) {
        beside.special_main = true;
        take(special);
        for (std::size_t part = 0; part < 3; ++part) {
            beside.ambient[part] =
                special.at_centre[part] * in_ambient * factors.ambient * ambient_under_a_special_light;
            beside.specular[part] = special.at_centre[part] * factors.specular;
        }
    }
    for (const auto& found : others) {
        if (found.strength >= 0.0F && beside.count < beside.lights.size()) {
            take(found);
        }
    }
    return beside;
}

} // namespace odl::terrain
