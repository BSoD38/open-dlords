#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/lighting.h"

#include <cstddef>
#include <span>
#include <vector>

namespace odl::terrain {

// A light of the overworld as it lights the objects there, in world units from the overworld's
// corner: one that a prop carries, or one that the game makes for a frame.
struct ObjectLight {
    formats::Vec3 position;
    // Linear attenuation: full intensity at the light, none at this distance from it.
    float range = 0;
    level::Colour colour{1.0F, 1.0F, 1.0F};
    // See `level::PointLight::special`.
    bool special = false;

    bool operator==(const ObjectLight&) const = default;
};

// The lights of an object of the overworld besides its sunlight: all that reach it, the most
// intense special light first. They are summed as docs/systems/model-drawing.md has it, with the
// sun before them, or after a special light.
struct BesideTheSun {
    struct Light {
        // Index into the lights given.
        std::size_t source = 0;
        float range = 0;
        // What the object takes of the light at the light's full intensity.
        level::Colour colour{};

        bool operator==(const Light&) const = default;
    };

    std::vector<Light> lights;
    // The first of `lights` is a special light, and the object's main light in the sun's place.
    bool special_main = false;
    // What a special main light adds to the ambient light of the sun, and the colour of the
    // object's specular highlight from it.
    level::Colour ambient{};
    level::Colour specular{};

    bool operator==(const BesideTheSun&) const = default;
};

// `centre` and `radius` are the object's bounding sphere in world units. Nothing occludes a
// light of the overworld.
BesideTheSun lights_beside_the_sun(std::span<const ObjectLight> lights, const formats::Vec3& centre, float radius,
                                   const data::LightFactors& factors);

} // namespace odl::terrain
