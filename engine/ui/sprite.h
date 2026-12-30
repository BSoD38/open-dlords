#pragma once

#include <cstdint>

namespace odl::ui {

struct Rect {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
};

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
};

} // namespace odl::ui
