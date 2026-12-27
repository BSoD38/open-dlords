#pragma once

#include "engine/formats/image.h"
#include "engine/level/level_mesh.h"
#include "engine/render/device.h"
#include "engine/render/targets.h"

#include <doctest/doctest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// The GPU named by ODL_RENDER_TEST_DEVICE, or the one the renderer would choose. Null on a
// machine without Vulkan, where these tests have nothing to check.
const odl::render::Device* device();

inline constexpr VkExtent2D frame_size{64, 64};
inline constexpr odl::render::Colour blue{0.0F, 0.0F, 1.0F, 1.0F};
inline constexpr int slack = 2;

// An orthographic projection into Vulkan's clip space that shows `half` units from the centre of
// the frame to each edge, with depth reversed as `ModelRenderer::perspective` has it.
inline glm::mat4 orthographic(float half, float near_plane, float far_plane) {
    auto projection = glm::orthoLH_ZO(-half, half, -half, half, far_plane, near_plane);
    projection[1][1] = -projection[1][1];
    return projection;
}

using Rgb = std::array<int, 3>;

inline Rgb colour_at(const odl::formats::Image& drawn, float x, float y) {
    REQUIRE(std::max(std::abs(x), std::abs(y)) < 1.0F);
    const auto column = static_cast<std::size_t>((x + 1.0F) / 2.0F * static_cast<float>(drawn.width));
    const auto row = static_cast<std::size_t>((1.0F - y) / 2.0F * static_cast<float>(drawn.height));
    const std::size_t at = (row * drawn.width + column) * 4;
    return {std::to_integer<int>(drawn.rgba[at]), std::to_integer<int>(drawn.rgba[at + 1]),
            std::to_integer<int>(drawn.rgba[at + 2])};
}

inline void check_colour(const odl::formats::Image& drawn, float x, float y, const Rgb& expected) {
    CAPTURE(x);
    CAPTURE(y);
    const auto colour = colour_at(drawn, x, y);
    CAPTURE(colour[0]);
    CAPTURE(colour[1]);
    CAPTURE(colour[2]);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(std::abs(colour[i] - expected[i]) <= slack);
    }
}

inline constexpr Rgb background{0, 0, 255};
inline constexpr Rgb white{255, 255, 255};
inline constexpr Rgb red{255, 0, 0};
inline constexpr Rgb green{0, 255, 0};
inline constexpr Rgb black{0, 0, 0};

inline odl::formats::Image plain(std::uint32_t side, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    odl::formats::Image made{side, side, false, {}};
    for (std::uint32_t i = 0; i < side * side; ++i) {
        made.rgba.insert(made.rgba.end(), {std::byte{r}, std::byte{g}, std::byte{b}, std::byte{255}});
    }
    return made;
}

// A camera-facing wall quad at depth z, as one batch, wound clockwise unless `turned_away`. Its
// texture coordinates run from 0 at the top left to `repeats` at the bottom right. It is fully
// lit: a level without a lightmap gets a white one.
inline void add_wall(odl::level::LevelMesh& mesh, float left, float bottom, float right, float top, float z, std::uint32_t texture,
              float repeats = 1.0F, bool turned_away = false) {
    if (mesh.lightmap.rgba.empty()) {
        mesh.lightmap = plain(2, 255, 255, 255);
    }
    const std::array<float, 2> lightmap_coordinates{1.0F, 1.0F};
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({{left, bottom, z}, {0, repeats}, lightmap_coordinates});
    mesh.vertices.push_back({{left, top, z}, {0, 0}, lightmap_coordinates});
    mesh.vertices.push_back({{right, top, z}, {repeats, 0}, lightmap_coordinates});
    mesh.vertices.push_back({{right, bottom, z}, {repeats, repeats}, lightmap_coordinates});
    const auto first_index = static_cast<std::uint32_t>(mesh.indices.size());
    for (const std::uint32_t corner : turned_away ? std::array{0U, 2U, 1U, 0U, 3U, 2U} : std::array{0U, 1U, 2U, 0U, 2U, 3U}) {
        mesh.indices.push_back(first + corner);
    }
    mesh.batches.push_back({0, texture, first_index, 6});
}
