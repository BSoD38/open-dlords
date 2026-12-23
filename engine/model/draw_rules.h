#pragma once

#include "engine/model/drawable.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::model {

// By how much the texture coordinates of a mesh have moved.
struct Scroll {
    float u = 0;
    float v = 0;

    bool operator==(const Scroll&) const = default;
};

// The texture that moves a mesh's texture coordinates: that of its first batch with a scroll
// amount. The whole mesh moves by it, the batches with other textures too.
const Texture* scrolling_texture(const Drawable& drawable, const Mesh& mesh);

// Moves `scroll` on by one frame of `seconds`, the way the game steps the coordinates of a mesh
// whose first vertex has `first_vertex` as its stored coordinates.
void advance(Scroll& scroll, const data::TextureTraits& traits, std::array<float, 2> first_vertex, float seconds);

// The game gives a frame at most this long to whatever moves with time.
inline constexpr float longest_frame = 0.1F;

// The order in which the game draws the triangles of a blended batch: by the depth of each
// triangle's nearest corner, the nearest triangle first. `indices` holds three for each triangle,
// `depths` one number for each vertex that grows with its distance.
std::vector<std::uint32_t> ordered_by_depth(std::span<const std::uint32_t> indices, std::span<const float> depths);

// A blended batch waiting for its pass.
struct Blended {
    std::size_t mesh = 0;
    std::size_t batch = 0;
    // Of the model the mesh belongs to.
    float distance = 0;
    // Which of the objects of a frame the mesh is drawn for.
    std::size_t object = 0;
};

// The blended batches in the order of their pass: those of the farthest model first, and those of
// one distance in the order they were met.
void order_blended(std::vector<Blended>& queue);

} // namespace odl::model
