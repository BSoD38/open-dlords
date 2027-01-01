#include <doctest/doctest.h>

#include "engine/ui/item_frame.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::FrameLine;
using ui::ItemFrame;
using ui::Rect;
using ui::Sprite;
using ui::SteamItemFrame;

namespace {

constexpr std::uint32_t white = 90;
constexpr std::uint32_t text_font = 91;
constexpr std::uint32_t cost_font = 92;

// Every glyph of a font is 4 wide and moves the pen by `advance`.
ui::Font font_of(std::uint32_t texture, float advance) {
    ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

std::vector<Sprite> with_texture(const std::vector<Sprite>& sprites, std::uint32_t texture) {
    std::vector<Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found),
                         [&](const Sprite& sprite) { return sprite.texture == texture; });
    return found;
}

bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, x, y);
    return !std::ranges::search(sprites, line).empty();
}

// Invented sizes, by `ItemFrame::Piece`. The texture of a piece has its number.
ItemFrame collectors_frame() {
    ItemFrame frame;
    frame.pieces = {{{0, 60, 30}, {1, 100, 16}, {2, 20, 18}, {3, 12, 40}, {4, 14, 20},
                     {5, 16, 39}, {6, 22, 24},  {7, 70, 10}, {8, 140, 21}, {9, 130, 21}}};
    frame.white = {white, 1, 1};
    frame.text_font = font_of(text_font, 6.0F);
    frame.cost_font = font_of(cost_font, 5.0F);
    frame.cost_word = "TO RAISE";
    return frame;
}

std::vector<Sprite> collectors_sprites(const std::vector<FrameLine>& lines, float x, float y, int cost = 0,
                                       float width = 800.0F, float height = 600.0F) {
    std::vector<Sprite> sprites;
    collectors_frame().add(sprites, lines, x, y, width, height, cost);
    return sprites;
}

// The whole of a piece or its first `width` and `height` texels, with its upper left corner at `x`, `y`.
Sprite piece(ItemFrame::Piece number, float width, float height, float x, float y) {
    return {static_cast<std::uint32_t>(number), {0, 0, width, height}, {x, y, width, height}};
}

// The black behind the text is from 4, 4 of the frame, and 24 wider and higher than it.
Rect collectors_area(const std::vector<Sprite>& sprites) {
    const auto black = with_texture(sprites, white);
    REQUIRE(black.size() == 1);
    CHECK(black.front().colour == ui::Colour{0.0F, 0.0F, 0.0F, 1.0F});
    const auto& area = black.front().target;
    return {area.x - 4, area.y - 4, area.width - 24, area.height - 24};
}

const std::vector<FrameLine> three_lines{{"A LAMP"}, {"LEVEL: 12"}, {"ODD"}};

} // namespace

TEST_CASE("the frame of the Collector's Edition is as wide as its longest line, 148 at the least, and 8 more") {
    CHECK(collectors_area(collectors_sprites(three_lines, 100, 50)) == Rect{100, 50, 156, 34});
    // One line has the height of two.
    CHECK(collectors_area(collectors_sprites({{"A LAMP"}}, 100, 50)) == Rect{100, 50, 156, 18});
    // 30 characters of 6.
    const std::string thirty(30, 'M');
    CHECK(collectors_area(collectors_sprites({{thirty}, {"A"}}, 100, 50)) == Rect{100, 50, 188, 18});
    // The longest first part and the longest second part, of two lines: 20 and 15 characters.
    CHECK(collectors_area(collectors_sprites(
              {{"A"}, {"AAAAAAAAAAAAAAAAAAAA:1"}, {"A:12345678901234"}}, 100, 50)) == Rect{100, 50, 218, 34});
    CHECK(collectors_sprites({}, 100, 50).empty());
}

TEST_CASE("the frame of the Collector's Edition stays on the screen") {
    const auto area_at = [](float x, float y, float width = 800.0F) {
        return collectors_area(collectors_sprites(three_lines, x, y, 0, width));
    };
    // 32 left of the place of the right edge.
    CHECK(area_at(-500, 50) == Rect{312, 50, 156, 34});
    CHECK(area_at(-100, 50).x == 8.0F);
    CHECK(area_at(0, 50).x == 8.0F);
    CHECK(area_at(700, 50).x == 800.0F - 156.0F - 36.0F);
    CHECK(area_at(700, 50, 1000).x == 700.0F);
    // Five rows of 16 for three lines.
    CHECK(area_at(100, 520).y == 520.0F);
    CHECK(area_at(100, 590).y == 520.0F);
    CHECK(area_at(100, 0).y == 9.0F);
}

TEST_CASE("the pieces of the frame of the Collector's Edition meet around the text") {
    const auto sprites = collectors_sprites(three_lines, 100, 50);
    // The frame is 156 by 34.
    const std::vector<Sprite> pieces{
        piece(ItemFrame::UpperLeft, 60, 30, 92, 41),
        // 139 across.
        piece(ItemFrame::Top, 100, 16, 133, 50),
        piece(ItemFrame::Top, 39, 16, 233, 50),
        piece(ItemFrame::UpperRight, 20, 18, 272, 50),
        // 34 down, with its right edge at 292.
        piece(ItemFrame::Right, 12, 34, 280, 68),
        piece(ItemFrame::LowerRight, 14, 20, 278, 102),
        // 28 down.
        piece(ItemFrame::Left, 16, 28, 99, 72),
        piece(ItemFrame::LowerLeft, 22, 24, 100, 100),
        // Its lower edge is at 124.
        piece(ItemFrame::Bottom, 70, 10, 122, 114),
        piece(ItemFrame::Bottom, 70, 10, 192, 114),
        piece(ItemFrame::Bottom, 16, 10, 262, 114),
        piece(ItemFrame::TitlePlate, 140, 21, 124, 42),
    };
    REQUIRE(sprites.size() > pieces.size());
    CHECK(sprites.front().texture == white);
    CHECK(std::vector(sprites.begin() + 1, sprites.begin() + 1 + std::ssize(pieces)) == pieces);

    SUBCASE("a tall one repeats those of its sides, the left one without its last 9 rows") {
        const auto tall = collectors_sprites(std::vector<FrameLine>(6, {"A"}), 100, 50);
        // 82 down, by 40 each, and 76 down, by 30 each.
        CHECK(with_texture(tall, ItemFrame::Right) ==
              std::vector{piece(ItemFrame::Right, 12, 40, 280, 68), piece(ItemFrame::Right, 12, 40, 280, 108),
                          piece(ItemFrame::Right, 12, 2, 280, 148)});
        CHECK(with_texture(tall, ItemFrame::Left) ==
              std::vector{piece(ItemFrame::Left, 16, 30, 99, 72), piece(ItemFrame::Left, 16, 30, 99, 102),
                          piece(ItemFrame::Left, 16, 16, 99, 132)});
    }
    SUBCASE("a pixel of the layout is as many of the screen as it is higher than 600") {
        const auto large = collectors_sprites(three_lines, 100, 50, 0, 1600.0F, 1200.0F);
        CHECK(large[1] == Sprite{ItemFrame::UpperLeft, {0, 0, 60, 30}, {184, 82, 120, 60}, Filter::Nearest});
        CHECK(collectors_sprites(three_lines, 100, 50, 0, 1200.0F, 900.0F)[1].filter == Filter::Linear);
    }
}

TEST_CASE("the frame of the Collector's Edition centres its lines, and sets those with a colon by it") {
    const auto made = collectors_frame();
    // The middle of the frame is at 100 + 16 + 78.
    const auto sprites = collectors_sprites({{"A LAMP"}, {"LEVEL: 12"}, {"ODD"}, {""}, {"AT: 3"}}, 100, 50);
    CHECK(shows(sprites, made.text_font, "A LAMP", 194 - 18, 47));
    CHECK(shows(sprites, made.text_font, "LEVEL: 12", 116, 72));
    CHECK(shows(sprites, made.text_font, "ODD", 194 - 9, 88));
    // Its colon is under that of the other, and the empty line has its row.
    CHECK(shows(sprites, made.text_font, "AT: 3", 116 + 18, 120));

    SUBCASE("a long title has a wider plate, of its left part and its right part") {
        // 21 characters, 126 wide: 8 more than the room of the plate.
        const std::string title(21, 'M');
        const auto wide = collectors_sprites({{title}, {"A"}}, 100, 50);
        CHECK(with_texture(wide, ItemFrame::TitlePlate) ==
              std::vector{Sprite{ItemFrame::TitlePlate, {0, 0, 74, 21}, {120, 42, 74, 21}},
                          Sprite{ItemFrame::TitlePlate, {66, 0, 74, 21}, {194, 42, 74, 21}}});
        CHECK(shows(wide, made.text_font, title, 194 - 63, 47));
    }
}

TEST_CASE("the frame of the Collector's Edition can go around another text, with black that the game shows through") {
    std::vector<Sprite> sprites;
    collectors_frame().add_frame({sprites, {800.0F, 600.0F}}, {136, 64, 496, 100}, "LOG", 0.5F);
    CHECK(sprites.front() == Sprite{white, {0, 0, 1, 1}, {140, 68, 520, 124}, Filter::Nearest, {0, 0, 0, 0.5F}});
    CHECK(shows(sprites, font_of(text_font, 6.0F), "LOG", 391, 61));
}

TEST_CASE("the frame of the Collector's Edition has a bar under it for what raising costs") {
    const auto made = collectors_frame();
    CHECK(with_texture(collectors_sprites(three_lines, 100, 50), ItemFrame::CostBar).empty());
    const auto sprites = collectors_sprites(three_lines, 100, 50, 1250);
    CHECK(with_texture(sprites, ItemFrame::CostBar) == std::vector{piece(ItemFrame::CostBar, 130, 21, 129, 104)});
    CHECK(shows(sprites, made.cost_font, "TO RAISE", 137, 109));
    CHECK(shows(sprites, made.text_font, "1250", 129 + 102 - 12, 109));
}

namespace {

constexpr std::uint32_t steam_art = 50;

// The font of a style has the texture 60 and the number of the style, and the first moves the pen by 7.
SteamItemFrame steam_frame() {
    SteamItemFrame frame;
    frame.texture = {steam_art, 256, 256};
    frame.white = {white, 1, 1};
    for (std::size_t style = 0; style < frame.fonts.size(); ++style) {
        frame.fonts[style] = font_of(60 + static_cast<std::uint32_t>(style), style == 0 ? 7.0F : 6.0F);
    }
    return frame;
}

std::vector<Sprite> steam_sprites(const std::vector<FrameLine>& lines, float x, float y, float width = 1280.0F,
                                  float height = 1024.0F) {
    std::vector<Sprite> sprites;
    steam_frame().add(sprites, lines, x, y, width, height);
    return sprites;
}

Sprite steam_piece(const Rect& source, float x, float y) {
    return {steam_art, source, {x, y, source.width, source.height}, Filter::Linear};
}

// The first black rectangle is 20 narrower and 10 lower than the frame, from 10 across.
Rect steam_area(const std::vector<Sprite>& sprites) {
    REQUIRE(!sprites.empty());
    CHECK(sprites.front().texture == white);
    CHECK(sprites.front().colour == ui::Colour{0.0F, 0.0F, 0.0F, 204.0F / 255.0F});
    const auto& area = sprites.front().target;
    return {area.x - 10, area.y, area.width + 20, area.height + 10};
}

} // namespace

TEST_CASE("the frame of the Steam version is 42 wider than its longest line, and stays 8 inside the layout") {
    // The title is 6 characters of 7, the second line 9 of 6.
    CHECK(steam_area(steam_sprites(three_lines, 100, 50)) == Rect{100, 50, 96, 92});
    CHECK(steam_area(steam_sprites({{"A LAMP", FrameLine::Title}}, 100, 50)) == Rect{100, 50, 84, 60});
    CHECK(steam_sprites({}, 100, 50).empty());

    // A negative place is that of the right or the lower edge.
    CHECK(steam_area(steam_sprites(three_lines, -300, -400)) == Rect{204, 308, 96, 92});
    CHECK(steam_area(steam_sprites(three_lines, -50, -50)) == Rect{8, 8, 96, 92});
    CHECK(steam_area(steam_sprites(three_lines, 0, 0)) == Rect{8, 8, 96, 92});
    CHECK(steam_area(steam_sprites(three_lines, 1270, 1020)) == Rect{1176, 924, 96, 92});
}

TEST_CASE("the pieces of the frame of the Steam version meet around the text") {
    // 294 wide and 284 high.
    std::vector<FrameLine> lines(15, {"A"});
    const std::string longest(42, 'M');
    lines[1].text = longest;
    const auto sprites = steam_sprites(lines, 100, 50);
    REQUIRE(steam_area(sprites) == Rect{100, 50, 294, 284});
    const auto black = with_texture(sprites, white);
    REQUIRE(black.size() == 3);
    CHECK(black[1].target == Rect{100, 60, 10, 254});
    CHECK(black[2].target == Rect{384, 60, 10, 254});
    CHECK(with_texture(sprites, steam_art) ==
          std::vector{
              steam_piece({15, 9, 13, 14}, 97, 46),
              steam_piece({41, 9, 13, 14}, 384, 46),
              steam_piece({15, 25, 13, 14}, 97, 314),
              steam_piece({41, 25, 13, 14}, 384, 314),
              // The upper and the lower edge, 274 across, by 208 each.
              steam_piece({2, 2, 208, 5}, 110, 46),
              steam_piece({2, 2, 208, 5}, 110, 323),
              steam_piece({2, 2, 66, 5}, 318, 46),
              steam_piece({2, 2, 66, 5}, 318, 323),
              // The left and the right one, 254 down.
              steam_piece({2, 9, 5, 208}, 97, 60),
              steam_piece({9, 9, 5, 208}, 392, 60),
              steam_piece({2, 9, 5, 46}, 97, 268),
              steam_piece({9, 9, 5, 46}, 392, 268),
              // The ornament of the lower edge, by 114 each, and those of the lower corners.
              steam_piece({34, 126, 114, 11}, 110, 321),
              steam_piece({34, 126, 114, 11}, 224, 321),
              steam_piece({34, 126, 46, 11}, 338, 321),
              steam_piece({22, 151, 67, 66}, 91, 266),
              steam_piece({96, 151, 68, 66}, 336, 266),
          });

    SUBCASE("on a wider screen the layout is the area of 4:3 in its middle, and each side is rounded by itself") {
        // A pixel of the layout is 1.125 pixels wide and 1.0546875 high, and the area starts 240 pixels in.
        const auto wide = with_texture(steam_sprites(lines, 100, 50, 1920.0F, 1080.0F), steam_art);
        CHECK(wide.front() == Sprite{steam_art, {15, 9, 13, 14}, {349, 49, 15, 15}, Filter::Linear});
    }
}

TEST_CASE("the frame of the Steam version has each line in the font of its style, with a capital for each word") {
    const auto made = steam_frame();
    const auto sprites = steam_sprites({{"lamp of DAWN", FrameLine::BlueTitle},
                                        {"USE: LIGHT", FrameLine::Gold},
                                        {""},
                                        {"a text OF skill", FrameLine::Plain, true},
                                        {"SKILL", FrameLine::Red}},
                                       100, 50);
    CHECK(shows(sprites, made.fonts[FrameLine::BlueTitle], "Lamp Of Dawn", 113, 75));
    CHECK(shows(sprites, made.fonts[FrameLine::Gold], "Use: Light", 113, 99));
    CHECK(shows(sprites, made.fonts[FrameLine::Plain], "a text OF skill", 113, 131));
    CHECK(shows(sprites, made.fonts[FrameLine::Red], "Skill", 113, 147));
}
