#include "engine/ui/text.h"

#include <doctest/doctest.h>

#include <string_view>
#include <vector>

using namespace odl;
using ui::Colour;
using ui::Filter;
using ui::Rect;
using ui::Sprite;

namespace {

constexpr Colour white{1.0F, 1.0F, 1.0F, 1.0F};

// 20 glyphs in cells of 6 by 9. Those of the codes 3, 17 and 18 are 5, 4 and 6 wide, and the others have no
// width.
formats::BitmapFont bitmap_font() {
    formats::BitmapFont font;
    font.cell_width = 6;
    font.height = 9;
    font.spacing = -1;
    font.glyphs.resize(20);
    font.glyphs[3].width = 5;
    font.glyphs[17].width = 4;
    font.glyphs[18].width = 6;
    return font;
}

// 'A' stands on the line of the text, 'g' goes below it and ',' starts below it.
formats::AtlasFont atlas_font() {
    formats::AtlasFont font;
    font.glyphs = {{'A', 10, 20, 8, 12, 11}, {'g', 30, 0, 7, 10, 6}, {',', 40, 5, 3, 4, -2}};
    return font;
}

std::vector<Sprite> line(const ui::Font& font, std::string_view text, float x, float y, const Colour& colour = white,
                         ui::Scale scale = {}) {
    std::vector<Sprite> sprites;
    ui::add_text(sprites, font, text, x, y, colour, scale);
    return sprites;
}

} // namespace

TEST_CASE("a line in a bitmap font is a sprite of the sheet for each glyph, the pen at the top of the glyphs") {
    const auto font = ui::font_of(bitmap_font(), 7);
    // The codes 17 and 18 are the second and the third cell of the second row of the sheet.
    const Rect first{6, 9, 4, 9};
    const Rect second{12, 9, 6, 9};

    SUBCASE("the pen moves by the width of a glyph and the spacing of the font") {
        CHECK(line(font, "\x11\x12", 100, 50) ==
              std::vector<Sprite>{{7, first, {100, 50, 4, 9}, Filter::Nearest, white},
                                  {7, second, {103, 50, 6, 9}, Filter::Nearest, white}});
    }
    SUBCASE("the scale multiplies the glyphs and the moves of the pen, and filters when it is not a whole number") {
        CHECK(line(font, "\x11\x12", 100, 50, white, {2.0F, 2.0F}) ==
              std::vector<Sprite>{{7, first, {100, 50, 8, 18}, Filter::Nearest, white},
                                  {7, second, {106, 50, 12, 18}, Filter::Nearest, white}});
        CHECK(line(font, "\x11\x12", 100, 50, white, {1.5F, 1.5F}) ==
              std::vector<Sprite>{{7, first, {100, 50, 6, 13.5F}, Filter::Linear, white},
                                  {7, second, {104.5F, 50, 9, 13.5F}, Filter::Linear, white}});
    }
    SUBCASE("a line can be scaled more across than down") {
        CHECK(line(font, "\x11\x12", 100, 50, white, {2.0F, 1.0F}) ==
              std::vector<Sprite>{{7, first, {100, 50, 8, 9}, Filter::Nearest, white},
                                  {7, second, {106, 50, 12, 9}, Filter::Nearest, white}});
        CHECK(line(font, "\x11", 100, 50, white, {1.5F, 1.0F}) ==
              std::vector<Sprite>{{7, first, {100, 50, 6, 9}, Filter::Linear, white}});
        CHECK(line(font, "\x11", 100, 50, white, {1.0F, 1.5F}) ==
              std::vector<Sprite>{{7, first, {100, 50, 4, 13.5F}, Filter::Linear, white}});
    }
    SUBCASE("each sprite has the colour of the text") {
        const Colour gold{1.0F, 0.8F, 0.2F, 0.5F};
        CHECK(line(font, "\x11", 0, 0, gold) == std::vector<Sprite>{{7, first, {0, 0, 4, 9}, Filter::Nearest, gold}});
    }
    SUBCASE("a glyph without a width draws nothing and still moves the pen by the spacing") {
        CHECK(line(font, "\x11\x13\x12", 100, 50) ==
              std::vector<Sprite>{{7, first, {100, 50, 4, 9}, Filter::Nearest, white},
                                  {7, second, {102, 50, 6, 9}, Filter::Nearest, white}});
    }
    SUBCASE("a code that the font has no glyph for draws nothing and leaves the pen") {
        CHECK(line(font, "A\x11", 100, 50) == std::vector<Sprite>{{7, first, {100, 50, 4, 9}, Filter::Nearest, white}});
    }
    SUBCASE("the sprites come after those that are there already") {
        std::vector<Sprite> sprites(3);
        ui::add_text(sprites, font, "\x11", 0, 0);
        REQUIRE(sprites.size() == 4);
        CHECK(sprites[0] == Sprite{});
        CHECK(sprites[3].source == first);
    }
    SUBCASE("the width of a line is how far the pen moves, but for the codes below 15") {
        CHECK(ui::width_of(font, "\x11\x12") == 8.0F);
        CHECK(ui::width_of(font, "") == 0.0F);
        // The glyph of code 3 is drawn and moves the pen, as in the game.
        CHECK(ui::width_of(font, "\x03\x11") == 3.0F);
        CHECK(line(font, "\x03\x11", 100, 50) ==
              std::vector<Sprite>{{7, {18, 0, 5, 9}, {100, 50, 5, 9}, Filter::Nearest, white},
                                  {7, first, {104, 50, 4, 9}, Filter::Nearest, white}});
    }
    SUBCASE("the characters that fit in a width are those before the first that makes the line wider") {
        // The pen is at 3, 8 and 11 after them.
        const std::string_view text = "\x11\x12\x11";
        CHECK(ui::count_fitting(font, text, 11.0F) == 3);
        CHECK(ui::count_fitting(font, text, 500.0F) == 3);
        CHECK(ui::count_fitting(font, text, 10.0F) == 2);
        CHECK(ui::count_fitting(font, text, 8.0F) == 2);
        CHECK(ui::count_fitting(font, text, 7.0F) == 1);
        CHECK(ui::count_fitting(font, text, 2.0F) == 0);
        CHECK(ui::count_fitting(font, "", 2.0F) == 0);
        // A code below 15 takes no room, and is counted with those that fit.
        CHECK(ui::count_fitting(font, "\x03\x11", 3.0F) == 2);
        CHECK(ui::count_fitting(font, "\x03\x11", 2.0F) == 1);
    }
}

TEST_CASE("a text is UTF-8: a character up to U+00FF has the glyph of that character code, and any other that of "
          "'?'") {
    // 'e' with an acute accent is 4 wide and '?' is 6 wide.
    auto bitmap = bitmap_font();
    bitmap.glyphs.resize(256);
    bitmap.glyphs[0xE9].width = 4;
    bitmap.glyphs['?'].width = 6;
    const auto font = ui::font_of(bitmap, 7);
    const Rect accented{54, 126, 4, 9};
    const Rect unknown{90, 27, 6, 9};
    const std::string_view accented_twice = "\xC3\xA9\xC3\xA9";

    // U+00E9, U+0141 and U+00E9.
    CHECK(line(font, "\xC3\xA9\xC5\x81\xC3\xA9", 100, 50) ==
          std::vector<Sprite>{{7, accented, {100, 50, 4, 9}, Filter::Nearest, white},
                              {7, unknown, {103, 50, 6, 9}, Filter::Nearest, white},
                              {7, accented, {108, 50, 4, 9}, Filter::Nearest, white}});
    CHECK(ui::width_of(font, "\xC3\xA9\xC5\x81") == 8.0F);
    SUBCASE("a byte that starts no character is drawn as '?'") {
        CHECK(line(font, "\xA9", 100, 50) ==
              std::vector<Sprite>{{7, unknown, {100, 50, 6, 9}, Filter::Nearest, white}});
    }
    SUBCASE("the bytes that fit in a width end with a whole character") {
        // The pen is at 3 and at 6 after them.
        CHECK(ui::count_fitting(font, accented_twice, 6.0F) == 4);
        CHECK(ui::count_fitting(font, accented_twice, 5.0F) == 2);
        CHECK(ui::count_fitting(font, accented_twice, 2.0F) == 0);
    }
}

TEST_CASE("a line in an atlas font is a sprite of the atlas for each glyph, each as far above the pen as its ascent") {
    const auto font = ui::font_of(atlas_font(), 4, -2, 5, false);
    const Rect a{10, 20, 8, 12};
    const Rect g{30, 0, 7, 10};

    SUBCASE("a space moves the pen by its own width, without the spacing, and draws nothing") {
        CHECK(line(font, "A g", 200, 300) == std::vector<Sprite>{{4, a, {200, 289, 8, 12}, Filter::Nearest, white},
                                                                 {4, g, {211, 294, 7, 10}, Filter::Nearest, white}});
        CHECK(ui::width_of(font, "A g") == 16.0F);
    }
    SUBCASE("a glyph with an ascent below 0 starts under the pen") {
        CHECK(line(font, ",", 200, 300) ==
              std::vector<Sprite>{{4, {40, 5, 3, 4}, {200, 302, 3, 4}, Filter::Nearest, white}});
    }
    SUBCASE("a character without a glyph is left out") {
        CHECK(line(font, "AZg", 200, 300) == std::vector<Sprite>{{4, a, {200, 289, 8, 12}, Filter::Nearest, white},
                                                                 {4, g, {206, 294, 7, 10}, Filter::Nearest, white}});
        CHECK(ui::width_of(font, "AZg") == 11.0F);
    }
    SUBCASE("the scale also multiplies the ascent and the width of a space") {
        CHECK(line(font, "A g", 200, 300, white, {2.0F, 2.0F}) ==
              std::vector<Sprite>{{4, a, {200, 278, 16, 24}, Filter::Nearest, white},
                                  {4, g, {222, 288, 14, 20}, Filter::Nearest, white}});
    }
    SUBCASE("a font that the game filters is filtered at every scale") {
        const auto filtered = ui::font_of(atlas_font(), 4, -2, 5, true);
        CHECK(line(filtered, "A", 200, 300) == std::vector<Sprite>{{4, a, {200, 289, 8, 12}, Filter::Linear, white}});
    }
}
