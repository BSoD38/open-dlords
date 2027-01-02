#include "engine/ui/text.h"

#include "engine/formats/text.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace odl::ui {

namespace {

constexpr char32_t first_measured_code = 15;

bool is_in_fallback(const Font& font, std::string_view text) {
    while (!font.fallback.empty() && !text.empty()) {
        if (const char32_t character = formats::take_code_point(text);
            character >= font.lacking.size() || font.lacking[character]) {
            return true;
        }
    }
    return false;
}

const Font::Glyph& glyph_of(const Font& font, bool in_fallback, char32_t character) {
    if (!in_fallback) {
        return font.glyphs[character < font.glyphs.size() ? character : U'?'];
    }
    static const Font::Glyph none;
    auto found = font.fallback.find(character);
    if (found == font.fallback.end() && character >= U' ') {
        found = font.fallback.find(U'?');
    }
    return found != font.fallback.end() ? found->second : none;
}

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
    const bool integer_scale = scale.x == std::floor(scale.x) && scale.y == std::floor(scale.y);
    const auto filter = font.filtered || !integer_scale ? Filter::Linear : Filter::Nearest;
    const bool in_fallback = is_in_fallback(font, text);
    while (!text.empty()) {
        const auto& glyph = glyph_of(font, in_fallback, formats::take_code_point(text));
        if (glyph.source.width > 0) {
            sprites.push_back({in_fallback ? font.fallback_texture : font.texture,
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
    const bool in_fallback = is_in_fallback(font, text);
    while (!text.empty()) {
        if (const char32_t character = formats::take_code_point(text); character >= first_measured_code) {
            width += glyph_of(font, in_fallback, character).advance;
        }
    }
    return width;
}

std::size_t count_fitting(const Font& font, std::string_view text, float width) {
    const auto full_text = text;
    const auto size = text.size();
    const bool in_fallback = is_in_fallback(font, text);
    float line = 0;
    std::size_t fitting = 0;
    while (!text.empty()) {
        if (const char32_t character = formats::take_code_point(text); character >= first_measured_code) {
            line += glyph_of(font, in_fallback, character).advance;
            if (line > width) {
                break;
            }
        }
        fitting = size - text.size();
    }
    // Without the characters that do not fit, the text may be one for the font of the game, of other widths.
    const auto fitted = full_text.substr(0, fitting);
    return in_fallback && !is_in_fallback(font, fitted) ? count_fitting(font, fitted, width) : fitting;
}

std::string to_ascii_upper(std::string text) {
    std::ranges::transform(text, text.begin(), [](char letter) {
        return letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    });
    return text;
}

std::string in_capitals(std::string_view text) {
    constexpr char32_t small_to_capital = 0x20;
    std::string capitals;
    while (!text.empty()) {
        char32_t code = formats::take_code_point(text);
        if ((code >= 'a' && code <= 'z') || (code >= 0xE0 && code <= 0xFF)) {
            code -= small_to_capital;
        }
        formats::append_utf8(capitals, code);
    }
    return capitals;
}

} // namespace odl::ui
