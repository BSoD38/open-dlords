#include <doctest/doctest.h>

#include "engine/ui/steam_moon_bridge_page.h"
#include "ui_sprites.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Rect;
using ui::Sprite;
using ui::SteamMoonBridgePage;
using Action = SteamMoonBridgePage::Action;
using Press = SteamMoonBridgePage::Press;
using State = SteamMoonBridgePage::State;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t highlight = 2;
constexpr float away = -1.0F;
// On a screen of 1,280 by 1,024 a pixel of the layout is a pixel of the screen, and the panel is here.
constexpr float left = 450.0F;
constexpr float top = 296.0F;
constexpr Rect picked_frame{411, 226, 56, 56};
constexpr Rect lit_square{90, 63, 50, 50};
constexpr Rect lit_button{621, 161, 112, 26};

// Invented words. The font of the title is texture 10, that of the name 11, of the words of the buttons 12, of a lit
// word 13 and of a refused word 14.
SteamMoonBridgePage made_page() {
    return {.texture = {art, 1024.0F, 512.0F},
            .highlight = {highlight, 256.0F, 128.0F},
            .title_font = font_of(10, 9.0F),
            .name_font = font_of(11, 8.0F),
            .word_font = font_of(12, 7.0F),
            .lit_word_font = font_of(13, 7.0F),
            .refused_word_font = font_of(14, 7.0F),
            .title = "MOON GATE",
            .button_words = {"Go", "Wipe", "Quit \xC3\xA9"}};
}

constexpr std::array<std::uint8_t, 2> two_picked{4, 0};
constexpr std::array<std::uint8_t, 3> three_picked{4, 0, 5};

// The player knows the runes of two bridges. By default the runes 4 and 0 are picked, in this order.
State made_state(std::span<const std::uint8_t> picked = two_picked) {
    State state{.listed = {"far SHORE", {2, 0, 5}}, .picked = picked};
    for (const std::size_t rune : {0U, 2U, 3U, 4U, 5U}) {
        state.known[rune] = true;
    }
    return state;
}

std::vector<Sprite> sprites_of(const State& state, float x = away, float y = away, float width = 1280.0F,
                               float height = 1024.0F) {
    std::vector<Sprite> sprites;
    made_page().add(sprites, state, x, y, width, height);
    return sprites;
}

std::optional<Press> pressed(float x, float y, const State& state = made_state()) {
    return SteamMoonBridgePage::pressed(state, x, y, 1280.0F, 1024.0F);
}

// A piece of the texture `from` with its top left corner at `x`, `y` of the panel.
Sprite piece(std::uint32_t from, const Rect& source, float x, float y) {
    return {from, source, {left + x, top + y, source.width, source.height}, ui::Filter::Linear};
}

// A rune of the row on violet, which a picked rune has, or of the row on black.
Sprite rune(std::uint8_t number, bool is_picked, float x, float y) {
    return piece(art, {412.0F + 40.0F * static_cast<float>(number), is_picked ? 28.0F : 68.0F, 38, 38}, x, y);
}

// Whether `sprites` has `text` in `font` on the line `y` of the panel, with its middle at `x`.
bool shows_centred(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x,
                   float y) {
    return shows(sprites, font, text, left + x - std::trunc(ui::width_of(font, text) / 2.0F), top + y);
}

bool has(const std::vector<Sprite>& sprites, const Sprite& wanted) {
    return std::ranges::find(sprites, wanted) != sprites.end();
}

} // namespace

TEST_CASE("Steam's page of the Moon Bridge is a panel in the middle of its layout with the listed bridge, the picked "
          "runes and the dial") {
    const auto page = made_page();
    const auto sprites = sprites_of(made_state());
    // The panel, the row of the listed bridge on black, each picked rune on violet in its frame, then the dial.
    CHECK(with_texture(sprites, art) ==
          std::vector{piece(art, {0, 0, 380, 433}, 0, 0), rune(2, false, 132, 82), rune(0, false, 171, 82),
                      rune(5, false, 210, 82), piece(art, picked_frame, 107, 179), rune(4, true, 115, 187),
                      piece(art, picked_frame, 161, 179), rune(0, true, 169, 187), rune(0, true, 51, 251),
                      rune(2, false, 159, 251), rune(3, false, 51, 305), rune(4, true, 105, 305),
                      rune(5, false, 159, 305)});
    // A picked rune of the dial has the square around it.
    CHECK(with_texture(sprites, highlight) ==
          std::vector{piece(highlight, lit_square, 45, 245), piece(highlight, lit_square, 99, 299)});

    // Each word of the title and of the name has a capital, and the words of the buttons are in capitals.
    CHECK(shows_centred(sprites, page.title_font, "Moon Gate", 184, 46));
    CHECK(shows_centred(sprites, page.name_font, "Far Shore", 188, 156));
    CHECK(shows_centred(sprites, page.refused_word_font, "GO", 278, 304));
    CHECK(shows_centred(sprites, page.word_font, "WIPE", 278, 330));
    CHECK(shows_centred(sprites, page.word_font, "QUIT \xC3\x89", 278, 356));
    // With three runes picked the first button is no longer refused.
    const auto ready = sprites_of(made_state(three_picked));
    CHECK(shows_centred(ready, page.word_font, "GO", 278, 304));
    CHECK(with_texture(ready, page.refused_word_font.texture).empty());

    // On a wider screen the layout is in the middle, and each side of a piece is rounded by itself.
    CHECK(sprites_of(made_state(), away, away, 1680.0F, 960.0F)[0] ==
          Sprite{art, {0, 0, 380, 433}, {650, 278, 380, 406}, ui::Filter::Linear});

    // A rune that the game does not have is left out, in the row of the listed bridge and in its frame.
    constexpr std::array<std::uint8_t, 1> strange{9};
    auto state = made_state(strange);
    state.listed.runes = {9, 0, 5};
    const auto left_out = with_texture(sprites_of(state), art);
    REQUIRE(left_out.size() == 9);
    CHECK(left_out[1] == rune(0, false, 171, 82));
    CHECK(left_out[3] == piece(art, picked_frame, 107, 179));
    CHECK(left_out[4] == rune(0, false, 51, 251));
}

TEST_CASE("Steam's page of the Moon Bridge says what a press is on, and lights it") {
    // A rune of the dial that is shown and not picked, over its 38 by 38.
    CHECK(pressed(501, 601) == Press{Action::Pick, 3});
    CHECK(pressed(538, 638) == Press{Action::Pick, 3});
    CHECK(pressed(609, 547) == Press{Action::Pick, 2});
    // Beside a rune, on a picked rune, and on one that the player does not know.
    CHECK(!pressed(539, 601));
    CHECK(!pressed(560, 610));
    CHECK(!pressed(560, 550));
    // With three runes picked a fourth one still answers, as in the game.
    CHECK(pressed(501, 601, made_state(three_picked)) == Press{Action::Pick, 3});

    CHECK(pressed(510, 430) == Press{Action::Previous});
    CHECK(pressed(553, 461) == Press{Action::Previous});
    CHECK(!pressed(554, 430));
    CHECK(pressed(723, 430) == Press{Action::Next});
    CHECK(pressed(766, 461) == Press{Action::Next});

    // The first button answers only with three runes picked.
    CHECK(!pressed(675, 584));
    CHECK(pressed(675, 584, made_state(three_picked)) == Press{Action::Activate});
    CHECK(pressed(675, 610) == Press{Action::Clear});
    CHECK(pressed(786, 635) == Press{Action::Clear});
    CHECK(pressed(700, 636) == Press{Action::Leave});
    CHECK(!pressed(700, 662));
    CHECK(pressed(774, 328) == Press{Action::Close});
    CHECK(pressed(790, 344) == Press{Action::Close});
    CHECK(!pressed(791, 328));
    CHECK(!pressed(100, 100));
    CHECK(SteamMoonBridgePage::pressed(made_state(), 701, 564, 1680.0F, 960.0F) == Press{Action::Pick, 3});

    // What would answer a press is lit: a rune by the square, an arrow, a button with its word, the cross.
    const auto page = made_page();
    CHECK(with_texture(sprites_of(made_state(), 510, 610), highlight) ==
          std::vector{piece(highlight, lit_square, 45, 245), piece(highlight, lit_square, 45, 299),
                      piece(highlight, lit_square, 99, 299)});
    CHECK(has(sprites_of(made_state(), 730, 440), piece(art, {273, 457, 44, 32}, 273, 134)));
    const auto on_clear = sprites_of(made_state(), 700, 620);
    CHECK(has(on_clear, piece(art, lit_button, 225, 314)));
    CHECK(shows_centred(on_clear, page.lit_word_font, "WIPE", 278, 330));
    CHECK(has(sprites_of(made_state(), 780, 335), piece(art, {411, 189, 17, 17}, 324, 32)));
    // The first button is not lit while it is refused.
    CHECK(sprites_of(made_state(), 700, 590) == sprites_of(made_state()));

    // Nothing answers during the wait, and nothing is lit.
    auto state = made_state(three_picked);
    state.is_departing = true;
    CHECK(!pressed(675, 584, state));
    CHECK(!pressed(780, 335, state));
    CHECK(sprites_of(state, 780, 335) == sprites_of(state));
}
