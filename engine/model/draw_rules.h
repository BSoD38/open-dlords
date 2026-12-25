#pragma once

#include "engine/model/drawable.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::model {

// How far the texture coordinates of a mesh have scrolled.
struct Scroll {
    float u = 0;
    float v = 0;

    bool operator==(const Scroll&) const = default;
};

// The texture that scrolls a mesh's texture coordinates: that of its first batch with a scroll
// amount. The whole mesh scrolls by it, the batches with other textures too.
const Texture* scrolling_texture(const Drawable& drawable, const Mesh& mesh);

// Advances `scroll` by one frame of `seconds`, the way the game steps the texture coordinates of
// a mesh whose first vertex has `first_vertex` as its stored coordinates.
void advance(Scroll& scroll, const data::TextureTraits& traits, std::array<float, 2> first_vertex, float seconds);

// The game clamps a frame's time step to this for whatever animates with time.
inline constexpr float max_frame_time = 0.1F;

// The order in which the game draws the triangles of an alpha-blended batch: by the depth of
// each triangle's nearest vertex, sorted front to back. `indices` holds three for each triangle,
// `depths` one value for each vertex that grows with its distance.
std::vector<std::uint32_t> ordered_by_depth(std::span<const std::uint32_t> indices, std::span<const float> depths);

// An alpha-blended batch queued for its pass.
struct Blended {
    std::size_t mesh = 0;
    std::size_t batch = 0;
    // Of the model the mesh belongs to.
    float distance = 0;
    // The index of the frame's instance the mesh is drawn for.
    std::size_t object = 0;
};

// Sorts the alpha-blended batches for their pass: back to front by their models' distances, and
// those of one distance in the order they were queued.
void order_blended(std::vector<Blended>& queue);

} // namespace odl::model
