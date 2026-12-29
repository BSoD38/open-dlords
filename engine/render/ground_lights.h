#pragma once

#include "engine/terrain/ground_light.h"
#include "engine/terrain/rules.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <vector>

namespace odl::render {

// One frame's light sources on the overworld's ground, as the ground and ground cover renderers
// take them. Only the first `GroundLightsData::max_lights` of them are shown.
struct GroundLights {
    terrain::Rules rules = terrain::collectors_rules;
    std::vector<terrain::GroundLight> sources;
    // The hour of the day, from 0 to 24.
    float hour = 0;
};

// As std140 lays out `GroundLights` of ground_light_data.glsl.
struct GroundLightsData {
    static constexpr std::size_t max_lights = 16;

    struct Light {
        glm::vec4 position{0.0F};
        glm::vec4 strength{0.0F};
    };

    glm::vec4 rules{0.0F};
    glm::vec4 tint{0.0F};
    std::array<Light, max_lights> lights{};
};

GroundLightsData ground_lights_data(const GroundLights& lights, const glm::dvec3& camera_position);

} // namespace odl::render
