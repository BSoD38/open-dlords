#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/lighting.h"

#include <array>
#include <cstddef>
#include <span>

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

// The lights of an object of the overworld besides its sunlight, as the game chooses them before
// it draws the object (1.5C `0048d480`, `00412500`, `00412820`): the two most intense at the
// object's centre, or the most intense special light and the most intense of the others, the
// other special lights among them. They are summed as docs/systems/model-drawing.md has it, with
// the sun before them.
struct BesideTheSun {
    // With the sun an object has three lights.
    static constexpr std::size_t max_lights = 2;

    struct Light {
        // Index into the lights given.
        std::size_t source = 0;
        float range = 0;
        // What the object takes of the light at the light's full intensity.
        level::Colour colour{};

        bool operator==(const Light&) const = default;
    };

    std::array<Light, max_lights> lights{};
    std::size_t count = 0;
    // The first of `lights` is a special light, and the object's main light in the sun's place.
    bool special_main = false;
    // What a special main light adds to the ambient light of the sun, and the colour of the
    // object's specular highlight from it.
    level::Colour ambient{};
    level::Colour specular{};

    std::span<const Light> all() const { return std::span(lights).first(count); }
    bool operator==(const BesideTheSun&) const = default;
};

// `centre` and `radius` are the object's bounding sphere in world units. Nothing occludes a
// light of the overworld. Among lights of equal intensity the earlier comes first.
BesideTheSun lights_beside_the_sun(std::span<const ObjectLight> lights, const formats::Vec3& centre, float radius,
                                   const data::LightFactors& factors);

} // namespace odl::terrain
