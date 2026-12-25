#pragma once

#include <glm/glm.hpp>

#include <optional>

// A camera's field of view: the game's, or one the viewer sets.
struct Lens {
    Lens(bool steam_release, std::optional<float> field_of_view);

    // In radians, for a frame of aspect ratio `aspect` (width over height).
    float vertical_field_of_view(float aspect) const;

private:
    float zoom_;
    std::optional<float> field_of_view_;
};

// A free-fly camera in a level, in the level's units.
struct Fly {
    glm::vec3 position{0.0F};
    float yaw = 0;   // radians about Y, from +Z towards +X
    float pitch = 0; // radians above the horizon

    glm::vec3 ahead() const;
    // The view-projection matrix, from level space to Vulkan's clip space, for a frame of aspect ratio `aspect`.
    glm::mat4 to_clip(const Lens& lens, float aspect) const;
    // The same for a camera-relative position.
    glm::mat4 view_projection(const Lens& lens, float aspect) const;
    // `along` holds how far to go to the right, up and ahead.
    void move(glm::vec3 along);
    void turn(float right, float up);
    void face(glm::vec3 target);
};
