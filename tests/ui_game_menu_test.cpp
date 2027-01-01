#include <doctest/doctest.h>

#include "engine/ui/game_menu.h"
#include "ui_sprites.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::GameMenu;
using ui::Rect;
using ui::Sprite;
using On = GameMenu::Press::On;
using Press = GameMenu::Press;

namespace {

constexpr std::uint32_t white = 4;
constexpr ui::Texture picture{7, 64, 64};
constexpr ui::Colour half_black{0, 0, 0, 128.0F / 255.0F};
constexpr ui::Colour black{0, 0, 0, 1};

// Invented words. The sizes are those of the game, by which the menu finds what is pressed.
GameMenu made_menu() {
    return {.buttons = {{{1, 93, 23}, {2, 93, 23}, {3, 93, 23}}},
            .white = {white, 1, 1},
            .word_font = font_of(5, 7),
            .text_font = font_of(6, 6),
            .words = {"KEEP", "GO ON", "STOP"}};
}

std::vector<Sprite> sprites_of(const GameMenu::State& state, float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    made_menu().add(sprites, state, width, height);
    return sprites;
}

Sprite filled(const Rect& place, const ui::Colour& colour) {
    return {white, {0, 0, 1, 1}, place, ui::Filter::Nearest, colour};
}

std::vector<Sprite> outline_at(float x, float y) {
    const ui::Colour colour{1, 1, 1, 1};
    return {filled({x, y, 266, 1}, colour), filled({x, y + 65, 266, 1}, colour), filled({x, y, 1, 66}, colour),
            filled({x + 265, y, 1, 66}, colour)};
}

bool has(const std::vector<Sprite>& sprites, const Sprite& sprite) {
    return std::ranges::find(sprites, sprite) != sprites.end();
}

} // namespace

TEST_CASE("the menu of the Collector's Edition has three buttons in the middle, with their words") {
    const auto made = made_menu();
    const auto sprites = sprites_of({});
    CHECK(has(sprites, whole(made.buttons[0], 357, 302)));
    CHECK(has(sprites, whole(made.buttons[1], 357, 332)));
    CHECK(has(sprites, whole(made.buttons[2], 357, 362)));
    CHECK(shows(sprites, made.word_font, "KEEP", 403 - 14, 307));
    CHECK(shows(sprites, made.word_font, "GO ON", 403 - 17, 337));
    CHECK(shows(sprites, made.word_font, "STOP", 403 - 14, 367));
}

TEST_CASE("the menu of the Collector's Edition has five slots at each side, with the saved games") {
    const auto made = made_menu();
    GameMenu::State state{.chosen = 7};
    state.slots[1] = {.name = "By the Well", .date = "May  3", .picture = picture};
    state.slots[9] = {.name = "Lost", .date = "June 12", .picture = {picture.number, 128, 128}};
    const auto sprites = sprites_of(state);

    for (std::size_t slot = 0; slot < GameMenu::slot_count; ++slot) {
        CAPTURE(slot);
        const float x = slot < 5 ? 19 : 517;
        const float y = 140.0F + 77.0F * static_cast<float>(slot % 5);
        CHECK(has(sprites, filled({x + 77, y, 189, 66}, half_black)));
        // An empty slot is black where another has its picture.
        CHECK(has(sprites, filled({x + 1, y + 1, 64, 64}, black)) == !state.slots[slot]);
        CHECK(!std::ranges::search(sprites, outline_at(x, y)).empty() == (slot == state.chosen));
    }
    CHECK(shows(sprites, made.text_font, "By the Well", 102, 225));
    CHECK(shows(sprites, made.text_font, "May  3", 102, 241));
    CHECK(shows(sprites, made.text_font, "Lost", 600, 456));
    CHECK(shows(sprites, made.text_font, "June 12", 600, 472));
    const auto pictures = with_texture(sprites, picture.number);
    REQUIRE(pictures.size() == 2);
    CHECK(pictures[0].source == Rect{0, 0, 64, 64});
    CHECK(pictures[0].target == Rect{20, 218, 64, 64});
    CHECK(pictures[1].source == Rect{0, 0, 128, 128});
    CHECK(pictures[1].target == Rect{518, 449, 64, 64});
}

TEST_CASE("a saved game without a picture is black in its place in the menu of the Collector's Edition") {
    GameMenu::State state;
    state.slots[0] = {.name = "By the Well", .date = "May  3"};
    const auto sprites = sprites_of(state);
    CHECK(has(sprites, filled({20, 141, 64, 64}, black)));
    CHECK(shows(sprites, made_menu().text_font, "By the Well", 102, 148));
}

TEST_CASE("the menu of the Collector's Edition keeps its places about the middle of a wide screen") {
    // 1066 pixels of the layout, whose half is 533, at 1.8 pixels of the screen each.
    const auto sprites = sprites_of({.chosen = 5}, 1920, 1080);
    const auto check = [](const Rect& place, float x, float y, float width, float height) {
        CHECK(place.x == doctest::Approx(x * 1.8F));
        CHECK(place.y == doctest::Approx(y * 1.8F));
        CHECK(place.width == doctest::Approx(width * 1.8F));
        CHECK(place.height == doctest::Approx(height * 1.8F));
    };
    check(with_texture(sprites, 3).front().target, 490, 362, 93, 23);
    const auto fills = with_texture(sprites, white);
    check(fills.front().target, 152 + 77, 140, 189, 66);
    check(fills.back().target, 650 + 1, 448 + 1, 64, 64);
}

TEST_CASE("a press in the menu of the Collector's Edition is on a button or on a slot") {
    const auto made = made_menu();
    const auto pressed = [&](float x, float y) { return made.pressed(x, y, 800, 600); };
    CHECK(pressed(357, 302) == Press{On::Save});
    CHECK(pressed(449, 324) == Press{On::Save});
    CHECK(pressed(356, 302) == std::nullopt);
    CHECK(pressed(357, 301) == std::nullopt);
    CHECK(pressed(450, 324) == std::nullopt);
    CHECK(pressed(449, 325) == std::nullopt);
    CHECK(pressed(357, 332) == Press{On::Resume});
    CHECK(pressed(449, 384) == Press{On::Quit});

    CHECK(pressed(19, 140) == Press{On::Slot, 0});
    CHECK(pressed(284, 205) == Press{On::Slot, 0});
    CHECK(pressed(18, 140) == std::nullopt);
    CHECK(pressed(19, 139) == std::nullopt);
    CHECK(pressed(285, 205) == std::nullopt);
    CHECK(pressed(284, 206) == std::nullopt);
    CHECK(pressed(19, 513) == Press{On::Slot, 4});
    CHECK(pressed(517, 140) == Press{On::Slot, 5});
    CHECK(pressed(782, 513) == Press{On::Slot, 9});

    CHECK(made.pressed(651 * 1.8F, 150 * 1.8F, 1920, 1080) == Press{On::Slot, 5});
    CHECK(made.pressed(649 * 1.8F, 150 * 1.8F, 1920, 1080) == std::nullopt);
}
