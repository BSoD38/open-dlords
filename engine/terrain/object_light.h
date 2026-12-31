#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/lighting.h"

#include <cstddef>
#include <span>
#include <vector>

namespace odl::terrain {

// A light as it lights objects on the overworld, in world units from the overworld's corner. A prop
// carries it, or the game creates it for one frame.
struct ObjectLight {
    formats::Vec3 position;
    // Linear attenuation: full intensity at the light, zero at this distance from it.
    float range = 0;
    level::Colour colour{1.0F, 1.0F, 1.0F};
    // See `level::PointLight::special`.
    bool special = false;

    bool operator==(const ObjectLight&) const = default;
};

// The lights on an overworld object besides its sunlight: all that reach it, with the most intense
// special light first. They are summed as docs/systems/model-drawing.md describes: the sun comes
// before them, or after the first one when that is a special light.
struct BesideTheSun {
    struct Light {
        // Index into the lights given.
        std::size_t source = 0;
        float range = 0;
        // The object's share of the light at the light's full intensity.
        level::Colour colour{};

        bool operator==(const Light&) const = default;
    };

    std::vector<Light> lights;
    // The first of `lights` is a special light, which replaces the sun as the object's main light.
    bool special_main = false;
    // What a special main light adds to the sun's ambient light, and the colour of the specular
    // highlight that it gives the object.
    level::Colour ambient{};
    level::Colour specular{};

    bool operator==(const BesideTheSun&) const = default;
};

// `centre` and `radius` are the object's bounding sphere in world units. Overworld lights are never
// occluded. `is_player`: see `level::share_of_special_light`.
BesideTheSun lights_beside_the_sun(std::span<const ObjectLight> lights, const formats::Vec3& centre, float radius,
                                   const data::LightFactors& factors, bool is_player = false);

} // namespace odl::terrain
