#include <doctest/doctest.h>

#include "engine/ui/load_screen.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::LoadScreen;
using ui::Rect;
using ui::Sprite;
using On = LoadScreen::Press::On;
using Press = LoadScreen::Press;

namespace {

constexpr std::uint32_t white = 2;

// Invented words.
LoadScreen made_screen() {
    return {.backdrop = {1, 800, 600},
            .white = {white, 1, 1},
            .buttons = {{{10, 93, 23}, {11, 93, 23}}},
            .title_font = font_of(3, 9),
            .label_font = font_of(4, 6),
            .word_font = font_of(5, 7),
            .text_font = font_of(6, 5),
            .words = {"FETCH", "AWAY"},
            .lines = {"OLD DAYS", "POINT", "AND FETCH"}};
}

std::vector<Sprite> sprites_of(const LoadScreen::State& state) {
    std::vector<Sprite> sprites;
    made_screen().add(sprites, state, 800, 600);
    return sprites;
}

} // namespace

TEST_CASE("the load screen of the Collector's Edition has pages of ten saved games over its backdrop, each with its "
          "hero, and two buttons") {
    const auto made = made_screen();
    CHECK(LoadScreen::pages_of(0) == 1);
    CHECK(LoadScreen::pages_of(10) == 1);
    CHECK(LoadScreen::pages_of(21) == 3);

    LoadScreen::State state{.page_count = 3};
    state.games.slots[6] = {.name = "By the Well", .date = "May  3", .hero = "Ada of 4", .picture = {7, 64, 64}};
    auto sprites = sprites_of(state);
    REQUIRE(sprites.size() > 2);
    CHECK(sprites[1] == whole(made.backdrop, 0, 0));
    CHECK(with_texture(sprites, 10) == std::vector{whole(made.buttons[0], 357, 302)});
    CHECK(with_texture(sprites, 11) == std::vector{whole(made.buttons[1], 357, 332)});
    CHECK(shows(sprites, made.word_font, "AWAY", 403 - 14, 337));
    CHECK(shows(sprites, made.title_font, "OLD DAYS", 405 - 36, 531));
    CHECK(shows(sprites, made.label_font, "POINT", 405 - 15, 557));
    CHECK(shows(sprites, made.label_font, "AND FETCH", 405 - 27, 569));
    CHECK(shows(sprites, made.label_font, "1 / 3", 405 - 15, 581));
    CHECK(shows(sprites, made.text_font, "By the Well", 600, 225));
    CHECK(shows(sprites, made.text_font, "May  3", 600, 241));
    CHECK(shows(sprites, made.text_font, "Ada of 4", 600, 257));
    CHECK(with_texture(sprites, 7).front().target == Rect{518, 218, 64, 64});
    // The screen, the squares of the nine empty slots and the edge of the chosen one.
    CHECK(with_texture(sprites, white).size() == 1 + 9 + 4);

    CHECK(!state.turn(-1));
    CHECK(state.turn(1));
    CHECK(shows(sprites_of(state), made.label_font, "2 / 3", 405 - 15, 581));
    CHECK(state.turn(5));
    CHECK(state.page == 2);
    CHECK(!state.turn(1));
    sprites = sprites_of({});
    CHECK(!shows(sprites, made.label_font, "1 / 1", 405 - 15, 581));

    CHECK(LoadScreen::pressed(357, 302, 800, 600) == Press{On::Load});
    CHECK(LoadScreen::pressed(449, 354, 800, 600) == Press{On::MainMenu});
    CHECK(LoadScreen::pressed(400, 372, 800, 600) == std::nullopt);
    CHECK(LoadScreen::pressed(19, 140, 800, 600) == Press{On::Slot, 0});
    CHECK(LoadScreen::pressed(782, 513, 800, 600) == Press{On::Slot, 9});
    // On a wide screen the whole is in the middle.
    CHECK(LoadScreen::pressed(240 + 1.8F * 20, 1.8F * 150, 1920, 1080) == Press{On::Slot, 0});
    CHECK(LoadScreen::pressed(1.8F * 20, 1.8F * 150, 1920, 1080) == std::nullopt);
}
