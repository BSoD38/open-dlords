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
