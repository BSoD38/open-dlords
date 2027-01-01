#include <doctest/doctest.h>

#include "engine/ui/main_menu.h"
#include "ui_sprites.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::MainMenu;
using ui::Rect;
using ui::Sprite;
using Entry = ui::MainMenuEntry;
using State = MainMenu::State;
using Stage = State::Stage;
using Sounds = std::vector<std::int32_t>;

namespace {

constexpr std::uint32_t backdrop = 1;
constexpr std::uint32_t white = 2;
constexpr std::uint32_t first_animation = 10;
constexpr float portcullis_seconds = 1.054F;
constexpr float bar_frame_seconds = 0.041F;
constexpr std::array<std::pair<float, float>, MainMenu::animation_count> sizes{
    {{200, 300}, {128, 128}, {128, 128}, {200, 46}, {200, 46}, {200, 49}, {200, 58}}};

// Frame n of an animation is n pixels from the left edge of its texture.
MainMenu made_menu() {
    MainMenu menu{.backdrop = {backdrop, 800, 600},
                  .white = {white, 1, 1},
                  .animations = {},
                  .word_font = font_of(3, 8),
                  .version_font = font_of(4, 5),
                  // Invented words.
                  .words = {{Entry::Singleplayer, "ALONE"},
                            {Entry::Multiplayer, "CROWD"},
                            {Entry::Options, "KNOBS"},
                            {Entry::Exit, "HOME"},
                            {Entry::NewGame, "FRESH"},
                            {Entry::LoadGame, "STALE"},
                            {Entry::MainList, "ABOVE"},
                            {Entry::Lan, "WIRE"},
                            {Entry::Internet, "WORLD"},
                            {Entry::GameSpy, "WATCH"},
                            {Entry::DirectIp, "NUMBER"}},
                  .version = "mill 7"};
    for (std::size_t i = 0; i < MainMenu::animation_count; ++i) {
        for (std::size_t frame = 0; frame < MainMenu::frame_counts[i]; ++frame) {
            menu.animations[i].push_back({first_animation + static_cast<std::uint32_t>(i),
                                          {static_cast<float>(frame), 0, sizes[i].first, sizes[i].second}});
        }
    }
    return menu;
}

std::vector<Sprite> sprites_of(const State& state, float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    made_menu().add(sprites, state, width, height);
    return sprites;
}

std::optional<Entry> pressed(const State& state, float x, float y) {
    return MainMenu::pressed(state, x, y, 800, 600);
}

Sounds take(State& state) { return std::exchange(state.sounds, {}); }

// The bars are out, and no sound is left.
State opened(ui::MainMenuEntries unavailable = {}) {
    State state{.unavailable = std::move(unavailable)};
    state.advance(10);
    state.sounds.clear();
    return state;
}

Sprite frame_of(std::size_t animation, std::size_t frame, float x, float y) {
    return {first_animation + static_cast<std::uint32_t>(animation),
            {static_cast<float>(frame), 0, sizes[animation].first, sizes[animation].second},
            {x, y, sizes[animation].first, sizes[animation].second}};
}

std::vector<Sprite> bar_frames(const std::vector<Sprite>& sprites) {
    std::vector<Sprite> found;
    for (std::uint32_t bar = 0; bar < MainMenu::bar_count; ++bar) {
        const auto shown = with_texture(sprites, first_animation + MainMenu::FirstBar + bar);
        found.insert(found.end(), shown.begin(), shown.end());
    }
    return found;
}

} // namespace

TEST_CASE("the main menu of 1.5C lowers its portcullis and then moves its bars out, each with its sounds") {
    State state;
    CHECK(take(state) == Sounds{400});
    auto sprites = sprites_of(state);
    REQUIRE(sprites.size() > 2);
    CHECK(sprites[0].colour == ui::Colour{0, 0, 0, 1});
    CHECK(sprites[1] == whole({backdrop, 800, 600}, 0, 0));
    CHECK(shows(sprites, made_menu().version_font, "mill 7", 2, 548));
    CHECK(with_texture(sprites, first_animation) == std::vector{frame_of(MainMenu::Portcullis, 0, 300, 190)});
    CHECK(bar_frames(sprites).empty());

    state.advance(5.5F * 0.062F);
    sprites = sprites_of(state);
    CHECK(with_texture(sprites, first_animation) == std::vector{frame_of(MainMenu::Portcullis, 5, 300, 190)});
    // 0.341 seconds.
    CHECK(with_texture(sprites, first_animation + 1) == std::vector{frame_of(MainMenu::LeftFire, 6, 62, 433)});
    CHECK(with_texture(sprites, first_animation + 2) == std::vector{frame_of(MainMenu::RightFire, 6, 628, 433)});
    CHECK(take(state).empty());

    state.advance(portcullis_seconds - 5.5F * 0.062F + 4.5F * bar_frame_seconds);
    CHECK(take(state) == Sounds{401, 414});
    sprites = sprites_of(state);
    CHECK(with_texture(sprites, first_animation) == std::vector{frame_of(MainMenu::Portcullis, 16, 300, 190)});
    CHECK(bar_frames(sprites) == std::vector{frame_of(3, 4, 300, 247), frame_of(4, 4, 300, 293),
                                             frame_of(5, 4, 300, 339), frame_of(6, 4, 300, 388)});
    CHECK(pressed(state, 400, 260) == std::nullopt);
    state.choose(Entry::Options);
    CHECK(state.stage == Stage::BarsComeOut);

    state.advance(11.0F * bar_frame_seconds);
    CHECK(state.stage == Stage::WaitsForAClick);
    CHECK(take(state).empty());
    CHECK(pressed(state, 400, 260) == Entry::Singleplayer);
}

TEST_CASE("the word on a bar of 1.5C slides with the bar, and the gate post that the bar comes from cuts it off") {
    State state;
    state.advance(portcullis_seconds + 1.5F * bar_frame_seconds);
    CHECK(with_texture(sprites_of(state), 3).empty());

    state.advance(3.0F * bar_frame_seconds);
    const auto glyphs = with_texture(sprites_of(state), 3);
    REQUIRE(glyphs.size() == 19);
    // ALONE is 40 wide and centred on 333. Its A is behind the post at 324, and a pixel of its L shows.
    CHECK(glyphs[0].target.width == 0.0F);
    CHECK(glyphs[1] == Sprite{3, {'L' + 3, 0, 1, 8}, {324, 261, 1, 8}});
    CHECK(glyphs[2] == Sprite{3, {'O', 0, 4, 8}, {329, 261, 4, 8}});
    // CROWD is centred on 470, and two pixels of its D show beside the post at 484.
    CHECK(glyphs[8] == Sprite{3, {'W', 0, 4, 8}, {474, 308, 4, 8}});
    CHECK(glyphs[9] == Sprite{3, {'D', 0, 2, 8}, {482, 308, 2, 8}});

    const auto font = made_menu().word_font;
    const auto sprites = sprites_of(opened());
    CHECK(shows(sprites, font, "ALONE", 401 - 20, 261));
    CHECK(shows(sprites, font, "CROWD", 401 - 20, 308));
    CHECK(shows(sprites, font, "KNOBS", 401 - 20, 356));
    CHECK(shows(sprites, font, "HOME", 401 - 16, 406));
}

TEST_CASE("the bars of 1.5C go in for another list, and come out with its words") {
    auto state = opened();
    state.choose(Entry::Singleplayer);
    CHECK(take(state) == Sounds{413});
    state.advance(4.5F * bar_frame_seconds);
    CHECK(pressed(state, 400, 260) == std::nullopt);
    CHECK(bar_frames(sprites_of(state)).front() == frame_of(3, 10, 300, 247));
    state.advance(15.0F * bar_frame_seconds);
    CHECK(take(state) == Sounds{414});
    // Nothing is on the fourth bar, which stays in.
    CHECK(bar_frames(sprites_of(state)) == std::vector{frame_of(3, 4, 300, 247), frame_of(4, 4, 300, 293),
                                                       frame_of(5, 4, 300, 339), frame_of(6, 0, 300, 388)});
    state.advance(1);
    CHECK(pressed(state, 351, 254) == Entry::NewGame);
    CHECK(pressed(state, 454, 326) == Entry::LoadGame);
    CHECK(pressed(state, 400, 360) == Entry::MainList);
    CHECK(pressed(state, 400, 410) == std::nullopt);
    CHECK(shows(sprites_of(state), made_menu().word_font, "FRESH", 401 - 20, 261));

    for (const auto& [list, first] : {std::pair{Entry::MainList, Entry::Singleplayer},
                                      {Entry::Multiplayer, Entry::Lan},
                                      {Entry::Internet, Entry::DirectIp}}) {
        state.choose(list);
        state.advance(2);
        CHECK(pressed(state, 400, 260) == first);
        CHECK(state.chosen == std::nullopt);
    }
}

TEST_CASE("the main menu of 1.5C tells what was chosen once the portcullis is up again") {
    auto state = opened();
    state.choose(Entry::Options);
    state.advance(0.62F);
    CHECK(take(state) == Sounds{413, 400});
    auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, first_animation) == std::vector{frame_of(MainMenu::Portcullis, 16, 300, 190)});
    CHECK(bar_frames(sprites).empty());
    state.advance(1);
    CHECK(state.chosen == std::nullopt);
    state.advance(0.1F);
    CHECK(state.chosen == Entry::Options);
    CHECK(take(state) == Sounds{401});
    CHECK(with_texture(sprites_of(state), first_animation).empty());

    state = opened();
    state.choose(Entry::Exit);
    CHECK(take(state) == Sounds{401});
    CHECK(bar_frames(sprites_of(state)).size() == 4);
    state.advance(0.4F);
    CHECK(state.chosen == std::nullopt);
    state.advance(0.2F);
    CHECK(state.chosen == Entry::Exit);
    CHECK(take(state).empty());
}

TEST_CASE("a long step of time moves the main menu of 1.5C as far as it goes by itself, with every sound") {
    State state;
    state.advance(1000);
    CHECK(state.stage == Stage::WaitsForAClick);
    CHECK(take(state) == Sounds{400, 401, 414});
    state.choose(Entry::Singleplayer);
    state.advance(1000);
    CHECK(pressed(state, 400, 310) == Entry::LoadGame);
    state.choose(Entry::LoadGame);
    state.advance(1000);
    CHECK(state.chosen == Entry::LoadGame);
    CHECK(take(state) == Sounds{413, 414, 413, 400, 401});
}

TEST_CASE("a bar of 1.5C whose entry is not available has a grey word and answers nothing") {
    const auto state = opened({Entry::Multiplayer});
    CHECK(pressed(state, 400, 310) == std::nullopt);
    CHECK(pressed(state, 400, 360) == Entry::Options);
    const auto sprites = sprites_of(state);
    CHECK(shows(sprites, made_menu().word_font, "CROWD", 381, 308, {0.35F, 0.35F, 0.35F, 1}));
    CHECK(shows(sprites, made_menu().word_font, "KNOBS", 381, 356));
}

TEST_CASE("the main menu of 1.5C keeps its shape in the middle of a screen of another") {
    const auto state = opened();
    const auto wide = sprites_of(state, 1920, 1080);
    CHECK(wide[0].target == Rect{0, 0, 1920, 1080});
    CHECK(wide[1].target.x == doctest::Approx(240));
    CHECK(wide[1].target.width == doctest::Approx(1440));
    CHECK(MainMenu::pressed(state, 240 + 1.8F * 400, 1.8F * 260, 1920, 1080) == Entry::Singleplayer);
    CHECK(MainMenu::pressed(state, 1.8F * 400, 1.8F * 260, 1920, 1080) == std::nullopt);

    const auto high = sprites_of(state, 1280, 1024);
    CHECK(high[1].target.y == doctest::Approx(32));
    CHECK(high[1].target.height == doctest::Approx(960));
    CHECK(MainMenu::pressed(state, 640, 32 + 1.6F * 255, 1280, 1024) == Entry::Singleplayer);
}

TEST_CASE("the frames of the main menu of 1.5C are files with numbers of four digits") {
    CHECK(MainMenu::frame_file(MainMenu::Portcullis, 16) == "mainmenu/GuiGATEAnim0016.bmp");
    CHECK(MainMenu::frame_file(MainMenu::RightFire, 0) == "mainmenu/GuiFireAnimB0000.bmp");
    CHECK(MainMenu::frame_file(MainMenu::FirstBar + 3, 14) == "mainmenu/GuiHBarD0031.bmp");
}
