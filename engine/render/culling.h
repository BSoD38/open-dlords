#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace odl::render {

struct BoundingBox {
    glm::vec3 low{0.0F};
    glm::vec3 high{0.0F};
};

// True when the box lies wholly outside the view frustum of `to_clip` (Vulkan clip space, depth
// from 0 to w): all of it is beyond one side plane, the near plane or the far plane.
// Conservative: a box that is not culled may still be outside the frustum.
bool outside_frustum(const glm::mat4& to_clip, const BoundingBox& box);

// The view frustum of a `to_clip` matrix like that, as its six planes.
class Frustum {
public:
    explicit Frustum(const glm::mat4& to_clip);

    // True when the whole bounding sphere lies behind one plane. Conservative: a sphere that is
    // not culled may still be outside the frustum.
    bool excludes(const glm::vec3& centre, float radius) const;

private:
    // Inward-facing planes with unit normals. A plane for which the matrix gives a zero normal is
    // all zeros and excludes nothing.
    std::array<glm::vec4, 6> planes_{};
};

// Bins depths into slices from near to far. Each slice is deeper than the one before it by the
// same factor, so near slices are thin, because near objects cover more of the screen.
class DepthSlices {
public:
    static constexpr std::uint32_t count = 32;

    // Fits the slices to the depths that will be binned.
    explicit DepthSlices(std::span<const float> depths);

    // The slice index of `depth`. Monotonic: a greater depth never gives a smaller index.
    std::uint32_t of(float depth) const;

private:
    float nearest_ = 0;
    // 0 when there is only one slice.
    float slices_per_doubling_ = 0;
};

} // namespace odl::render
