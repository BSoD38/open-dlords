#include <doctest/doctest.h>

#include "engine/ui/mouse_page.h"
#include "ui_sprites.h"

#include <array>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::MousePage;
using Spot = MousePage::Spot;
using Kind = Spot::Kind;

namespace {

constexpr float away = -1.0F;

// Invented words. The sizes are those of the game, by which the page finds what is pressed. On a screen of 800 by 600
// its corner is at 225, 190.
MousePage made_page() {
    return {.page = {1, 350, 221},
            .lit_cross = {2, 20, 20},
            .white = {3, 1, 1},
            .slider = {{4, 13, 22}, {5, 13, 22}, {6, 10, 10}},
            .text_font = font_of(13, 8),
            .lit_font = font_of(11, 7),
            .title = "MOUSE",
            .sensitivity_texts = {"TURN: %d", "LOOK: %d"},
            .lock_text = "HOLD: %s",
            .inversion_text = "FLIP: %s",
            .on = "YES",
            .off = "NO"};
}

MousePage::State made_state() { return {.sensitivity = {50, 25}, .y_inverted = true}; }

std::vector<ui::Sprite> sprites_of(const MousePage::State& state, float x = away, float y = away) {
    std::vector<ui::Sprite> sprites;
    made_page().add(sprites, state, x, y, 800, 600);
    return sprites;
}

std::optional<Spot> under(float x, float y) { return made_page().under(made_state(), x, y, 800, 600); }

} // namespace

TEST_CASE("the page of the mouse is in the middle of the screen with its values, over a half black rectangle") {
    const auto page = made_page();
    const auto sprites = sprites_of(made_state());
    REQUIRE(sprites.size() > 2);
    CHECK(sprites[0].target == ui::Rect{249, 255, 308, 146});
    CHECK(sprites[0].colour == ui::Colour{0, 0, 0, 128.0F / 255.0F});
    CHECK(sprites[1] == whole(page.page, 225, 190));
    CHECK(shows(sprites, page.text_font, "MOUSE", 380, 226));
    CHECK(shows(sprites, page.text_font, "TURN: 50", 281, 264));
    CHECK(shows(sprites, page.text_font, "LOOK: 25", 281, 307));
    CHECK(shows(sprites, page.text_font, "HOLD: NO", 267, 355));
    CHECK(shows(sprites, page.text_font, "FLIP: YES", 267, 372));
    const std::vector skulls{whole(page.slider.skull, 281 + 116, 283), whole(page.slider.skull, 281 + 58, 326)};
    CHECK(with_texture(sprites, page.slider.skull.number) == skulls);
    for (const auto unlit : {page.slider.left, page.slider.right, page.lit_cross}) {
        CHECK(with_texture(sprites, unlit.number).empty());
    }
    CHECK(with_texture(sprites, page.lit_font.texture).empty());
}

TEST_CASE("the page of the mouse finds what the pointer is on, and lights its line or its cross") {
    CHECK(under(267, 277) == Spot{Kind::Left, 0});
    CHECK(under(400, 285) == Spot{Kind::Skull, 0});
    CHECK(under(538, 298) == Spot{Kind::Right, 0});
    CHECK(under(270, 330) == Spot{Kind::Left, 1});
    CHECK(under(340, 330) == Spot{Kind::Skull, 1});
    CHECK(under(530, 330) == Spot{Kind::Right, 1});
    // As wide as the text, and 12 high.
    CHECK(under(330, 366) == Spot{Kind::Lock});
    CHECK(!under(331, 366));
    CHECK(!under(330, 367));
    CHECK(under(338, 372) == Spot{Kind::Inversion});
    CHECK(under(564, 231) == Spot{Kind::Cross});
    CHECK(!under(565, 231));
    CHECK(!under(450, 285));
    CHECK(made_page().under(made_state(), 800, 570, 1600, 1200) == Spot{Kind::Skull, 0});

    const auto page = made_page();
    CHECK(shows(sprites_of(made_state(), 530, 280), page.lit_font, "TURN: 50", 281, 264));
    CHECK(shows(sprites_of(made_state(), 340, 330), page.lit_font, "LOOK: 25", 281, 307));
    CHECK(shows(sprites_of(made_state(), 270, 356), page.lit_font, "HOLD: NO", 267, 355));
    CHECK(with_texture(sprites_of(made_state(), 550, 220), page.lit_cross.number) ==
          std::vector{whole(page.lit_cross, 541, 211)});
}

TEST_CASE("the page of the mouse changes its values by the arrows, the skulls and the two lines") {
    const auto page = made_page();
    auto state = made_state();
    state.press({Kind::Left, 0});
    state.press({Kind::Right, 1});
    CHECK(state.sensitivity == std::array{49, 26});
    const auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, page.slider.left.number) == std::vector{whole(page.slider.left, 266, 277)});
    CHECK(with_texture(sprites, page.slider.right.number) == std::vector{whole(page.slider.right, 526, 320)});
    state.advance(0.25F);
    CHECK(with_texture(sprites_of(state), page.slider.left.number).empty());
    state.press({Kind::Lock});
    state.press({Kind::Inversion});
    CHECK(state.y_locked);
    CHECK(!state.y_inverted);
    state.sensitivity = {0, 100};
    state.press({Kind::Left, 0});
    state.press({Kind::Right, 1});
    CHECK(state.sensitivity == std::array{0, 100});

    page.drag(state, 400, 800, 600);
    CHECK(state.sensitivity == std::array{0, 100});
    state.press({Kind::Skull, 0});
    page.drag(state, 281 + 117, 800, 600);
    CHECK(state.sensitivity == std::array{50, 100});
    // The line stays lit wherever the pointer is.
    CHECK(shows(sprites_of(state), page.lit_font, "TURN: 50", 281, 264));
    page.drag(state, 790, 800, 600);
    CHECK(state.sensitivity == std::array{100, 100});
    page.drag(state, 0, 800, 600);
    CHECK(state.sensitivity == std::array{0, 100});
}
