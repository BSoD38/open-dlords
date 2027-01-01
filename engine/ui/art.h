#pragma once

#include "engine/formats/image.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace odl::ui {

// Which pixels of a bitmap of the game's interface show nothing: docs/systems/ui/drawing.md.
enum class Transparency : std::uint8_t {
    // None.
    Opaque,
    // Those of pure green: red 0, green 255, blue 0.
    GreenKey,
    // Each by its fourth byte, in a bitmap of 32 bits.
    Alpha,
};

// Multiplies each colour of `image` by the alpha of its pixel, which is how the renderer of sprites takes a texture.
void premultiply(formats::Image& image);
// The same for a texture that adds its light to what is below it and hides nothing: its pixels keep no alpha.
void premultiply_to_add(formats::Image& image);
// The premultiplied image of what was drawn alone over opaque black and over opaque white: its alpha is what the two
// have in common. Throws std::invalid_argument for images of two sizes.
formats::Image cut_out(const formats::Image& over_black, const formats::Image& over_white);

// A bitmap of the game's interface as a texture for sprites: each colour is multiplied by the alpha of its pixel.
// Throws a FormatError for a file that is not a BMP of 24 or 32 bits.
formats::Image read_art(std::span<const std::byte> bmp, Transparency transparency);

} // namespace odl::ui
