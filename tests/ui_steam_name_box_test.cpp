#include <doctest/doctest.h>

#include "engine/ui/steam_name_box.h"
#include "ui_sprites.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;
using ui::SteamNameBox;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t frame = 5;
constexpr std::uint32_t white = 6;

// An invented title.
SteamNameBox made_box(float advance = 9) {
    return {.texture = {art, 768, 512},
            .frame = {frame, 256, 256},
            .white = {white, 1, 1},
            .title_font = font_of(2, 7),
            .name_font = font_of(3, advance),
            .title = "call it"};
}

std::vector<Sprite> sprites_of(const SteamNameBox::State& state, float width = 1280, float height = 1024) {
    std::vector<Sprite> sprites;
    made_box().add(sprites, state, width, height);
    return sprites;
}

} // namespace

TEST_CASE("Steam's naming box has its title, a field with the name and a cursor after it") {
    const auto made = made_box();
    SteamNameBox::State state{.name = "Cellar 2"};
    const auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, art) ==
          std::vector{Sprite{art, {0, 0, 572, 242}, {365, 390, 572, 242}, Filter::Linear}});
    // Half of 49: a half of a pixel is cut off.
    CHECK(shows(sprites, made.title_font, "Call It", 640 - 24, 460));
    CHECK(shows(sprites, made.name_font, "Cellar 2", 640 - 36, 509));
    CHECK(!shows(sprites, made.name_font, "<", 677, 509));

    std::vector<Sprite> field;
    ui::add_steam_frame(field, ui::SteamLayout(1280, 1024), made.frame, made.white, {507, 488, 266, 40});
    CHECK(field.size() == 18);
    CHECK(std::ranges::search(sprites, field).size() == field.size());

    state.shows_cursor = true;
    CHECK(shows(sprites_of(state), made.name_font, "<", 677, 509));
    CHECK(shows(sprites_of({.shows_cursor = true}), made.name_font, "<", 641, 509));

    const auto wide = sprites_of(state, 1920, 1080);
    CHECK(wide.front().target == ui::Rect{651, 411, 644, 255});
    CHECK(wide.back().target.x == doctest::Approx(677 * 1.125F + 240));
    CHECK(wide.back().target.y == doctest::Approx(509 * 1.0546875F));
}

TEST_CASE("a tag takes 18 characters, and no more than there is room for") {
    SteamNameBox::State state;
    made_box().type(state, std::string(40, 'a'));
    CHECK(state.name == std::string(18, 'a'));
    state.name.clear();
    made_box(20).type(state, std::string(40, 'a'));
    CHECK(state.name == std::string(12, 'a'));
}

TEST_CASE("a tag has only the letters a to z, digits and spaces") {
    CHECK(SteamNameBox::takes("Cellar 2"));
    CHECK(SteamNameBox::takes("azAZ 09"));
    CHECK(SteamNameBox::takes(""));
    for (const std::string name : {"Well-Side", "a.b", "\u00e9", "\u0142", "@", "[", "`", "{", "/", ":"}) {
        CHECK_MESSAGE(!SteamNameBox::takes(name), name);
    }
}
