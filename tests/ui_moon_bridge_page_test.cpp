#include <doctest/doctest.h>

#include "engine/ui/moon_bridge_page.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::MoonBridgePage;
using Action = MoonBridgePage::Action;
using Press = MoonBridgePage::Press;

namespace {

constexpr float away = -1.0F;
constexpr std::uint32_t first_dark_rune = 10;
constexpr std::uint32_t first_lit_rune = 20;

// Invented words. The sizes are those of the game, by which the page finds its place and what is pressed. On a screen
// of 800 by 600 its corner is at 244, 179.
MoonBridgePage made_page() {
    MoonBridgePage page;
    page.frame = {1, 313, 242};
    page.lit_cross = {2, 20, 20};
    for (std::uint32_t rune = 0; rune < MoonBridgePage::rune_count; ++rune) {
        page.dark_runes[rune] = {first_dark_rune + rune, 35, 35};
        page.lit_runes[rune] = {first_lit_rune + rune, 35, 35};
    }
    page.text_font = font_of(30, 8);
    page.title = "Bridge";
    page.dial_caption = "Runes";
    return page;
}

// The player knows the runes of two bridges and has chosen rune 4.
MoonBridgePage::State made_state() {
    MoonBridgePage::State state{.here = {"Harbour", {4, 3, 0}}, .listed = {"Long name of a far bridge", {2, 0, 5}}};
    for (const auto rune : {0, 2, 3, 4, 5}) {
        state.known[static_cast<std::size_t>(rune)] = true;
    }
    state.picked[4] = true;
    return state;
}

std::vector<ui::Sprite> sprites_of(const MoonBridgePage::State& state, float x = away, float y = away,
                                   float screen_width = 800) {
    std::vector<ui::Sprite> sprites;
    made_page().add(sprites, state, x, y, screen_width, 600);
    return sprites;
}

std::optional<Press> pressed(float x, float y) { return made_page().pressed(made_state(), x, y, 800, 600); }

} // namespace

TEST_CASE("the page of the Moon Bridge is in the middle of the screen with the bridge here, the list and the dial") {
    const auto page = made_page();
    const auto sprites = sprites_of(made_state());
    REQUIRE(!sprites.empty());
    CHECK(sprites[0] == whole(page.frame, 244, 179));
    CHECK(shows(sprites, page.text_font, "BRIDGE", 378, 212));
    CHECK(shows(sprites, page.text_font, "RUNES", 300, 242));
    CHECK(shows(sprites, page.text_font, "Harbour", 438, 242));
    // Cut to the 12 characters that fit in 97 pixels, then in capitals.
    CHECK(shows(sprites, page.text_font, "LONG NAME OF", 418, 322));
    CHECK(with_texture(sprites, page.text_font.texture).size() == 6 + 5 + 7 + 12);

    // The row of the bridge here, that of the list, then the dial: always dark in the rows.
    CHECK(with_texture(sprites, first_dark_rune + 0) ==
          std::vector{whole(page.dark_runes[0], 489, 265), whole(page.dark_runes[0], 449, 345),
                      whole(page.dark_runes[0], 263, 265)});
    CHECK(with_texture(sprites, first_dark_rune + 2) ==
          std::vector{whole(page.dark_runes[2], 409, 345), whole(page.dark_runes[2], 343, 265)});
    CHECK(with_texture(sprites, first_dark_rune + 3) ==
          std::vector{whole(page.dark_runes[3], 449, 265), whole(page.dark_runes[3], 263, 305)});
    CHECK(with_texture(sprites, first_dark_rune + 5) ==
          std::vector{whole(page.dark_runes[5], 489, 345), whole(page.dark_runes[5], 343, 305)});
    CHECK(with_texture(sprites, first_dark_rune + 4) == std::vector{whole(page.dark_runes[4], 409, 265)});
    CHECK(with_texture(sprites, first_lit_rune + 4) == std::vector{whole(page.lit_runes[4], 303, 305)});
    for (const std::uint32_t unknown : {1U, 6U, 7U, 8U}) {
        CHECK(with_texture(sprites, first_dark_rune + unknown).empty());
        CHECK(with_texture(sprites, first_lit_rune + unknown).empty());
    }
    CHECK(with_texture(sprites, page.lit_cross.number).empty());

    CHECK(sprites_of(made_state(), away, away, 1000)[0] == whole(page.frame, 344, 179));

    // A rune that the game does not have is left out.
    auto state = made_state();
    state.here.runes = {4, 9, 0};
    CHECK(with_texture(sprites_of(state), first_dark_rune + 3) == std::vector{whole(page.dark_runes[3], 263, 305)});
}

TEST_CASE("the page of the Moon Bridge says what a press is on, and lights its cross") {
    CHECK(pressed(397, 319) == Press{Action::Previous});
    CHECK(pressed(413, 335) == Press{Action::Previous});
    CHECK(!pressed(414, 319));
    CHECK(pressed(519, 319) == Press{Action::Next});
    CHECK(!pressed(536, 319));
    CHECK(pressed(263, 265) == Press{Action::Pick, 0});
    CHECK(pressed(297, 299) == Press{Action::Pick, 0});
    CHECK(pressed(343, 305) == Press{Action::Pick, 5});
    // Between two runes, on a rune that is chosen, and on one that the player does not know.
    CHECK(!pressed(298, 265));
    CHECK(!pressed(310, 310));
    CHECK(!pressed(310, 270));
    CHECK(pressed(508, 194) == Press{Action::Close});
    CHECK(pressed(536, 222) == Press{Action::Close});
    CHECK(!pressed(537, 194));
    CHECK(!pressed(100, 100));
    CHECK(made_page().pressed(made_state(), 527, 531, 1600, 1200) == Press{Action::Pick, 0});

    const auto page = made_page();
    CHECK(with_texture(sprites_of(made_state(), 510, 200), page.lit_cross.number) ==
          std::vector{whole(page.lit_cross, 512, 196)});

    auto state = made_state();
    state.is_departing = true;
    CHECK(!page.pressed(state, 263, 265, 800, 600));
    CHECK(!page.pressed(state, 510, 200, 800, 600));
    CHECK(with_texture(sprites_of(state, 510, 200), page.lit_cross.number).empty());
}
