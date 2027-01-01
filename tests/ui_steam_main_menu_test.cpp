#include <doctest/doctest.h>

#include "engine/ui/steam_main_menu.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamMainMenu;
using Entry = ui::MainMenuEntry;
using State = SteamMainMenu::State;

namespace {

constexpr std::uint32_t backdrop = 1;
constexpr std::uint32_t art = 2;
constexpr std::uint32_t white = 3;

// Invented words.
SteamMainMenu made_menu() {
    return {.backdrop = {backdrop, 1280, 1024},
            .texture = {art, 768, 512},
            .white = {white, 1, 1},
            .word_font = font_of(4, 8),
            .lit_word_font = font_of(5, 9),
            .version_font = font_of(6, 5),
            .words = {{Entry::NewGame, "FRESH MILL"},
                      {Entry::LoadGame, "STALE"},
                      {Entry::Multiplayer, "CROWD"},
                      {Entry::Options, "KNOBS"},
                      {Entry::Tutorial, "LESSON"},
                      {Entry::Exit, "HOME"},
                      {Entry::Lan, "WIRE"},
                      {Entry::DirectIp, "NUMBER"},
                      {Entry::SteamLobby, "HALL"},
                      {Entry::MainList, "ABOVE"}},
            .version = "mill 7"};
}

std::vector<Sprite> sprites_of(const State& state, std::optional<Entry> lit = std::nullopt, float width = 1280,
                               float height = 1024) {
    std::vector<Sprite> sprites;
    made_menu().add(sprites, state, lit, width, height);
    return sprites;
}

std::optional<Entry> pressed(const State& state, float x, float y) {
    return SteamMainMenu::pressed(state, x, y, 1280, 1024);
}

Sprite piece(const Rect& source, float x, float y) {
    return {art, source, {x, y, source.width, source.height}, Filter::Linear};
}

const Sprite panel = piece({0, 0, 230, 406}, 526, 286);

} // namespace

TEST_CASE("Steam's main menu has six buttons on a panel, with words of which each letter but the first is small") {
    const auto made = made_menu();
    const auto sprites = sprites_of({}, Entry::LoadGame);
    REQUIRE(sprites.size() > 2);
    CHECK(sprites[0].colour == ui::Colour{0, 0, 0, 1});
    CHECK(sprites[1].target == Rect{0, 0, 1280, 1024});
    CHECK(with_texture(sprites, art) ==
          std::vector{panel, piece({256, 43, 169, 52}, 557, 330), piece({436, 100, 169, 52}, 557, 386),
                      piece({256, 156, 169, 52}, 557, 442), piece({256, 212, 169, 52}, 557, 498),
                      piece({256, 268, 169, 52}, 557, 554), piece({256, 324, 169, 52}, 557, 610)});
    CHECK(shows(sprites, made.word_font, "Fresh Mill", 640 - 40, 358));
    // Half of 45.
    CHECK(shows(sprites, made.lit_word_font, "Stale", 640 - 22, 414));
    CHECK(shows(sprites, made.word_font, "Crowd", 640 - 20, 470));
    CHECK(shows(sprites, made.word_font, "Knobs", 640 - 20, 526));
    CHECK(shows(sprites, made.word_font, "Lesson", 640 - 24, 582));
    CHECK(shows(sprites, made.word_font, "Home", 640 - 16, 638));
    CHECK(shows(sprites, made.version_font, "mill 7", 1264 - 30, 1016));
}

TEST_CASE("a button of Steam's main menu is chosen at once, or opens the other list") {
    State state;
    CHECK(pressed(state, 557, 330) == Entry::NewGame);
    CHECK(pressed(state, 725, 381) == Entry::NewGame);
    CHECK(pressed(state, 600, 382) == std::nullopt);
    CHECK(pressed(state, 556, 330) == std::nullopt);
    CHECK(pressed(state, 600, 661) == Entry::Exit);

    state.choose(Entry::Multiplayer);
    CHECK(state.chosen == std::nullopt);
    CHECK(pressed(state, 600, 340) == Entry::Lan);
    CHECK(pressed(state, 600, 400) == Entry::DirectIp);
    CHECK(pressed(state, 600, 450) == Entry::SteamLobby);
    CHECK(pressed(state, 600, 500) == Entry::MainList);
    CHECK(pressed(state, 600, 560) == std::nullopt);
    CHECK(with_texture(sprites_of(state), art).size() == 5);

    state.choose(Entry::MainList);
    CHECK(pressed(state, 600, 340) == Entry::NewGame);
    state.choose(Entry::NewGame);
    CHECK(state.chosen == Entry::NewGame);
}

TEST_CASE("a button of Steam's main menu whose entry is not available has a grey word and answers nothing") {
    const State state{.unavailable = {Entry::Multiplayer, Entry::Tutorial}};
    CHECK(pressed(state, 600, 450) == std::nullopt);
    CHECK(pressed(state, 600, 560) == std::nullopt);
    CHECK(pressed(state, 600, 500) == Entry::Options);
    const auto sprites = sprites_of(state);
    const auto font = made_menu().word_font;
    CHECK(shows(sprites, font, "Crowd", 620, 470, {0.45F, 0.45F, 0.45F, 1}));
    CHECK(shows(sprites, font, "Knobs", 620, 526));
}

TEST_CASE("Steam's main menu has black strips at the sides of a wide screen") {
    const auto sprites = sprites_of({}, std::nullopt, 1920, 1080);
    CHECK(sprites[0].texture == white);
    CHECK(sprites[0].target == Rect{0, 0, 1920, 1080});
    CHECK(sprites[1].target == Rect{240, 0, 1440, 1080});
    CHECK(SteamMainMenu::pressed({}, 960, 380, 1920, 1080) == Entry::NewGame);
    CHECK(SteamMainMenu::pressed({}, 700, 380, 1920, 1080) == std::nullopt);
}
