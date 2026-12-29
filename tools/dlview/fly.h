#pragma once

#include <SDL3/SDL.h>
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
    // The matrix from camera-relative positions to Vulkan's clip space, for a frame of aspect ratio `aspect`.
    glm::mat4 view_projection(const Lens& lens, float aspect) const;
    // `along` holds how far to go to the right, up and ahead.
    void move(glm::vec3 along);
    void turn(float right, float up);
    void face(glm::vec3 target);
};

// Mouse and keyboard input that moves a camera.
class FlyingInput {
public:
    // `speed` is in camera units per second.
    explicit FlyingInput(float speed) : speed_(speed) {}

    // Mouse drag turns the camera; the wheel changes the speed.
    void handle(const SDL_Event& event, Fly& camera);
    // Turns the camera according to the arrow keys held for `seconds`. Returns the movement (right, up, ahead) from
    // the other held keys.
    glm::vec3 hold(float seconds, Fly& camera) const;

private:
    float speed_;
};

// Cycles what a renderer shows: textured and lit, then textures alone, then lighting alone.
template <typename Renderer>
void show_next_part(Renderer& renderer) {
    if (renderer.textured && renderer.lit) {
        renderer.lit = false;
    } else if (renderer.textured) {
        renderer.textured = false;
        renderer.lit = true;
    } else {
        renderer.textured = true;
    }
}
