#pragma once

#include <glm/glm.hpp>

// A camera that moves freely through a level, in the level's units.
struct Fly {
    glm::vec3 position{0.0F};
    float yaw = 0;   // radians about Y, from +Z towards +X
    float pitch = 0; // radians above the horizon

    glm::vec3 ahead() const;
    // Takes a place in the level to Vulkan's screen, for a frame `aspect` times as wide as it is high.
    glm::mat4 to_clip(float aspect) const;
    // `along` holds how far to go to the right, up and ahead.
    void move(glm::vec3 along);
    void turn(float right, float up);
    void face(glm::vec3 target);
};
