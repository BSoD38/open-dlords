#include "engine/render/ground_lights.h"

#include "engine/terrain/day.h"

#include <algorithm>

namespace odl::render {

GroundLightsData ground_lights_data(const GroundLights& lights, const glm::dvec3& camera_position) {
    GroundLightsData data;
    const std::size_t count = std::min(lights.sources.size(), GroundLightsData::max_lights);
    const bool tints = lights.rules.light_sources_tint;
    data.rules = {static_cast<float>(count), tints ? 1.0F - terrain::share_of_the_day(lights.hour) : 1.0F,
                  tints ? 1.0F : 0.0F, 0.0F};
    data.tint = {terrain::light_source_tint[0], terrain::light_source_tint[1], terrain::light_source_tint[2], 0.0F};
    for (std::size_t i = 0; i < count; ++i) {
        const auto& source = lights.sources[i];
        const glm::dvec3 position{source.position.x, source.position.y, source.position.z};
        data.lights[i].position = glm::vec4(glm::vec3(position - camera_position), source.radius);
        data.lights[i].strength.x = tints ? 0.0F : terrain::raised_to(source);
    }
    return data;
}

} // namespace odl::render
