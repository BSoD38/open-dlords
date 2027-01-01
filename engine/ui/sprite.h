#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace odl::ui {

struct Rect {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;

    bool operator==(const Rect&) const = default;
};

inline bool contains(const Rect& place, float x, float y) {
    return x >= place.x && x < place.x + place.width && y >= place.y && y < place.y + place.height;
}

// A texture that the renderer has under `number`. Its size is in texels.
struct Texture {
    std::uint32_t number = 0;
    float width = 0;
    float height = 0;
};

// A rectangle of a texture, in texels from its top left corner: an icon of an atlas.
struct Region {
    std::uint32_t texture = 0;
    Rect source;

    bool operator==(const Region&) const = default;
};

// How many pixels of the screen a pixel of a layout takes, across and down.
struct Scale {
    float x = 1;
    float y = 1;
};

// Red, green, blue and alpha, each from 0 to 1.
using Colour = std::array<float, 4>;

// How a texture is sampled between its texels. `Trilinear` is for a sprite that is drawn smaller than its texture:
// it blends the mip levels of the texture too, and so takes in texels beside the rectangle of the sprite.
enum class Filter : std::uint8_t { Nearest, Linear, Trilinear };
inline constexpr std::size_t filter_count = 3;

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
