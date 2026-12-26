#include "fly.h"

#include "engine/camera/perspective.h"
#include "engine/render/model_renderer.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float nearest = 2.0F;
constexpr float farthest = 60000.0F;
constexpr float steepest = 1.5F;
constexpr glm::vec3 up{0.0F, 1.0F, 0.0F};

} // namespace

Lens::Lens(bool steam_release, std::optional<float> field_of_view)
    : zoom_(steam_release ? odl::camera::steam_zoom : odl::camera::collectors_zoom), field_of_view_(field_of_view) {}

float Lens::vertical_field_of_view(float aspect) const {
    return field_of_view_.value_or(odl::camera::vertical_field_of_view(zoom_, aspect));
}

glm::vec3 Fly::ahead() const {
    return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
}

glm::mat4 Fly::to_clip(const Lens& lens, float aspect) const {
    return odl::render::ModelRenderer::perspective(lens.vertical_field_of_view(aspect), aspect, nearest, farthest) *
           glm::lookAtLH(position, position + ahead(), up);
}

glm::mat4 Fly::view_projection(const Lens& lens, float aspect) const {
    return odl::render::ModelRenderer::perspective(lens.vertical_field_of_view(aspect), aspect, nearest, farthest) *
           glm::lookAtLH(glm::vec3(0.0F), ahead(), up);
}

void Fly::move(glm::vec3 along) {
    const glm::vec3 right{std::cos(yaw), 0.0F, -std::sin(yaw)};
    position += right * along.x + up * along.y + ahead() * along.z;
}

void Fly::turn(float right, float upwards) {
    yaw += right;
    pitch = std::clamp(pitch + upwards, -steepest, steepest);
}

void Fly::face(glm::vec3 target) {
    const auto towards = target - position;
    const float level = std::hypot(towards.x, towards.z);
    if (level == 0.0F && towards.y == 0.0F) {
        return;
    }
    yaw = level == 0.0F ? yaw : std::atan2(towards.x, towards.z);
    pitch = std::clamp(std::atan2(towards.y, level), -steepest, steepest);
}

void FlyingInput::handle(const SDL_Event& event, Fly& camera) {
    constexpr float turn_per_pixel = 0.004F;
    constexpr float speed_per_notch = 1.25F;
    if (event.type == SDL_EVENT_MOUSE_MOTION && (event.motion.state & SDL_BUTTON_LMASK) != 0) {
        camera.turn(event.motion.xrel * turn_per_pixel, -event.motion.yrel * turn_per_pixel);
    } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        speed_ *= std::pow(speed_per_notch, event.wheel.y);
    }
}

glm::vec3 FlyingInput::hold(float seconds, Fly& camera) const {
    constexpr float rotation_per_second = 1.6F;
    constexpr float hurry = 4.0F;
    // By scancode, so that the four keys under the left hand move on any keyboard layout.
    const bool* keys = SDL_GetKeyboardState(nullptr);
    const auto held = [keys](SDL_Scancode forwards, SDL_Scancode backwards) {
        return static_cast<float>(keys[forwards]) - static_cast<float>(keys[backwards]);
    };
    camera.turn(held(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT) * rotation_per_second * seconds,
                held(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN) * rotation_per_second * seconds);
    const float distance = speed_ * seconds * (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT] ? hurry : 1.0F);
    return glm::vec3(held(SDL_SCANCODE_D, SDL_SCANCODE_A), held(SDL_SCANCODE_E, SDL_SCANCODE_Q),
                     held(SDL_SCANCODE_W, SDL_SCANCODE_S)) * distance;
}
