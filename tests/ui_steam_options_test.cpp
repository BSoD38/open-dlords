#include <doctest/doctest.h>

#include "engine/ui/steam_keys_page.h"
#include "engine/ui/steam_options_page.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::KeyField;
using ui::Option;
using ui::Rect;
using ui::Sprite;
using ui::SteamKeysPage;
using ui::SteamOptionsFrame;
using ui::SteamOptionsPage;
using Button = SteamOptionsFrame::Button;
using Kind = SteamOptionsPage::Spot::Kind;
using Spot = SteamOptionsPage::Spot;
using KeyKind = SteamKeysPage::Spot::Kind;
using KeySpot = SteamKeysPage::Spot;
using Sounds = std::vector<std::int32_t>;

namespace {

constexpr std::uint32_t backdrop = 1;
constexpr std::uint32_t button_art = 2;
constexpr std::uint32_t white = 3;
constexpr std::uint32_t art = 4;
constexpr std::uint32_t box_art = 5;
constexpr ui::Colour grey{0.45F, 0.45F, 0.45F, 1};

// Invented words, here and below.
SteamOptionsFrame made_frame() {
    return {.backdrop = {backdrop, 1280, 1024},
            .button_texture = {button_art, 768, 512},
            .white = {white, 1, 1},
            .title_font = font_of(10, 10),
            .heading_font = font_of(11, 9),
            .label_font = font_of(12, 5),
            .value_font = font_of(13, 6),
            .word_font = font_of(14, 8),
            .lit_word_font = font_of(15, 9),
            .titles = {"KNOBS", "KEYS"},
            .defaults_word = "AS NEW",
            .main_menu_word = "OUT",
            .more_word = "REST"};
}

SteamOptionsPage made_page() {
    SteamOptionsPage page{.texture = {art, 1280, 1024}, .headings = {"PAINT", "PLAY", "NOISE"}, .labels = {}};
    for (const auto& [option, number] : SteamOptionsPage::label_strings) {
        page.labels[option] = "ROW " + std::to_string(number);
    }
    return page;
}

// Every slider is at 50 and every choice at its first value.
SteamOptionsPage::State made_state() {
    SteamOptionsPage::State state;
    for (const auto& [option, number] : SteamOptionsPage::label_strings) {
        state.values[option] = 50;
    }
    for (const auto option : {Option::PointAndClick, Option::ShieldBlock, Option::TargetCone, Option::AutoSwap,
                              Option::MouseXInvert, Option::MouseYInvert, Option::Shadows, Option::ToonShader}) {
        state.values[option] = 0;
        state.choices[option] = {"NAY", "YEA"};
    }
    state.values[Option::MonsterDifficulty] = 0;
    state.choices[Option::MonsterDifficulty] = {"SOFT", "HARD", "HARDER"};
    state.values[Option::RandomEncounters] = 0;
    state.choices[Option::RandomEncounters] = {"FEW", "MANY"};
    state.values[Option::ScreenResolution] = 0;
    state.choices[Option::ScreenResolution] = {"8x6 5Hz", "9x7 5Hz"};
    return state;
}

std::vector<Sprite> sprites_of(const SteamOptionsPage::State& state, std::optional<Spot> lit = std::nullopt) {
    std::vector<Sprite> sprites;
    made_page().add(sprites, state, lit, made_frame(), 1280, 1024);
    return sprites;
}

std::optional<Spot> pressed(const SteamOptionsPage::State& state, float x, float y) {
    return SteamOptionsPage::pressed(state, x, y, 1280, 1024);
}

SteamKeysPage made_keys() {
    return {.texture = {art, 1280, 1024},
            .box = {box_art, 768, 512},
            .headings = {"DEED", "KNOB"},
            .box_lines = {"HIT ONE", "ELSE", "<BACK> TO STOP"}};
}

SteamKeysPage::State with_rows(std::size_t count) {
    SteamKeysPage::State state;
    for (std::size_t i = 0; i < count; ++i) {
        const auto number = std::to_string(i);
        state.rows.push_back({"DEED " + number, {"K" + number, i == 0 ? "" : "M" + number}});
    }
    return state;
}

std::vector<Sprite> sprites_of(const SteamKeysPage::State& state, std::optional<KeySpot> lit = std::nullopt) {
    std::vector<Sprite> sprites;
    made_keys().add(sprites, state, lit, made_frame(), 1280, 1024);
    return sprites;
}

std::optional<KeySpot> pressed(const SteamKeysPage::State& state, float x, float y) {
    return SteamKeysPage::pressed(state, x, y, 1280, 1024);
}

Sprite piece(std::uint32_t texture, const Rect& source, float x, float y) {
    return {texture, source, {x, y, source.width, source.height}, Filter::Linear};
}

Sprite thumb_at(float y) { return piece(art, {644, 636, 29, 22}, 913, y); }

const Sprite keys_panel = piece(art, {0, 0, 617, 754}, 340, 108);

} // namespace

TEST_CASE("Steam's page of the settings shows each option with its value over the backdrop of the main menu") {
    auto state = made_state();
    state.values[Option::Gamma] = 25;
    state.values[Option::MonsterDifficulty] = 2;
    state.values[Option::ScreenResolution] = 7;
    const auto frame = made_frame();
    auto sprites = sprites_of(state);
    REQUIRE(sprites.size() > 2);
    CHECK(sprites[0].colour == ui::Colour{0, 0, 0, 1});
    CHECK(sprites[1].target == Rect{0, 0, 1280, 1024});
    CHECK(shows(sprites, frame.title_font, "KNOBS", 635 - 25, 78));
    // Half of 45, and of 36.
    CHECK(shows(sprites, frame.heading_font, "Paint", 155 - 22, 162));
    CHECK(shows(sprites, frame.heading_font, "Play", 640 - 18, 127));
    CHECK(shows(sprites, frame.heading_font, "Noise", 1125 - 22, 162));
    CHECK(shows(sprites, frame.label_font, "Row 4018", 500 - 20, 152));
    CHECK(shows(sprites, frame.value_font, "Harder", 498 - 18, 176));
    CHECK(shows(sprites, frame.label_font, "Row 4024", 227 - 20, 502));
    CHECK(shows(sprites, frame.value_font, "Nay", 225 - 9, 526));
    CHECK(shows(sprites, frame.label_font, "Row 4025", 157 - 20, 222));
    CHECK(!shows(sprites, frame.value_font, "8x6 5Hz", 155 - 21, 246));
    CHECK(shows(sprites, frame.label_font, "Row 4026", 157 - 20, 291));
    // A quarter of 163 is 41.
    CHECK(shows(sprites, frame.value_font, "1.00", 61 + 41 + 13 - 12, 317));
    CHECK(shows(sprites, frame.value_font, "50", 1028 + 82 + 13 - 6, 527));
    const auto pieces = with_texture(sprites, art);
    REQUIRE(pieces.size() == 12);
    CHECK(pieces[0] == piece(art, {0, 0, 1258, 482}, 0, 108));
    CHECK(pieces[4] == piece(art, {142, 758, 31, 28}, 61 + 41, 300));
    CHECK(pieces[11] == piece(art, {142, 758, 31, 28}, 1028 + 82, 510));
    CHECK(with_texture(sprites, button_art) == std::vector{piece(button_art, {256, 43, 169, 52}, 556, 598),
                                                           piece(button_art, {256, 100, 169, 52}, 556, 648),
                                                           piece(button_art, {256, 156, 169, 52}, 556, 698),
                                                           piece(button_art, {256, 212, 169, 52}, 556, 748)});
    CHECK(shows(sprites, frame.word_font, "KEYS", 640 - 16, 622));
    CHECK(shows(sprites, frame.word_font, "AS NEW", 640 - 24, 672));
    CHECK(shows(sprites, frame.word_font, "OUT", 640 - 12, 722));
    CHECK(shows(sprites, frame.word_font, "REST", 640 - 16, 772));

    state.values[Option::ScreenResolution] = 0;
    sprites = sprites_of(state, Spot{.kind = Kind::Button, .button = Button::MainMenu});
    CHECK(shows(sprites, frame.value_font, "8x6 5Hz", 155 - 21, 246));
    CHECK(with_texture(sprites, button_art)[2] == piece(button_art, {436, 156, 169, 52}, 556, 698));
    CHECK(shows(sprites, frame.lit_word_font, "OUT", 640 - 13, 722));
}

TEST_CASE("a choice of Steam's settings goes round by its arrows, but the resolution stops at its ends") {
    auto state = made_state();
    const auto press = [&](float x, float y) {
        const auto spot = pressed(state, x, y);
        REQUIRE(spot);
        state.changed.reset();
        state.press(*spot, x, 1280, 1024);
    };
    CHECK(pressed(state, 417, 164) == Spot{Kind::Left, Option::MonsterDifficulty});
    CHECK(pressed(state, 582, 182) == Spot{Kind::Right, Option::MonsterDifficulty});
    CHECK(pressed(state, 500, 164) == std::nullopt);
    press(417, 164);
    CHECK(state.values[Option::MonsterDifficulty] == 2);
    CHECK(state.changed == Option::MonsterDifficulty);
    press(557, 164);
    CHECK(state.values[Option::MonsterDifficulty] == 0);
    CHECK(state.sounds == Sounds{23, 23});

    press(74, 234);
    CHECK(state.values[Option::ScreenResolution] == 0);
    CHECK(state.changed == std::nullopt);
    press(214, 234);
    press(214, 234);
    CHECK(state.values[Option::ScreenResolution] == 1);
    CHECK(state.sounds.size() == 5);

    const auto lit = with_texture(sprites_of(state, Spot{Kind::Left, Option::ToonShader}), art);
    CHECK(lit[1] == piece(art, {104, 763, 26, 19}, 174, 514));

    CHECK(pressed(state, 600, 600) == Spot{.kind = Kind::Button, .button = Button::OtherPage});
    CHECK(pressed(state, 600, 690) == Spot{.kind = Kind::Button, .button = Button::Defaults});
    CHECK(pressed(state, 600, 790) == Spot{.kind = Kind::Button, .button = Button::More});
    // On a wide screen, where the layout begins at 240.
    CHECK(SteamOptionsPage::pressed(state, 240 + 417 * 1.125F + 1, 174, 1920, 1080) ==
          Spot{Kind::Left, Option::MonsterDifficulty});
}

TEST_CASE("a thumb of Steam's settings keeps its place under the pointer, and says when it is let go") {
    auto state = made_state();
    // At 50 the thumb is 82 along its way, where a press may be 4 above what shows.
    const auto spot = pressed(state, 1120, 226);
    REQUIRE(spot == Spot{Kind::Thumb, Option::MasterVolume});
    state.press(*spot, 1120, 1280, 1024);
    state.drag(1120, 1280, 1024);
    CHECK(state.changed == std::nullopt);
    state.release();
    CHECK(state.let_go == std::nullopt);
    state.press(*spot, 1120, 1280, 1024);
    state.drag(1120 + 20, 1280, 1024);
    CHECK(state.values[Option::MasterVolume] == 63);
    CHECK(state.changed == Option::MasterVolume);
    CHECK(pressed(state, 417, 164) == std::nullopt);
    state.drag(2000, 1280, 1024);
    CHECK(state.values[Option::MasterVolume] == 100);
    state.drag(0, 1280, 1024);
    CHECK(state.values[Option::MasterVolume] == 0);
    CHECK(state.let_go == std::nullopt);
    state.release();
    CHECK(state.let_go == Option::MasterVolume);
    CHECK(state.sounds.empty());
    state.drag(1200, 1280, 1024);
    CHECK(state.values[Option::MasterVolume] == 0);
}

TEST_CASE("an option of Steam's settings that is not available is grey and answers nothing") {
    auto state = made_state();
    state.unavailable = {Option::ToonShader, Option::GrassDetail};
    CHECK(pressed(state, 174, 514) == std::nullopt);
    CHECK(pressed(state, 61 + 82, 436) == std::nullopt);
    CHECK(pressed(state, 61 + 82, 366) == Spot{Kind::Thumb, Option::ViewDistance});
    const auto frame = made_frame();
    const auto sprites = sprites_of(state);
    CHECK(shows(sprites, frame.label_font, "Row 4024", 227 - 20, 502, grey));
    CHECK(shows(sprites, frame.value_font, "Nay", 225 - 9, 526, grey));
    CHECK(shows(sprites, frame.label_font, "Row 4040", 157 - 20, 431, grey));
    CHECK(with_texture(sprites, art)[6].colour == grey);
    CHECK(with_texture(sprites, art)[5].colour == ui::Colour{1, 1, 1, 1});
}

TEST_CASE("Steam's page of the keys shows 23 rows, and its thumb says how far the list has scrolled") {
    const auto frame = made_frame();
    auto state = with_rows(30);
    state.note = "deed 4 has none";
    auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, art) == std::vector{keys_panel, thumb_at(166)});
    CHECK(shows(sprites, frame.title_font, "KEYS", 635 - 20, 78));
    CHECK(shows(sprites, frame.value_font, "deed 4 has none", 635 - 45, 104));
    CHECK(shows(sprites, frame.heading_font, "Deed", 400, 140));
    CHECK(shows(sprites, frame.heading_font, "Knob", 686, 140));
    CHECK(shows(sprites, frame.label_font, "Deed 1", 400, 199));
    CHECK(shows(sprites, frame.value_font, "K1", 703 - 6, 199));
    CHECK(shows(sprites, frame.value_font, "M1", 799 - 6, 199));
    CHECK(shows(sprites, frame.label_font, "Deed 22", 400, 829));
    CHECK(!shows(sprites, frame.label_font, "Deed 23", 400, 859));
    CHECK(shows(sprites, frame.word_font, "KNOBS", 640 - 20, 894));
    CHECK(with_texture(sprites, button_art)[2] == piece(button_art, {256, 156, 169, 52}, 556, 970));

    state.scroll(2);
    sprites = sprites_of(state);
    CHECK(shows(sprites, frame.label_font, "Deed 2", 400, 169));
    CHECK(shows(sprites, frame.label_font, "Deed 24", 400, 829));
    // Two of seven steps.
    CHECK(with_texture(sprites, art) == std::vector{keys_panel, thumb_at(166 + 176)});
}

TEST_CASE("Steam's page of the keys scrolls by its arrows and its bar, and not with too few rows") {
    auto state = with_rows(30);
    CHECK(pressed(state, 916, 134) == KeySpot{KeyKind::Up});
    CHECK(pressed(state, 939, 831) == KeySpot{KeyKind::Down});
    CHECK(with_texture(sprites_of(state, KeySpot{KeyKind::Up}), art)[1] ==
          piece(art, {638, 26, 24, 30}, 916, 134));
    CHECK(with_texture(sprites_of(state, KeySpot{KeyKind::Down}), art)[1] ==
          piece(art, {638, 694, 24, 30}, 916, 802));
    state.press({KeyKind::Up}, 134, 1024);
    CHECK(state.first == 0);
    state.press({KeyKind::Down}, 802, 1024);
    CHECK(state.first == 1);
    state.scroll(100);
    CHECK(state.first == 7);

    REQUIRE(pressed(state, 920, 485) == KeySpot{KeyKind::Bar});
    state.press({KeyKind::Bar}, 166 + 11 + 264, 1024);
    CHECK(state.first == 3);
    CHECK(pressed(state, 700, 160) == std::nullopt);
    CHECK(with_texture(sprites_of(state), art)[1] == thumb_at(166 + 264));
    state.drag(1000, 1024);
    CHECK(state.first == 7);
    state.drag(0, 1024);
    CHECK(state.first == 0);
    state.release();
    state.drag(1000, 1024);
    CHECK(state.first == 0);
    CHECK(with_texture(sprites_of(state), art)[1] == thumb_at(166));

    state.scroll(7);
    state.rows.resize(24);
    state.scroll(0);
    CHECK(state.first == 1);
    const auto few = with_rows(23);
    CHECK(pressed(few, 916, 134) == std::nullopt);
    CHECK(pressed(few, 920, 485) == std::nullopt);
    CHECK(with_texture(sprites_of(few), art).size() == 1);
}

TEST_CASE("a click on a key of Steam's page opens the box that asks for it, and nothing else answers then") {
    auto state = with_rows(30);
    CHECK(pressed(state, 657, 152) == KeySpot{KeyKind::Field, {0, 0}});
    CHECK(pressed(state, 656, 152) == std::nullopt);
    CHECK(pressed(state, 752, 160) == std::nullopt);
    CHECK(pressed(state, 700, 179) == std::nullopt);
    CHECK(pressed(state, 600, 1000) == KeySpot{.kind = KeyKind::Button, .button = Button::MainMenu});
    state.scroll(7);
    const auto spot = pressed(state, 846, 152 + 22 * 30);
    REQUIRE(spot == KeySpot{KeyKind::Field, {29, 1}});
    state.press(*spot, 812, 1024);
    CHECK(state.waiting == KeyField{29, 1});
    CHECK(state.sounds == Sounds{23});
    CHECK(pressed(state, 700, 160) == std::nullopt);
    state.scroll(-1);
    CHECK(state.first == 7);

    const auto frame = made_frame();
    const auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, button_art).empty());
    CHECK(with_texture(sprites, box_art) == std::vector{piece(box_art, {0, 0, 572, 242}, 365, 391)});
    CHECK(shows(sprites, frame.value_font, "Deed 29", 640 - 21, 445));
    CHECK(shows(sprites, frame.label_font, "Hit One", 640 - 17, 491));
    CHECK(shows(sprites, frame.label_font, "Else", 640 - 10, 511));
    CHECK(shows(sprites, frame.label_font, "<Back> To Stop", 640 - 35, 531));
}

TEST_CASE("a row of Steam's keys that is not available is grey and answers nothing") {
    auto state = with_rows(3);
    state.rows[1].unavailable = true;
    CHECK(pressed(state, 657, 182) == std::nullopt);
    CHECK(pressed(state, 657, 212) == KeySpot{KeyKind::Field, {2, 0}});
    const auto frame = made_frame();
    const auto sprites = sprites_of(state);
    CHECK(shows(sprites, frame.label_font, "Deed 1", 400, 199, grey));
    CHECK(shows(sprites, frame.value_font, "K1", 703 - 6, 199, grey));
    CHECK(shows(sprites, frame.label_font, "Deed 2", 400, 229));
}
