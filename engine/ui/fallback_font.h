#pragma once

#include "engine/formats/font.h"
#include "engine/formats/image.h"
#include "engine/ui/text.h"

#include <cstdint>

namespace odl::ui {

// Gives `made`, the `Font` of `font`, the glyphs of the fallback font, for the texts that `font` has not every
// glyph for (docs/systems/ui/drawing.md#the-fallback-font). They are those of Alegreya, or of Alegreya SC for a font
// whose small letters are small capitals, with capitals as tall as those of `font`, in the colour of its letters and
// with their dark edge if they have one. Returns the texture of those glyphs, which the renderer is to have under
// `texture`. Without the letters H, h and x in `font` to measure, `made` stays as it is and the texture is empty.
formats::Image add_fallback(Font& made, const formats::BitmapFont& font, const formats::FontPalette& palette,
                            std::uint32_t texture);
formats::Image add_fallback(Font& made, const formats::AtlasFont& font, std::uint32_t texture);

} // namespace odl::ui
