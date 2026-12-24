#pragma once

#include <glm/glm.hpp>

#include <optional>

// How much of the world a camera sees: what the game shows, or a field of view of the viewer's.
struct Lens {
    Lens(bool steam_release, std::optional<float> field_of_view);

    // In radians, from the bottom to the top of a frame `aspect` times as wide as it is high.
    float vertical_field_of_view(float aspect) const;

private:
    float zoom_;
    std::optional<float> field_of_view_;
};

// A camera that moves freely through a level, in the level's units.
struct Fly {
    glm::vec3 position{0.0F};
    float yaw = 0;   // radians about Y, from +Z towards +X
    float pitch = 0; // radians above the horizon

    glm::vec3 ahead() const;
    // Takes a place in the level to Vulkan's screen, for a frame `aspect` times as wide as it is high.
    glm::mat4 to_clip(const Lens& lens, float aspect) const;
    // The same for a place counted from where the camera is.
    glm::mat4 eye_to_clip(const Lens& lens, float aspect) const;
    // `along` holds how far to go to the right, up and ahead.
    void move(glm::vec3 along);
    void turn(float right, float up);
    void face(glm::vec3 target);
};
