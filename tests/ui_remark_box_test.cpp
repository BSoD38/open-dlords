#include <doctest/doctest.h>

#include "engine/ui/marked_text.h"
#include "engine/ui/remark_box.h"
#include "ui_sprites.h"

#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Rect;

namespace {

constexpr std::uint32_t white = 90;
constexpr std::uint32_t name_font = 91;
constexpr std::uint32_t text_font = 92;

} // namespace

TEST_CASE("a text breaks at the spaces, whatever else it has") {
    using Lines = std::vector<std::string_view>;
    const auto font = font_of(text_font, 8);
    CHECK(ui::wrapped(font, "All 100% of @home ]is", 80) == Lines{"All 100%", "of @home", "]is"});
    CHECK(ui::wrapped(font, "  a  ", 80) == Lines{"a"});
    CHECK(ui::wrapped(font, "Incomprehensible", 80) == Lines{"Incomprehe", "nsible"});
    CHECK(ui::wrapped(font, "", 80).empty());
}

TEST_CASE("the box of a remark is at the top middle of the screen, in the Collector's Edition with the name on it") {
    const ui::RemarkBox box{.text_font = font_of(text_font, 8)};
    ui::ItemFrame frame;
    frame.pieces = {{{0, 60, 30}, {1, 100, 16}, {2, 20, 18}, {3, 12, 40}, {4, 14, 20},
                     {5, 16, 39}, {6, 22, 24},  {7, 70, 10}, {8, 140, 21}, {9, 130, 21}}};
    frame.white = {white, 1, 1};
    frame.text_font = font_of(name_font, 6);
    const auto sprites_of = [&](std::string_view text) {
        std::vector<ui::Sprite> sprites;
        box.add(sprites, frame, "Town Guard", text, 800, 600);
        return sprites;
    };
    const auto black_of = [](const std::vector<ui::Sprite>& sprites) {
        const auto black = with_texture(sprites, white);
        REQUIRE(black.size() == 1);
        CHECK(black.front().colour == ui::Colour{0, 0, 0, 1});
        return black.front().target;
    };

    // The black is 24 wider and higher than the frame, and starts 4 inside it.
    const auto small = sprites_of("Halt!");
    CHECK(black_of(small) == Rect{400 - 90 - 16 + 4, 68, 204, 44});
    CHECK(shows(small, frame.text_font, "TOWN GUARD", 370, 61));
    CHECK(with_texture(small, ui::ItemFrame::TitlePlate) ==
          std::vector{whole(frame.pieces[ui::ItemFrame::TitlePlate], 330, 56)});
    CHECK(shows(small, box.text_font, "Halt!", 380, 86));

    // 61 letters fit on a line.
    std::string line(60, 'a');
    const auto large = sprites_of(line + ' ' + line + " b");
    CHECK(black_of(large) == Rect{400 - 256 - 16 + 4, 68, 536, 80});
    CHECK(shows(large, box.text_font, line, 160, 86));
    CHECK(shows(large, box.text_font, line, 160, 104));
    CHECK(shows(large, box.text_font, "b", 396, 122));

    std::string long_text;
    for (int i = 0; i < 7; ++i) {
        long_text += line + ' ';
    }
    CHECK(with_texture(sprites_of(long_text), text_font).size() == 5 * line.size());
    CHECK(sprites_of(" ").empty());
}

TEST_CASE("the box of a remark of Steam has the text alone") {
    const ui::SteamRemarkBox box{.text_font = font_of(text_font, 8)};
    ui::SteamItemFrame frame;
    frame.texture = {1, 256, 256};
    frame.white = {white, 1, 1};
    std::vector<ui::Sprite> sprites;
    // 53 letters fit on a line.
    const std::string line(50, 'a');
    box.add(sprites, frame, line + " Halt!", 1280, 1024);
    const auto black = with_texture(sprites, white);
    REQUIRE(!black.empty());
    CHECK(black.front().target == Rect{450, 120, 410, 62});
    CHECK(shows(sprites, box.text_font, line, 453, 145));
    CHECK(shows(sprites, box.text_font, "Halt!", 453, 163));

    sprites.clear();
    box.add(sprites, frame, "", 1280, 1024);
    CHECK(sprites.empty());
}
