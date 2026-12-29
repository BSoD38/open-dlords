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

// The texture whose scroll settings move a mesh's texture coordinates: that of the first batch with
// a nonzero scroll amount. The whole mesh scrolls by it, including batches with other textures.
const Texture* scrolling_texture(const Drawable& drawable, const Mesh& mesh);

// Advances `scroll` by one frame of `seconds`, as the game does for a mesh whose first vertex has
// the stored texture coordinates `first_vertex`.
void advance(Scroll& scroll, const data::TextureTraits& traits, std::array<float, 2> first_vertex, float seconds);

// The game clamps the frame time step to this, in seconds, for all time-based animation.
inline constexpr float max_frame_time = 0.1F;

// Returns the indices of an alpha-blended batch in the game's drawing order: triangles sorted front
// to back by the depth of their nearest vertex. `indices` holds three for each triangle, `depths`
// one value for each vertex that grows with its distance.
std::vector<std::uint32_t> ordered_by_depth(std::span<const std::uint32_t> indices, std::span<const float> depths);

// An alpha-blended batch queued for its pass.
struct Blended {
    std::size_t mesh = 0;
    std::size_t batch = 0;
    // The distance of the model that the mesh belongs to.
    float distance = 0;
    // The index of the frame's instance the mesh is drawn for.
    std::size_t object = 0;
};

// Sorts the alpha-blended batches for their pass: back to front by the distance of their models.
// Batches at the same distance stay in the order they were queued.
void order_blended(std::vector<Blended>& queue);

} // namespace odl::model
