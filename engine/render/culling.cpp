#include "engine/render/culling.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace odl::render {

bool outside_frustum(const glm::mat4& to_clip, const BoundingBox& box) {
    std::array<glm::vec4, 8> corners;
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        corners[corner] = to_clip * glm::vec4((corner & 1U) != 0 ? box.high.x : box.low.x,
                                              (corner & 2U) != 0 ? box.high.y : box.low.y,
                                              (corner & 4U) != 0 ? box.high.z : box.low.z, 1.0F);
    }
    using Corner = const glm::vec4&;
    const auto all = [&corners](bool (*beyond)(Corner)) {
        return std::all_of(corners.begin(), corners.end(), beyond);
    };
    return all([](Corner at) { return at.x < -at.w; }) || all([](Corner at) { return at.x > at.w; }) ||
           all([](Corner at) { return at.y < -at.w; }) || all([](Corner at) { return at.y > at.w; }) ||
           all([](Corner at) { return at.z < 0.0F; }) || all([](Corner at) { return at.z > at.w; });
}

Frustum::Frustum(const glm::mat4& to_clip) {
    const auto row = [&to_clip](int number) {
        return glm::vec4(to_clip[0][number], to_clip[1][number], to_clip[2][number], to_clip[3][number]);
    };
    const glm::vec4 x = row(0);
    const glm::vec4 y = row(1);
    const glm::vec4 z = row(2);
    const glm::vec4 w = row(3);
    planes_ = {w + x, w - x, w + y, w - y, z, w - z};
    for (auto& plane : planes_) {
        const float length = glm::length(glm::vec3(plane));
        plane = length > 0.0F ? plane / length : glm::vec4(0.0F);
    }
}

bool Frustum::excludes(const glm::vec3& centre, float radius) const {
    return std::any_of(planes_.begin(), planes_.end(), [&](const glm::vec4& plane) {
        return glm::dot(glm::vec3(plane), centre) + plane.w < -radius;
    });
}

DepthSlices::DepthSlices(std::span<const float> depths) {
    if (depths.empty()) {
        return;
    }
    const auto [nearest, farthest] = std::minmax_element(depths.begin(), depths.end());
    // Anything nearer than this fraction of the farthest depth falls in the first slice.
    constexpr float least_share = 1.0F / 4096.0F;
    nearest_ = std::max(*nearest, *farthest * least_share);
    if (nearest_ > 0.0F && *farthest > nearest_) {
        slices_per_doubling_ = static_cast<float>(count) / std::log2(*farthest / nearest_);
    }
}

std::uint32_t DepthSlices::of(float depth) const {
    if (slices_per_doubling_ == 0.0F || !(depth > nearest_)) {
        return 0;
    }
    const float slice = std::log2(depth / nearest_) * slices_per_doubling_;
    return slice < static_cast<float>(count - 1) ? static_cast<std::uint32_t>(slice) : count - 1;
}

} // namespace odl::render
