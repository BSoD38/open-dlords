#include "orbit.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr float field_of_view = 0.7F;
constexpr glm::vec3 up{0.0F, 1.0F, 0.0F};

} // namespace

void Orbit::frame(const odl::model::Drawable& drawable, const odl::model::Pose& pose) {
    const auto world = odl::render::ModelRenderer::axis_conversion();
    glm::vec3 lowest(std::numeric_limits<float>::max());
    glm::vec3 highest(std::numeric_limits<float>::lowest());
    for (std::size_t mesh = 0; mesh < drawable.meshes.size(); ++mesh) {
        for (const auto& vertex : drawable.skinned_vertices(pose, mesh)) {
            const auto point = glm::vec3(world * glm::vec4(vertex.position.x, vertex.position.y, vertex.position.z, 1.0F));
            lowest = glm::min(lowest, point);
            highest = glm::max(highest, point);
        }
    }
    const auto leaf_positions = drawable.leaf_positions(pose);
    for (std::size_t leaf = 0; leaf < leaf_positions.size(); ++leaf) {
        const auto& place = leaf_positions[leaf];
        const auto centre = glm::vec3(world * glm::vec4(place.x, place.y, place.z, 1.0F));
        const glm::vec3 half_extent(drawable.leaves[leaf].size * odl::model::Leaf::extent);
        lowest = glm::min(lowest, centre - half_extent);
        highest = glm::max(highest, centre + half_extent);
    }
    const bool empty = lowest.x > highest.x;
    centre_ = empty ? glm::vec3(0.0F) : (lowest + highest) * 0.5F;
    radius_ = empty ? 1.0F : std::max(glm::length(highest - lowest) * 0.5F, 1e-3F);
}

odl::render::View Orbit::view(float aspect) const {
    // The narrower of the two fields of view decides the distance at which the whole model fits.
    const float narrow = aspect >= 1.0F ? field_of_view : 2.0F * std::atan(std::tan(field_of_view / 2.0F) * aspect);
    const float distance = radius_ / std::sin(narrow / 2.0F) * 1.05F / zoom;
    const glm::vec3 towards_camera{std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};

    odl::render::View view;
    view.world = odl::render::ModelRenderer::axis_conversion();
    view.camera_position = centre_ + towards_camera * distance;
    view.camera = glm::lookAtLH(view.camera_position, centre_, up);
    view.projection = odl::render::ModelRenderer::perspective(field_of_view, aspect, std::max(distance - radius_, distance * 0.01F) * 0.5F,
                                                              distance + radius_ * 2.0F);
    const auto right = glm::normalize(glm::cross(up, -towards_camera));
    const auto above = glm::cross(-towards_camera, right);
    view.light_direction = glm::normalize(towards_camera * 0.6F + above * 0.7F - right * 0.4F);
    if (!lit) {
        view.light_colour = glm::vec3(0.0F);
        view.ambient = glm::vec3(1.0F);
    }
    return view;
}
