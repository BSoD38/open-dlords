#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

// What the tests of the pages of the Collector's Edition share, on a screen of 800 by 600, where a pixel of the layout
// is one of the screen.

// Every glyph is 4 wide and moves the pen by `advance`.
inline odl::ui::Font font_of(std::uint32_t texture, float advance) {
    odl::ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

inline std::vector<odl::ui::Sprite> with_texture(const std::vector<odl::ui::Sprite>& sprites, std::uint32_t texture) {
    std::vector<odl::ui::Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found),
                         [&](const odl::ui::Sprite& sprite) { return sprite.texture == texture; });
    return found;
}

// Whether `sprites` has `text` in `font` with its top left corner at `x`, `y`.
inline bool shows(const std::vector<odl::ui::Sprite>& sprites, const odl::ui::Font& font, std::string_view text,
                  float x, float y, const odl::ui::Colour& colour = {1, 1, 1, 1}) {
    std::vector<odl::ui::Sprite> line;
    odl::ui::add_text(line, font, text, x, y, colour);
    return !std::ranges::search(sprites, line).empty();
}

inline odl::ui::Sprite whole(const odl::ui::Texture& texture, float x, float y) {
    return {texture.number, {0, 0, texture.width, texture.height}, {x, y, texture.width, texture.height},
            odl::ui::Filter::Nearest};
}
