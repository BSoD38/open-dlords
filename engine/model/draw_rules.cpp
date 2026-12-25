#include "engine/model/draw_rules.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace odl::model {

namespace {

// The game scrolls back by one whole texture once the first vertex's coordinate exceeds this.
constexpr float farthest_coordinate = 2.0F;

float step(int amount, float coordinate, float seconds) {
    float moved = std::fmod(static_cast<float>(amount) * seconds * data::TextureTraits::scroll_rate, 1.0F);
    if (moved < 0.0F) {
        moved += 1.0F;
    }
    if (coordinate > farthest_coordinate) {
        moved -= 1.0F;
    }
    return moved;
}

} // namespace

const Texture* scrolling_texture(const Drawable& drawable, const Mesh& mesh) {
    if (!mesh.rigid) {
        return nullptr;
    }
    for (const auto& batch : mesh.batches) {
        if (batch.texture) {
            const auto& texture = drawable.textures[*batch.texture];
            if (texture.traits.scroll_u != 0 || texture.traits.scroll_v != 0) {
                return &texture;
            }
        }
    }
    return nullptr;
}

void advance(Scroll& scroll, const data::TextureTraits& traits, std::array<float, 2> first_vertex, float seconds) {
    scroll.u += step(traits.scroll_u, first_vertex[0] + scroll.u, seconds);
    scroll.v += step(traits.scroll_v, first_vertex[1] + scroll.v, seconds);
}

std::vector<std::uint32_t> ordered_by_depth(std::span<const std::uint32_t> indices, std::span<const float> depths) {
    const std::size_t count = indices.size() / 3;
    std::vector<float> nearest(count);
    for (std::size_t triangle = 0; triangle < count; ++triangle) {
        const auto corner = [&](std::size_t i) { return depths[indices[triangle * 3 + i]]; };
        nearest[triangle] = std::min({corner(0), corner(1), corner(2)});
    }
    std::vector<std::size_t> order(count);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return nearest[a] < nearest[b]; });

    std::vector<std::uint32_t> ordered;
    ordered.reserve(count * 3);
    for (const auto triangle : order) {
        const auto first = indices.begin() + static_cast<std::ptrdiff_t>(triangle * 3);
        ordered.insert(ordered.end(), first, first + 3);
    }
    return ordered;
}

void order_blended(std::vector<Blended>& queue) {
    std::stable_sort(queue.begin(), queue.end(),
                     [](const Blended& a, const Blended& b) { return a.distance > b.distance; });
}

} // namespace odl::model
