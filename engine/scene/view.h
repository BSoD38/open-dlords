#pragma once

#include "engine/formats/vec3.h"

#include <glm/glm.hpp>

namespace odl::scene {

// What a scene is drawn from.
struct Camera {
    // From camera-relative positions to Vulkan's clip space.
    glm::mat4 view_projection{1.0F};
    // In the units of the scene.
    glm::dvec3 position{0.0};
};

// A member of the party, by the light that the game gives each.
struct LightBearer {
    // In the units of the scene.
    formats::Vec3 feet;
    // The member faces along (sin heading, 0, cos heading).
    float heading = 0;
};

} // namespace odl::scene
