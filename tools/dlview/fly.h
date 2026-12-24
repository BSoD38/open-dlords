#pragma once

#include <glm/glm.hpp>

// A camera that moves freely through a level, in the level's units.
struct Fly {
    // How much it sees from the bottom of the frame to the top, in radians.
    static constexpr float field_of_view = 1.0F;

    glm::vec3 position{0.0F};
    float yaw = 0;   // radians about Y, from +Z towards +X
    float pitch = 0; // radians above the horizon

    glm::vec3 ahead() const;
    // Takes a place in the level to Vulkan's screen, for a frame `aspect` times as wide as it is high.
    glm::mat4 to_clip(float aspect) const;
    // The same for a place counted from where the camera is.
    glm::mat4 eye_to_clip(float aspect) const;
    // `along` holds how far to go to the right, up and ahead.
    void move(glm::vec3 along);
    void turn(float right, float up);
    void face(glm::vec3 target);
};
