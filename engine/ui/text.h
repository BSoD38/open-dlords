#pragma once

#include "engine/formats/font.h"
#include "engine/ui/sprite.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace odl::ui {

// A font whose glyphs are sprites of one texture. Lengths are in pixels at a scale of 1.
struct Font {
    struct Glyph {
        // In the texture of the font. A glyph without a width draws nothing.
        Rect source;
        // How far the pen moves to the right after the glyph.
        float advance = 0;
        // How far the top of the glyph is below the pen.
        float drop = 0;
    };

    // The number that the renderer has the texture of the font under.
    std::uint32_t texture = 0;
    // Whether the glyphs are filtered at a scale that is a whole number too.
    bool filtered = false;
    // By character code.
    std::array<Glyph, 256> glyphs{};
    // The glyphs of the fallback font, by code point, in the texture `fallback_texture`: empty for a font without
    // them. A text is drawn whole with them when it has a character past U+00FF or one of `lacking`, the
    // character codes that the font of the game has no glyph for.
    std::unordered_map<char32_t, Glyph> fallback;
    std::uint32_t fallback_texture = 0;
    std::bitset<256> lacking;
};

// The glyphs of a bitmap font, where `BitmapFont::sheet` draws them. The pen is at the top of the glyphs.
Font font_of(const formats::BitmapFont& font, std::uint32_t texture);

// The glyphs of an atlas font on its atlas. The file does not hold the last three numbers: the game's program
// gives them with the name of the file. `spacing` is added to the width of a glyph to get to the next one, and
// a space moves the pen by `space_width`.
Font font_of(const formats::AtlasFont& font, std::uint32_t texture, int spacing, int space_width, bool filtered);

// Adds the sprites of a line of `text` to `sprites`. `text` is UTF-8: a character up to U+00FF has the glyph of
// that character code of the game, and any other character that of '?'. With the fallback font, a text that the
// font of the game has not every glyph for is drawn whole in the fallback font, with '?' for a character that it
// lacks as well. The pen starts at `x`, `y`, in pixels of the screen. `scale` multiplies the size of the glyphs
// and how far the pen moves.
void add_text(std::vector<Sprite>& sprites, const Font& font, std::string_view text, float x, float y,
              const Colour& colour = {1.0F, 1.0F, 1.0F, 1.0F}, Scale scale = {});

// The width of a line of `text` at a scale of 1. As in the game, the character codes below 15 count for nothing,
// though `add_text` moves the pen for them.
float width_of(const Font& font, std::string_view text);

// How many bytes of `text`, from its first, hold the characters that make a line no wider than `width` at a scale
// of 1. The character codes below 15 are counted and take no room, as in the game (1.5C `00460260`).
std::size_t count_fitting(const Font& font, std::string_view text, float width);

// `text` with capitals for the letters a to z alone (1.5C `0048a660`).
std::string to_ascii_upper(std::string text);

// `text` in UTF-8 with capitals for the letters a to z and for the character codes 0xE0 to 0xFF (steam `004a20f0`).
std::string in_capitals(std::string_view text);

} // namespace odl::ui
