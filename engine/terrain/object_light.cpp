#include "engine/terrain/object_light.h"

#include <algorithm>
#include <cstddef>

namespace odl::terrain {

namespace {

constexpr float min_range = 1.0F;
// The share of a main light's intensity at the object's centre that goes into ambient light.
constexpr float in_ambient = 0.33F;

} // namespace

BesideTheSun lights_beside_the_sun(std::span<const ObjectLight> lights, const formats::Vec3& centre, float radius,
                                   const data::LightFactors& factors, bool is_player) {
    BesideTheSun beside;
    std::size_t main = 0;
    level::LightAtCentre special{0.0F, {}, -1.0F};
    for (std::size_t i = 0; i < lights.size(); ++i) {
        const auto& [position, range, colour, is_special] = lights[i];
        const auto found = level::light_at(position, range, colour, centre, radius, min_range);
        if (!found) {
            continue;
        }
        if (is_special && found->strength > special.strength) {
            special = *found;
            main = beside.lights.size();
            beside.special_main = true;
        }
        beside.lights.push_back(
            {i, found->range,
             {colour[0] * factors.diffuse, colour[1] * factors.diffuse, colour[2] * factors.diffuse}});
    }
    if (beside.special_main) {
        const auto first = beside.lights.begin();
        const auto of_main = first + static_cast<std::ptrdiff_t>(main);
        std::rotate(first, of_main, of_main + 1);
        const auto share = level::share_of_special_light(is_player);
        for (std::size_t part = 0; part < 3; ++part) {
            first->colour[part] *= share.of_the_light;
            beside.ambient[part] = special.colour[part] * in_ambient * factors.ambient * share.of_its_ambient;
            beside.specular[part] = special.colour[part] * factors.specular;
        }
    }
    return beside;
}

} // namespace odl::terrain
