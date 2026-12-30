#include "engine/ui/text.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace odl::ui {

namespace {

constexpr unsigned char first_measured_code = 15;

} // namespace

Font font_of(const formats::BitmapFont& font, std::uint32_t texture) {
    Font made;
    made.texture = texture;
    const auto columns = formats::BitmapFont::sheet_columns;
    for (std::size_t code = 0; code < std::min(font.glyphs.size(), made.glyphs.size()); ++code) {
        const auto width = static_cast<float>(font.glyphs[code].width);
        made.glyphs[code].source = {static_cast<float>(code % columns * font.cell_width),
                                    static_cast<float>(code / columns * font.height), width,
                                    static_cast<float>(font.height)};
        made.glyphs[code].advance = width + static_cast<float>(font.spacing);
    }
    return made;
}

Font font_of(const formats::AtlasFont& font, std::uint32_t texture, int spacing, int space_width, bool filtered) {
    Font made;
    made.texture = texture;
    made.filtered = filtered;
    for (const auto& glyph : font.glyphs) {
        const auto width = static_cast<float>(glyph.width);
        made.glyphs[glyph.character] = {
            {static_cast<float>(glyph.x), static_cast<float>(glyph.y), width, static_cast<float>(glyph.height)},
            width + static_cast<float>(spacing),
            -static_cast<float>(glyph.ascent)};
    }
    made.glyphs[' '] = {{}, static_cast<float>(space_width), 0.0F};
    return made;
}

void add_text(std::vector<Sprite>& sprites, const Font& font, std::string_view text, float x, float y,
              const Colour& colour, Scale scale) {
    const bool whole = scale.x == std::floor(scale.x) && scale.y == std::floor(scale.y);
    const auto filter = font.filtered || !whole ? Filter::Linear : Filter::Nearest;
    for (const char character : text) {
        const auto& glyph = font.glyphs[static_cast<unsigned char>(character)];
        if (glyph.source.width > 0) {
            sprites.push_back({font.texture,
                               glyph.source,
                               {x, y + glyph.drop * scale.y, glyph.source.width * scale.x,
                                glyph.source.height * scale.y},
                               filter,
                               colour});
        }
        x += glyph.advance * scale.x;
    }
}

float width_of(const Font& font, std::string_view text) {
    float width = 0;
    for (const char character : text) {
        const auto code = static_cast<unsigned char>(character);
        if (code >= first_measured_code) {
            width += font.glyphs[code].advance;
        }
    }
    return width;
}

std::size_t count_fitting(const Font& font, std::string_view text, float width) {
    float line = 0;
    std::size_t count = 0;
    for (const char character : text) {
        const auto code = static_cast<unsigned char>(character);
        if (code >= first_measured_code) {
            line += font.glyphs[code].advance;
            if (line > width) {
                break;
            }
        }
        ++count;
    }
    return count;
}

} // namespace odl::ui
