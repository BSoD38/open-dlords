#include "engine/formats/rgb565.h"
#include "engine/ui/fallback_font.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>
#include <vector>

using namespace odl;
using formats::AtlasFont;
using formats::BitmapFont;
using formats::FontPalette;
using formats::Image;
using ui::Sprite;

namespace {

// Colour 1 of the palette is the dark edge of the letters and colour 2 the letters themselves.
constexpr std::uint16_t dark = 0x1082;
constexpr std::uint16_t gold = 0xD5CE;
using Rgba = std::array<std::uint8_t, 4>;

FontPalette palette() {
    FontPalette made;
    made.colours.resize(FontPalette::row_count * FontPalette::colours_per_row);
    made.colours[FontPalette::drawn_row * FontPalette::colours_per_row + 1] = dark;
    made.colours[FontPalette::drawn_row * FontPalette::colours_per_row + 2] = gold;
    return made;
}

Rgba opaque(std::uint16_t colour) {
    const auto rgb = formats::rgb565_to_rgb888(colour);
    return {rgb[0], rgb[1], rgb[2], 255};
}

// A bitmap font of 256 glyphs, 12 wide in cells of 12 by 14, that moves the pen by 10 for each. A letter is a
// block from the column 2 to the column 9 with a dark edge of one pixel around it. H goes from the row 2 to the
// row 9, x from the row 4, and h from `top_of_h`. The space shows nothing.
BitmapFont bitmap_font(std::size_t top_of_h = 2) {
    BitmapFont font;
    font.cell_width = 12;
    font.height = 14;
    font.kind = BitmapFont::Kind::Indexed;
    font.spacing = -2;
    font.glyphs.resize(256);
    for (auto& glyph : font.glyphs) {
        glyph.width = 12;
        glyph.pixels.assign(12 * 14, 0);
    }
    const auto letter = [&](char code, std::size_t top) {
        auto& pixels = font.glyphs[static_cast<unsigned char>(code)].pixels;
        for (std::size_t y = top - 1; y <= 10; ++y) {
            for (std::size_t x = 1; x <= 10; ++x) {
                pixels[y * 12 + x] = y >= top && y <= 9 && x >= 2 && x <= 9 ? 2 : 1;
            }
        }
    };
    letter('H', 2);
    letter('h', top_of_h);
    letter('x', 4);
    letter('?', 2);
    return font;
}

// An atlas font whose letters are blocks of one colour, 10 wide, that stand on the line: H is 12 tall, x is 9
// and h is `height_of_h`.
AtlasFont atlas_font(std::uint32_t height_of_h = 12) {
    AtlasFont font;
    font.atlas.width = 32;
    font.atlas.height = 12;
    font.atlas.has_alpha = true;
    font.atlas.rgba.resize(32 * 12 * 4);
    const auto letter = [&](char code, std::uint32_t x, std::uint32_t height) {
        font.glyphs.push_back(
            {static_cast<std::uint8_t>(code), x, 0, 10, height, static_cast<std::int32_t>(height)});
        for (std::uint32_t row = 0; row < height; ++row) {
            for (std::uint32_t column = x; column < x + 10; ++column) {
                const std::array texel{std::byte{200}, std::byte{180}, std::byte{120}, std::byte{255}};
                std::ranges::copy(texel, font.atlas.rgba.begin() + (row * 32 + column) * 4);
            }
        }
    };
    letter('H', 0, 12);
    letter('h', 10, height_of_h);
    letter('x', 20, 9);
    return font;
}

// The first and the last row of a glyph, from the pen down, that has a texel with an alpha of `min_alpha` or more.
std::array<int, 2> rows_of(const std::vector<Rgba>& texels, const ui::Font::Glyph& glyph, int min_alpha) {
    const auto width = static_cast<std::size_t>(glyph.source.width);
    std::array rows{1000, -1000};
    for (std::size_t at = 0; at < texels.size(); ++at) {
        if (texels[at][3] >= min_alpha) {
            const int row = static_cast<int>(glyph.drop) + static_cast<int>(at / width);
            rows = {std::min(rows[0], row), std::max(rows[1], row)};
        }
    }
    return rows;
}

// The texels of a glyph, row by row.
std::vector<Rgba> texels_of(const Image& texture, const ui::Font::Glyph& glyph) {
    const auto left = static_cast<std::size_t>(glyph.source.x);
    const auto top = static_cast<std::size_t>(glyph.source.y);
    std::vector<Rgba> texels;
    for (std::size_t y = top; y < top + static_cast<std::size_t>(glyph.source.height); ++y) {
        for (std::size_t x = left; x < left + static_cast<std::size_t>(glyph.source.width); ++x) {
            const auto* channels = &texture.rgba[(y * texture.width + x) * 4];
            auto& texel = texels.emplace_back();
            std::ranges::transform(channels, channels + texel.size(), texel.begin(),
                                   [](std::byte channel) { return std::to_integer<std::uint8_t>(channel); });
        }
    }
    return texels;
}

std::vector<Sprite> line(const ui::Font& font, std::string_view text) {
    std::vector<Sprite> sprites;
    ui::add_text(sprites, font, text, 100, 50);
    return sprites;
}

// U+0141 and U+0142, the capital and the small L with a stroke, and U+00EF, the small i with two dots.
constexpr char32_t capital_l_with_stroke = 0x141;
constexpr char32_t small_l_with_stroke = 0x142;
constexpr char32_t i_with_dots = 0xEF;

} // namespace

TEST_CASE("the fallback font has the letters that a font of the game lacks, as tall as its capitals and where "
          "they stand") {
    const auto font = bitmap_font();
    auto made = ui::font_of(font, 7);
    const auto texture = ui::add_fallback(made, font, palette(), 9);
    REQUIRE(texture.width > 0);
    CHECK(texture.has_alpha);
    CHECK(texture.rgba.size() == std::size_t{texture.width} * texture.height * 4);
    CHECK(made.fallback_texture == 9);

    SUBCASE("it has the Latin, the Greek and the Cyrillic letters, and those that the font of the game has too") {
        // U+0416 is a Cyrillic letter and U+03A9 a Greek one.
        for (const char32_t character : {capital_l_with_stroke, i_with_dots, U'\u0416', U'\u03A9', U'H', U' '}) {
            CAPTURE(static_cast<std::uint32_t>(character));
            CHECK(made.fallback.contains(character));
        }
        CHECK(!made.fallback.contains(0x9F8D));
    }
    SUBCASE("the font of the game lacks a character code whose glyph shows nothing, but for a space") {
        CHECK(made.lacking[i_with_dots]);
        CHECK(made.lacking['A']);
        CHECK(!made.lacking['H']);
        CHECK(!made.lacking[' ']);
        CHECK(!made.lacking[0xA0]);
        CHECK(!made.lacking[0x7F]);
    }
    SUBCASE("a capital is as tall as the H of the font and stands on its line, with the dark edge around it") {
        const auto& glyph = made.fallback.at(U'H');
        const auto texels = texels_of(texture, glyph);
        // The H of the font has its dark edge in the rows 1 and 10.
        CHECK(rows_of(texels, glyph, 1) == std::array{1, 10});
        // The letter starts at the column 2, as the H of the font does, after its dark edge.
        const auto width = static_cast<std::size_t>(glyph.source.width);
        const auto shown_in_column = [&](std::size_t column) {
            std::set<Rgba> shown;
            for (std::size_t at = column; at < texels.size(); at += width) {
                if (texels[at][3] != 0) {
                    shown.insert(texels[at]);
                }
            }
            return shown;
        };
        CHECK(shown_in_column(0).empty());
        CHECK(shown_in_column(1) == std::set{opaque(dark)});
        CHECK(shown_in_column(2).size() > 1);
        CHECK(std::ranges::count(texels, opaque(gold)) > 8);
        SUBCASE("a pixel shows or does not, with nothing between") {
            CHECK(std::ranges::all_of(texels, [](const Rgba& texel) { return texel[3] == 0 || texel[3] == 255; }));
        }
    }
    SUBCASE("a space moves the pen as far as in the font of the game, and shows nothing") {
        CHECK(made.fallback.at(U' ').advance == made.glyphs[' '].advance);
        CHECK(made.fallback.at(U' ').source.width == 0.0F);
    }
    SUBCASE("a text that the font of the game has every glyph for is drawn with them") {
        const auto sprites = line(made, "Hx H");
        REQUIRE(sprites.size() == 4);
        CHECK(std::ranges::all_of(sprites, [](const Sprite& sprite) { return sprite.texture == 7; }));
        CHECK(ui::width_of(made, "Hx H") == 40.0F);
    }
    SUBCASE("a text with a character that the font of the game lacks is drawn whole in the fallback font") {
        const auto& h = made.fallback.at(U'H');
        const auto& l = made.fallback.at(capital_l_with_stroke);
        for (const std::string_view text : {"H\xC5\x81", "H\xC3\xAF", "HA"}) {
            CAPTURE(text);
            const auto sprites = line(made, text);
            REQUIRE(sprites.size() == 2);
            CHECK(sprites[0] == Sprite{9, h.source, {100, 51, h.source.width, h.source.height}, ui::Filter::Nearest});
            CHECK(sprites[1].texture == 9);
            CHECK(sprites[1].target.x == 100.0F + h.advance);
        }
        CHECK(ui::width_of(made, "H\xC5\x81") == h.advance + l.advance);
        CHECK(ui::count_fitting(made, "H\xC5\x81", h.advance + l.advance - 1.0F) == 1);
        SUBCASE("and a character that the fallback font lacks as well is its '?'") {
            // U+9F8D, a Chinese character.
            const auto sprites = line(made, "\xE9\xBE\x8D");
            REQUIRE(sprites.size() == 1);
            CHECK(sprites[0].texture == 9);
            CHECK(sprites[0].source == made.fallback.at(U'?').source);
        }
    }
}

TEST_CASE("the characters of a text that fit a width are measured in the font that draws them") {
    const auto font = bitmap_font();
    auto made = ui::font_of(font, 7);
    ui::add_fallback(made, font, palette(), 9);
    // An x of the font of the game moves the pen by 10, and an x of the fallback font by less.
    REQUIRE(made.fallback.at(U'x').advance < 10.0F);
    // Eight x and an i with two dots, which the font of the game lacks.
    const std::string_view text = "xxxxxxxx\xC3\xAF";
    CHECK(ui::count_fitting(made, text, 50.0F) == 5);
    // With the i, the text is in the fallback font.
    const float full_width = ui::width_of(made, text);
    CHECK(full_width < 90.0F);
    CHECK(ui::count_fitting(made, text, full_width) == text.size());
    // Without the i, the x are in the font of the game.
    const auto fitting = ui::count_fitting(made, text, full_width - 1.0F);
    CHECK(fitting < 8);
    CHECK(ui::width_of(made, text.substr(0, fitting)) <= full_width - 1.0F);
}

TEST_CASE("a font of the game lacks the y with two dots, in whose place it has the sharp s") {
    constexpr std::size_t sharp_s = 0xDF;
    constexpr std::size_t y_with_dots = 0xFF;
    auto font = bitmap_font();
    font.glyphs[sharp_s] = font.glyphs['H'];
    font.glyphs[y_with_dots] = font.glyphs['H'];
    auto made = ui::font_of(font, 7);
    ui::add_fallback(made, font, palette(), 9);
    CHECK(!made.lacking[sharp_s]);
    CHECK(made.lacking[y_with_dots]);
}

TEST_CASE("the fallback font has small capitals for a font of the game whose h is no taller than its x") {
    const auto height_of = [](const ui::Font& font, char32_t character) {
        return font.fallback.at(character).source.height;
    };
    const auto with_small_letters = bitmap_font();
    auto made = ui::font_of(with_small_letters, 7);
    ui::add_fallback(made, with_small_letters, palette(), 9);
    CHECK(height_of(made, small_l_with_stroke) >= height_of(made, capital_l_with_stroke));

    const auto with_small_capitals = bitmap_font(4);
    made = ui::font_of(with_small_capitals, 7);
    ui::add_fallback(made, with_small_capitals, palette(), 9);
    CHECK(height_of(made, small_l_with_stroke) < height_of(made, capital_l_with_stroke));
}

TEST_CASE("the fallback font of an atlas font is in the colour of its letters, with edges that show in part") {
    const auto font = atlas_font();
    auto made = ui::font_of(font, 4, -2, 5, false);
    const auto texture = ui::add_fallback(made, font, 9);
    REQUIRE(texture.width > 0);
    const auto& glyph = made.fallback.at(U'H');
    const auto texels = texels_of(texture, glyph);
    // The letter is as far above the line as the H of the font, and stands on the line.
    CHECK(rows_of(texels, glyph, 128) == std::array{-12, -1});
    CHECK(std::ranges::any_of(texels, [](const Rgba& texel) { return texel[3] >= 128; }));
    CHECK(std::ranges::any_of(texels, [](const Rgba& texel) { return texel[3] > 0 && texel[3] < 255; }));
    // Each colour is that of the letters of the font, multiplied by the alpha of its pixel.
    const auto is_of = [](std::uint8_t channel, int colour, int alpha) {
        return std::abs(int{channel} - colour * alpha / 255) <= 1;
    };
    CHECK(std::ranges::all_of(texels, [&](const Rgba& texel) {
        return is_of(texel[0], 200, texel[3]) && is_of(texel[1], 180, texel[3]) && is_of(texel[2], 120, texel[3]);
    }));
    CHECK(made.lacking['A']);
    CHECK(!made.lacking['x']);
    SUBCASE("a font whose h is as low as its x gets small capitals") {
        const auto small_capitals = atlas_font(9);
        auto other = ui::font_of(small_capitals, 4, -2, 5, false);
        ui::add_fallback(other, small_capitals, 9);
        const auto height_of = [](const ui::Font& of, char32_t character) {
            return of.fallback.at(character).source.height;
        };
        CHECK(height_of(other, small_l_with_stroke) < height_of(other, capital_l_with_stroke));
        CHECK(height_of(made, small_l_with_stroke) >= height_of(made, capital_l_with_stroke));
    }
}

TEST_CASE("a font of the game without the letters to measure has no fallback font") {
    auto font = bitmap_font();
    font.glyphs['x'].pixels.assign(12 * 14, 0);
    auto made = ui::font_of(font, 7);
    const auto texture = ui::add_fallback(made, font, palette(), 9);
    CHECK(texture.width == 0);
    CHECK(made.fallback.empty());
    CHECK(made.lacking.none());
    // U+0141 is the '?' of the font of the game.
    const auto sprites = line(made, "\xC5\x81");
    REQUIRE(sprites.size() == 1);
    CHECK(sprites[0].texture == 7);
}
