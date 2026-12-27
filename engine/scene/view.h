#pragma once

#include "engine/formats/vec3.h"
#include "engine/level/fog.h"
#include "engine/render/targets.h"

#include <glm/glm.hpp>

#include <optional>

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

inline constexpr render::Colour background{0.16F, 0.18F, 0.22F, 1.0F};

// The game clears to the colour of the fog, where there is one.
inline render::Colour clear_colour(const std::optional<level::Fog>& fog) {
    return fog ? render::Colour{fog->colour[0], fog->colour[1], fog->colour[2], 1.0F} : background;
}

} // namespace odl::scene
