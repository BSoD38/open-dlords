#pragma once

#include <array>
#include <cstdint>

namespace odl::ui {

struct Rect {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;

    bool operator==(const Rect&) const = default;
};

// Red, green, blue and alpha, each from 0 to 1.
using Colour = std::array<float, 4>;

// How a texture is sampled between its texels.
enum class Filter : std::uint8_t { Nearest, Linear };

// A rectangle of a texture, drawn over a rectangle of the screen.
struct Sprite {
    // The number that the renderer has the texture under.
    std::uint32_t texture = 0;
    // In texels, from the top left corner of the texture.
    Rect source;
    // In pixels, from the top left corner of the screen.
    Rect target;
    Filter filter = Filter::Nearest;
    // Multiplies each texel.
    Colour colour{1.0F, 1.0F, 1.0F, 1.0F};

    bool operator==(const Sprite&) const = default;
};

} // namespace odl::ui
