#include <doctest/doctest.h>

#include "engine/ui/text_page.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Sprite;
using ui::TextPage;

namespace {

constexpr std::uint32_t cross = 1;
constexpr std::uint32_t lit_cross = 2;

// Invented sizes. In the giver's font 48 letters are as wide as the log, and in the other 48 as wide as an item.
TextPage made_page() {
    return {.cross = {cross, 31.0F, 27.0F},
            .lit_cross = {lit_cross, 31.0F, 27.0F},
            .giver_font = font_of(3, 10.0F),
            .text_font = font_of(4, 8.0F)};
}

ui::ItemFrame made_frame() {
    ui::ItemFrame frame;
    for (std::size_t piece = 0; piece < frame.pieces.size(); ++piece) {
        frame.pieces[piece] = {static_cast<std::uint32_t>(10 + piece), 20.0F, 20.0F};
    }
    frame.white = {5, 1.0F, 1.0F};
    frame.text_font = font_of(3, 10.0F);
    return frame;
}

std::vector<Sprite> sprites_of(const TextPage::State& state, float pointer_x = 0, float pointer_y = 0) {
    std::vector<Sprite> sprites;
    made_page().add(sprites, state, made_frame(), pointer_x, pointer_y, 800.0F, 600.0F);
    return sprites;
}

ui::Rect black_of(const std::vector<Sprite>& sprites) {
    const auto black = with_texture(sprites, 5);
    REQUIRE(black.size() == 1);
    return black.front().target;
}

} // namespace

TEST_CASE("the quest log of the Collector's Edition has who gave a quest in another font than what to do") {
    const auto page = made_page();
    const std::vector<std::string> texts{"%LOG%", "@THE SMITH: Find his hammer", "A MEMBER", "@%NOTHING%"};
    const TextPage::State log{.texts = texts};
    const auto sprites = sprites_of(log);

    CHECK(shows(sprites, page.giver_font, "LOG", 400 - 15, 61));
    CHECK(shows(sprites, page.giver_font, "THE SMITH:", 160, 88));
    CHECK(shows(sprites, page.text_font, " Find his hammer", 260, 88));
    CHECK(shows(sprites, page.text_font, "A MEMBER", 160, 103));
    CHECK(shows(sprites, page.text_font, "NOTHING", 400 - 28, 126));
    // Of four lines, two with room above them: 64 + 4 down, and the height of the frame, 64, with 24 more.
    CHECK(black_of(sprites) == ui::Rect{136 + 4, 68, 496 + 24, 64 + 24});
    CHECK(with_texture(sprites, 5).front().colour == ui::Colour{0, 0, 0, 128.0F / 255.0F});

    CHECK(with_texture(sprites, cross) == std::vector{whole(page.cross, 625, 125)});
    CHECK(with_texture(sprites, lit_cross).empty());
    CHECK(with_texture(sprites_of(log, 625, 125), lit_cross) == std::vector{whole(page.lit_cross, 625, 125)});
    CHECK(page.is_on_the_cross(log, 655, 151, 800, 600));
    CHECK(!page.is_on_the_cross(log, 656, 151, 800, 600));
    CHECK(!page.is_on_the_cross(log, 655, 124, 800, 600));
    // On a screen twice as large, which is wider than 4:3.
    CHECK(page.is_on_the_cross(log, 2 * (625 + 100), 2 * 125, 2000, 1200));
}

TEST_CASE("the text of an item has its paragraphs a whole line apart, on opaque black") {
    const auto page = made_page();
    const std::vector<std::string> texts{"%ORDERS%@To: all]Go home@Now"};
    const TextPage::State item{.texts = texts, .of_item = true};
    const auto sprites = sprites_of(item);
    CHECK(shows(sprites, page.giver_font, "ORDERS", 400 - 30, 61));
    CHECK(shows(sprites, page.text_font, "To: all", 208, 95));
    CHECK(shows(sprites, page.text_font, "Go home", 208, 110));
    CHECK(shows(sprites, page.text_font, "Now", 208, 140));
    CHECK(with_texture(sprites, 5).front().colour == ui::Colour{0, 0, 0, 1});
    CHECK(with_texture(sprites, cross) == std::vector{whole(page.cross, 577, 139)});
    CHECK(page.max_scroll(item) == 0);
}

TEST_CASE("a quest log of more than 28 lines or longer than the screen scrolls in a frame that stays") {
    const auto page = made_page();
    std::vector<std::string> texts{"%LOG%"};
    for (char name = 'a'; name <= 'z'; ++name) {
        texts.push_back(std::string("@") + name + "]" + name);
    }
    // 13 quests of two lines, each 38 high, leave too little of the screen for another line.
    const auto top = sprites_of({.texts = texts});
    CHECK(shows(top, page.text_font, "a", 160, 88));
    CHECK(shows(top, page.text_font, "m", 160, 80 + 13 * 38 - 15));
    CHECK(with_texture(top, 4).size() == 26);

    const TextPage::State end{.texts = texts, .scrolled = page.max_scroll({.texts = texts})};
    CHECK(end.scrolled == 26);
    const auto lower = sprites_of(end);
    CHECK(shows(lower, page.text_font, "n", 160, 88));
    CHECK(shows(lower, page.text_font, "z", 160, 80 + 13 * 38 - 15));
    CHECK(black_of(lower) == black_of(top));
    CHECK(with_texture(lower, cross) == with_texture(top, cross));

    texts = {"%LOG%"};
    texts.resize(41, "x");
    CHECK(with_texture(sprites_of({.texts = texts}), 4).size() == 27);
    CHECK(page.max_scroll({.texts = texts}) == 13);
}
