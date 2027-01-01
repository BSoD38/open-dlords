#include <doctest/doctest.h>

#include "engine/ui/steam_game_menu.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamGameMenu;
using On = SteamGameMenu::Press::On;
using Press = SteamGameMenu::Press;
using State = SteamGameMenu::State;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t button_art = 2;
constexpr std::uint32_t backdrop = 3;

// Invented words.
SteamGameMenu made_menu() {
    return {.texture = {art, 1280, 1024},
            .button_texture = {button_art, 768, 512},
            .backdrop = {backdrop, 1280, 1024},
            .title_font = font_of(4, 11),
            .name_font = font_of(5, 5),
            .text_font = font_of(6, 6),
            .party_font = font_of(7, 7),
            .word_font = font_of(8, 8),
            .lit_word_font = font_of(9, 9),
            .titles = {"Keep It", "Fetch It"},
            .hints = {"Where To", "Which One"},
            .words = {"KEEP", "FETCH", "ON", "OFF", "BACK"}};
}

State with_rows(std::size_t count, std::size_t first = 0) {
    State state{.first = first};
    for (std::size_t i = 0; i < count; ++i) {
        const auto number = std::to_string(i);
        state.rows.push_back({"Well " + number, "Noon " + number, "Mira " + number});
    }
    return state;
}

std::vector<Sprite> sprites_of(const State& state, std::optional<Press> lit = std::nullopt, float width = 1280,
                               float height = 1024) {
    std::vector<Sprite> sprites;
    made_menu().add(sprites, state, lit, width, height);
    return sprites;
}

std::optional<Press> pressed(const State& state, float x, float y) {
    return SteamGameMenu::pressed(state, x, y, 1280, 1024);
}

Sprite piece(std::uint32_t texture, const Rect& source, float x, float y) {
    return {texture, source, {x, y, source.width, source.height}, Filter::Linear};
}

const Sprite panel = piece(art, {0, 0, 618, 574}, 331, 105);
const Sprite preview_frame = piece(art, {16, 672, 538, 180}, 347, 140);
constexpr Rect row_source{21, 933, 423, 56};
constexpr Rect chosen_source{16, 857, 538, 66};
Sprite thumb_at(float y) { return piece(art, {623, 132, 29, 22}, 904, y); }

} // namespace

TEST_CASE("Steam's menu in play has a title, four buttons and the button for the tag") {
    const auto made = made_menu();
    const auto sprites = sprites_of({});
    CHECK(with_texture(sprites, art) == std::vector{panel, preview_frame, thumb_at(163)});
    // Half of 77, and of 48.
    CHECK(shows(sprites, made.title_font, "Keep It", 615 - 38, 75));
    CHECK(shows(sprites, made.text_font, "Where To", 615 - 24, 101));
    CHECK(with_texture(sprites, button_art) ==
          std::vector{piece(button_art, {588, 6, 22, 21}, 829, 148), piece(button_art, {256, 43, 169, 52}, 531, 695),
                      piece(button_art, {256, 100, 169, 52}, 531, 745),
                      piece(button_art, {256, 156, 169, 52}, 531, 795),
                      piece(button_art, {256, 212, 169, 52}, 531, 845)});
    CHECK(shows(sprites, made.word_font, "KEEP", 615 - 16, 719));
    CHECK(shows(sprites, made.word_font, "FETCH", 615 - 20, 769));
    CHECK(shows(sprites, made.word_font, "ON", 615 - 8, 819));
    CHECK(shows(sprites, made.word_font, "OFF", 615 - 12, 869));

    const auto lit = sprites_of({}, Press{On::Load});
    CHECK(with_texture(lit, button_art)[2] == piece(button_art, {436, 100, 169, 52}, 531, 745));
    CHECK(shows(lit, made.lit_word_font, "FETCH", 615 - 22, 769));
    CHECK(!shows(lit, made.word_font, "FETCH", 615 - 20, 769));
}

TEST_CASE("Steam's screen that loads has a backdrop, and one button alone") {
    const auto made = made_menu();
    const auto sprites = sprites_of({.in_play = false});
    CHECK(sprites.front() == piece(backdrop, {0, 0, 1280, 1024}, 0, 0));
    CHECK(shows(sprites, made.title_font, "Fetch It", 615 - 44, 75));
    CHECK(shows(sprites, made.text_font, "Which One", 615 - 27, 101));
    CHECK(with_texture(sprites, button_art) == std::vector{piece(button_art, {256, 43, 169, 52}, 531, 695)});
    CHECK(shows(sprites, made.word_font, "BACK", 615 - 16, 719));
}

TEST_CASE("Steam's menu shows five rows from the first on, with a frame around the chosen one") {
    const auto made = made_menu();
    auto state = with_rows(9, 2);
    state.chosen = 3;
    const auto sprites = sprites_of(state);
    // The thumb is at two of its four steps: half of 439, without the half of a pixel.
    CHECK(with_texture(sprites, art) ==
          std::vector{panel, preview_frame, piece(art, row_source, 404, 343), piece(art, row_source, 404, 403),
                      piece(art, chosen_source, 347, 398), piece(art, row_source, 404, 463),
                      piece(art, row_source, 404, 523), piece(art, row_source, 404, 583), thumb_at(163 + 219)});
    CHECK(shows(sprites, made.name_font, "Well 2", 414, 357));
    CHECK(shows(sprites, made.text_font, "Noon 2", 414, 375));
    CHECK(shows(sprites, made.text_font, "Mira 2", 414, 391));
    CHECK(shows(sprites, made.name_font, "Well 6", 414, 597));
    CHECK(with_texture(sprites, 5).size() == 5 * 6);

    // A chosen row that does not show has no frame.
    state.chosen = 1;
    CHECK(with_texture(sprites_of(state), art).size() == 8);
    CHECK(with_texture(sprites_of(with_rows(2)), art).size() == 5);
}

TEST_CASE("the preview of Steam's menu is of the row under the pointer, or of the chosen one") {
    const auto made = made_menu();
    auto state = with_rows(9);
    CHECK(SteamGameMenu::previewed(state, std::nullopt) == std::nullopt);
    CHECK(SteamGameMenu::previewed(state, Press{On::Row, 2}) == 2);
    state.chosen = 7;
    CHECK(SteamGameMenu::previewed(state, std::nullopt) == 7);
    CHECK(SteamGameMenu::previewed(state, Press{On::Save}) == 7);
    CHECK(SteamGameMenu::previewed(state, Press{On::Row, 0}) == 0);

    state.preview = {
        .name = "Well", .time = "Noon", .place = "Mill", .party = {"Mira", "Odo"}, .picture = {{20, 64, 32}}};
    auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, 20) == std::vector{Sprite{20, {0, 0, 64, 32}, {398, 150, 200, 160}, Filter::Linear}});
    CHECK(shows(sprites, made.name_font, "Well", 621, 161));
    CHECK(shows(sprites, made.text_font, "Noon", 621, 179));
    CHECK(shows(sprites, made.text_font, "Mill", 621, 197));
    CHECK(shows(sprites, made.party_font, "Mira", 621, 222));
    CHECK(shows(sprites, made.party_font, "Odo", 621, 237));

    // That of a game that is not saved yet.
    state.chosen.reset();
    state.preview->picture.reset();
    sprites = sprites_of(state);
    CHECK(with_texture(sprites, 20).empty());
    CHECK(shows(sprites, made.party_font, "Odo", 621, 240));
}

TEST_CASE("the list of Steam's menu scrolls no further than its ends") {
    auto state = with_rows(7);
    state.scroll(-1);
    CHECK(state.first == 0);
    state.scroll(1);
    CHECK(state.first == 1);
    state.scroll(5);
    CHECK(state.first == 2);
    CHECK(with_texture(sprites_of(state), art).back() == thumb_at(602));
    state.scroll(-1);
    CHECK(state.first == 1);

    state.first = 2;
    state.rows.pop_back();
    state.scroll(0);
    CHECK(state.first == 1);
    state.rows.resize(3);
    state.scroll(0);
    CHECK(state.first == 0);
    state.scroll(1);
    CHECK(state.first == 0);
}

TEST_CASE("the thumb of Steam's menu follows the pointer while it is held, and the list follows the thumb") {
    auto state = with_rows(9);
    // Four steps of 109.75.
    state.hold_thumb(163 + 109, 1024);
    CHECK(state.first == 0);
    CHECK(with_texture(sprites_of(state), art).back() == thumb_at(272));
    state.hold_thumb(163 + 110, 1024);
    CHECK(state.first == 1);
    state.hold_thumb(50, 1024);
    CHECK(state.first == 0);
    CHECK(with_texture(sprites_of(state), art).back() == thumb_at(163));
    state.hold_thumb(1000, 1024);
    CHECK(state.first == 4);
    CHECK(with_texture(sprites_of(state), art).back() == thumb_at(602));
    // 273 in the layout.
    state.hold_thumb(288, 1080);
    CHECK(state.first == 1);
    CHECK(pressed(state, 600, 720) == std::nullopt);

    state.held_thumb.reset();
    CHECK(with_texture(sprites_of(state), art).back() == thumb_at(163 + 109));
    CHECK(pressed(state, 600, 720) == Press{On::Save});

    auto few = with_rows(3);
    few.hold_thumb(1000, 1024);
    CHECK(few.first == 0);
}

TEST_CASE("a press in Steam's menu is on a button, a row or the scroll bar") {
    auto state = with_rows(9, 2);
    CHECK(pressed(state, 829, 148) == Press{On::Tag});
    CHECK(pressed(state, 851, 148) == std::nullopt);

    CHECK(pressed(state, 398, 343) == Press{On::Row, 2});
    CHECK(pressed(state, 832, 398) == Press{On::Row, 2});
    CHECK(pressed(state, 833, 398) == std::nullopt);
    CHECK(pressed(state, 397, 343) == std::nullopt);
    CHECK(pressed(state, 600, 400) == std::nullopt);
    CHECK(pressed(state, 600, 583) == Press{On::Row, 6});
    CHECK(pressed(with_rows(2), 600, 463) == std::nullopt);

    // The thumb is at 382, and the way above and below it belongs to the arrows.
    CHECK(pressed(state, 909, 131) == Press{On::Up});
    CHECK(pressed(state, 909, 379) == Press{On::Up});
    CHECK(pressed(state, 909, 381) == std::nullopt);
    CHECK(pressed(state, 909, 382) == Press{On::Thumb});
    CHECK(pressed(state, 904, 403) == Press{On::Thumb});
    CHECK(pressed(state, 909, 402) == Press{On::Down});
    CHECK(pressed(state, 928, 651) == Press{On::Down});
    CHECK(pressed(state, 909, 652) == std::nullopt);

    CHECK(pressed(state, 531, 695) == Press{On::Save});
    // The buttons lie 2 pixels over each other, and the upper one has them.
    CHECK(pressed(state, 699, 746) == Press{On::Save});
    CHECK(pressed(state, 699, 747) == Press{On::Load});
    CHECK(pressed(state, 600, 800) == Press{On::Close});
    CHECK(pressed(state, 600, 896) == Press{On::Quit});
    CHECK(pressed(state, 700, 695) == std::nullopt);

    state.in_play = false;
    CHECK(pressed(state, 829, 148) == std::nullopt);
    CHECK(pressed(state, 531, 695) == Press{On::Close});
    CHECK(pressed(state, 600, 760) == std::nullopt);
    CHECK(pressed(state, 600, 343) == Press{On::Row, 2});
}

TEST_CASE("an arrow of Steam's menu is lit while the pointer is over it or over the way beside it") {
    CHECK(with_texture(sprites_of(with_rows(9, 2), Press{On::Up}), art)[7] ==
          piece(art, {629, 26, 20, 30}, 909, 131));
    CHECK(with_texture(sprites_of(with_rows(9, 2), Press{On::Down}), art)[7] ==
          piece(art, {629, 517, 20, 30}, 909, 622));
}

TEST_CASE("Steam's menu stays in the middle of a wide screen") {
    // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area of 4:3 starts 240 pixels in.
    const auto sprites = sprites_of(with_rows(1), std::nullopt, 1920, 1080);
    const auto pieces = with_texture(sprites, art);
    CHECK(pieces.front().target == Rect{612, 111, 695, 605});
    CHECK(pieces[2].target == Rect{695, 362, 476, 59});
    CHECK(SteamGameMenu::pressed(with_rows(1), 689, 363, 1920, 1080) == Press{On::Row, 0});
    CHECK(SteamGameMenu::pressed(with_rows(1), 687, 363, 1920, 1080) == std::nullopt);
}
