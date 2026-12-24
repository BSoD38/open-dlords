#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace odl::render {

struct Box {
    glm::vec3 low{0.0F};
    glm::vec3 high{0.0F};
};

// True when nothing in the box can show on the screen that `to_clip` takes places to, Vulkan's
// with depth from 0 to w: all of the box lies beyond one side of the screen, or nearer than the
// nearest that is drawn, or past the farthest. A box that this does not find out of sight may
// yet be.
bool out_of_sight(const glm::mat4& to_clip, const Box& box);

// What such a `to_clip` shows, by its six sides.
class Frustum {
public:
    explicit Frustum(const glm::mat4& to_clip);

    // True when all of the sphere lies beyond one side. A sphere that this does not find out of
    // sight may yet be.
    bool excludes(const glm::vec3& centre, float radius) const;

private:
    // Each faces inwards, with a normal of length 1. One that the matrix leaves without a normal
    // is all zeros and excludes nothing.
    std::array<glm::vec4, 6> planes_{};
};

// Sorts depths into slices from near to far, each as many times as deep as the one before it:
// what is near covers more of the picture, and so the slices are thin there.
class DepthSlices {
public:
    static constexpr std::uint32_t count = 32;

    // From the depths that are to be sorted.
    explicit DepthSlices(std::span<const float> depths);

    // Never less for a greater depth.
    std::uint32_t of(float depth) const;

private:
    float nearest_ = 0;
    // 0 when all is one slice.
    float slices_per_doubling_ = 0;
};

} // namespace odl::render
