#include "engine/terrain/object_light.h"

namespace odl::terrain {

namespace {

constexpr float min_range = 1.0F;
// What the ambient light takes of a light at the object's centre, and how much of that a
// special main light adds.
constexpr float in_ambient = 0.33F;
constexpr float ambient_under_a_special_light = 0.7F;

struct InRange {
    std::size_t source = 0;
    level::LightAtCentre light{0.0F, {}, -1.0F};
};

} // namespace

BesideTheSun lights_beside_the_sun(std::span<const ObjectLight> lights, const formats::Vec3& centre, float radius,
                                   const data::LightFactors& factors) {
    const auto in_range = [&](std::size_t i) {
        const auto& light = lights[i];
        const auto found = level::light_at(light.position, light.range, light.colour, centre, radius, min_range);
        return found ? InRange{i, *found} : InRange{};
    };
    InRange special;
    for (std::size_t i = 0; i < lights.size(); ++i) {
        if (lights[i].special) {
            if (const auto found = in_range(i); found.light.strength > special.light.strength) {
                special = found;
            }
        }
    }
    const bool special_main = special.light.strength >= 0.0F;
    std::array<InRange, BesideTheSun::max_lights> others{};
    for (std::size_t i = 0; i < lights.size(); ++i) {
        if (special_main && i == special.source) {
            continue;
        }
        const auto found = in_range(i);
        if (found.light.strength > others[0].light.strength) {
            others[1] = others[0];
            others[0] = found;
        } else if (found.light.strength > others[1].light.strength) {
            others[1] = found;
        }
    }

    BesideTheSun beside;
    const auto take = [&](const InRange& found) {
        const auto& colour = lights[found.source].colour;
        beside.lights[beside.count++] = {found.source,
                                         found.light.range,
                                         {colour[0] * factors.diffuse, colour[1] * factors.diffuse,
                                          colour[2] * factors.diffuse}};
    };
    if (special_main) {
        beside.special_main = true;
        take(special);
        for (std::size_t part = 0; part < 3; ++part) {
            beside.ambient[part] =
                special.light.colour[part] * in_ambient * factors.ambient * ambient_under_a_special_light;
            beside.specular[part] = special.light.colour[part] * factors.specular;
        }
    }
    for (const auto& found : others) {
        if (found.light.strength >= 0.0F && beside.count < beside.lights.size()) {
            take(found);
        }
    }
    return beside;
}

} // namespace odl::terrain
