#include <doctest/doctest.h>

#include "engine/ui/steam_new_character.h"
#include "ui_sprites.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Rect;
using ui::Sprite;
using ui::SteamNewCharacter;
using Kind = SteamNewCharacter::Spot::Kind;
using Spot = SteamNewCharacter::Spot;
using State = SteamNewCharacter::State;
using Step = State::Step;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t classes = 2;
constexpr std::uint32_t highlight = 3;
constexpr std::uint32_t heraldries = 4;
constexpr std::uint32_t buttons = 5;

// Invented words.
SteamNewCharacter screen() {
    SteamNewCharacter made;
    made.texture = {art, 512, 1024};
    made.class_icons = {classes, 1024, 1024};
    made.highlight = {highlight, 256, 128};
    made.heraldry_icons = {heraldries, 512, 512};
    made.button = {buttons, 768, 512};
    made.backdrops = {{{0, 1280, 1024}, {1, 1920, 1080}}};
    for (std::size_t style = 0; style < made.fonts.size(); ++style) {
        made.fonts[style] = font_of(static_cast<std::uint32_t>(10 + style), 6.0F);
    }
    const auto fill = [](auto& words, const std::string& word) {
        for (std::size_t i = 0; i < words.size(); ++i) {
            words[i] = word + static_cast<char>('a' + i);
        }
    };
    fill(made.texts, "text ");
    fill(made.attributes, "might ");
    fill(made.races, "folk ");
    fill(made.sexes, "sex ");
    fill(made.classes, "trade ");
    fill(made.looks, "look ");
    fill(made.look_values, "hue ");
    made.about_attributes[1] = {"WIT", "helps to think"};
    made.about_classes[2] = {"BARD", "sings", "and dances"};
    made.about_races[4] = {"BOG FOLK"};
    made.about_heraldries = {{"THE NEWT"}, {"THE TOAD", "SWIM: +1"}};
    return made;
}

// Of class 2, and the Urgoth, whose head is the first of the second row.
State making() {
    return {.first_class = 2,
            .figure = 5,
            .attributes = {10, 11, 12, 13, 14, 15},
            .put_in = {0, 2, 0, 0, 0, 0},
            .points = 7,
            .heraldries = {0, 1, 2, 3, 4},
            .heraldry = 3,
            .looks = {1, 2, 0, 0},
            .has_hair = false};
}

std::vector<Sprite> sprites_of(const State& state, const std::optional<Spot>& lit = std::nullopt) {
    std::vector<Sprite> sprites;
    screen().add(sprites, state, lit, 1280.0F, 1024.0F);
    return sprites;
}

std::optional<Spot> at(const State& state, float x, float y) {
    return SteamNewCharacter::pressed(state, x, y, 1280.0F, 1024.0F);
}

// Whether a piece of a texture is drawn at `x`, `y`.
bool has(const std::vector<Sprite>& sprites, std::uint32_t texture, const Rect& source, float x, float y) {
    return std::ranges::any_of(sprites, [&](const Sprite& sprite) {
        return sprite.texture == texture && sprite.source == source &&
               sprite.target == Rect{x, y, source.width, source.height};
    });
}

// Whether `text` stands on the line at `y` with its middle at `x`.
bool shows_centred(const std::vector<Sprite>& sprites, SteamNewCharacter::TextStyle style, std::string_view text,
                   float x, float y) {
    const auto font = screen().fonts[style];
    std::vector<Sprite> line;
    ui::add_text(line, font, text, x - static_cast<float>(text.size()) * 3.0F, y);
    return !std::ranges::search(sprites, line).empty();
}

} // namespace

TEST_CASE("on Steam's screen of a new character every choice, arrow and button answers at its place") {
    auto state = making();
    CHECK(at(state, 75.0F, 120.0F) == Spot{Kind::Class, 1});
    CHECK(at(state, 72.0F + 3.0F * 96.0F, 113.0F) == Spot{Kind::Class, 4});
    CHECK(at(state, 162.0F, 370.0F) == Spot{Kind::Heraldry, 0});
    CHECK(at(state, 160.0F + 4.0F * 34.0F + 20.0F, 370.0F) == Spot{Kind::Heraldry, 4});
    CHECK(at(state, 55.0F, 460.0F) == Spot{Kind::Head, 0});
    CHECK(at(state, 52.0F + 4.0F * 78.0F, 455.0F) == Spot{Kind::Head, 4});
    CHECK(at(state, 90.0F + 3.0F * 78.0F, 600.0F) == Spot{Kind::Head, 8});
    CHECK(at(state, 20.0F, 950.0F) == Spot{Kind::Done});
    CHECK(at(state, 1100.0F, 999.0F) == Spot{Kind::Exit});
    CHECK(!at(state, 920.0F, 960.0F));
    CHECK(!at(state, 640.0F, 500.0F));

    SUBCASE("an arrow of an attribute only while it has a point to move, the upper one where two overlap") {
        const float both = 236.0F + 18.0F + 3.0F;
        CHECK(at(state, 320.0F, both) == Spot{Kind::ArrowUp, 0});
        CHECK(at(state, 250.0F, both) == Spot{Kind::ArrowDown, 1});
        CHECK(!at(state, 250.0F, 240.0F));
        state.put_in[0] = 1;
        CHECK(at(state, 250.0F, both) == Spot{Kind::ArrowDown, 0});
        state.points = 0;
        CHECK(!at(state, 320.0F, both));
    }
    SUBCASE("the arrows of the hair only for a race that has some") {
        CHECK(at(state, 195.0F, 670.0F) == Spot{Kind::Previous, SteamNewCharacter::Hand});
        CHECK(at(state, 405.0F, 690.0F) == Spot{Kind::Next, SteamNewCharacter::Skin});
        CHECK(!at(state, 405.0F, 708.0F));
        state.has_hair = true;
        CHECK(at(state, 405.0F, 708.0F) == Spot{Kind::Next, SteamNewCharacter::HairStyle});
        CHECK(at(state, 195.0F, 730.0F) == Spot{Kind::Previous, SteamNewCharacter::HairColour});
    }
    SUBCASE("and only the buttons once the choices are made") {
        state.step = Step::Naming;
        CHECK(!at(state, 75.0F, 120.0F));
        CHECK(!at(state, 20.0F, 950.0F));
        CHECK(at(state, 1100.0F, 950.0F) == Spot{Kind::Exit});
        state.step = Step::Hero;
        CHECK(!at(state, 75.0F, 120.0F));
        CHECK(at(state, 20.0F, 950.0F) == Spot{Kind::NewHero});
        CHECK(at(state, 920.0F, 960.0F) == Spot{Kind::Play});
        CHECK(at(state, 1100.0F, 950.0F) == Spot{Kind::Exit});
    }
}

TEST_CASE("Steam's screen of a new character shows the choices with the chosen ones marked, and then the hero alone") {
    const Rect mage{666, 320, 52, 52};
    const Rect frame{142, 63, 50, 50};
    const Rect button{256, 43, 169, 52};
    const auto choosing = sprites_of(making());
    CHECK(has(choosing, art, {0, 0, 455, 757}, 15, 15));
    CHECK(has(choosing, classes, mage, 168, 113));
    CHECK(has(choosing, highlight, frame, 169, 114));
    CHECK(with_texture(choosing, highlight).size() == 1);
    CHECK(shows_centred(choosing, SteamNewCharacter::Word, "Trade A", 98, 198));
    CHECK(shows_centred(choosing, SteamNewCharacter::LitWord, "Trade B", 194, 189));
    CHECK(shows_centred(choosing, SteamNewCharacter::Value, "10", 291, 251));
    CHECK(shows_centred(choosing, SteamNewCharacter::RaisedValue, "11", 291, 269));
    CHECK(shows_centred(choosing, SteamNewCharacter::Value, "7", 384, 297));
    CHECK(has(choosing, heraldries, {74, 2, 35, 44}, 228, 365));
    CHECK(has(choosing, heraldries, {110, 186, 35, 44}, 262, 365));
    CHECK(has(choosing, art, {38, 788, 70, 77}, 52, 455));
    CHECK(has(choosing, art, {76, 868, 70, 77}, 90, 535));
    CHECK(shows_centred(choosing, SteamNewCharacter::Name, "Folk E", 122, 624));
    CHECK(shows_centred(choosing, SteamNewCharacter::Name, "Sex A", 122, 639));
    CHECK(shows_centred(choosing, SteamNewCharacter::Value, "Text K", 309, 677));
    CHECK(shows_centred(choosing, SteamNewCharacter::Value, "Hue A C", 309, 695));
    CHECK(has(choosing, buttons, button, 16, 948));
    CHECK(with_texture(choosing, buttons).size() == 2);

    SUBCASE("with what answers the pointer lit") {
        CHECK(has(sprites_of(making(), Spot{Kind::ArrowUp, 2}), art, {125, 976, 30, 25}, 309, 272));
        CHECK(has(sprites_of(making(), Spot{Kind::Next, 1}), art, {253, 980, 24, 19}, 401, 682));
        CHECK(has(sprites_of(making(), Spot{Kind::Done}), buttons, {436, 43, 169, 52}, 16, 948));
    }
    SUBCASE("the finished hero has its class and its heraldry in the first places") {
        auto state = making();
        state.step = Step::Hero;
        state.heading = {"Bran", "Lvl 1 - Folk E Trade B"};
        state.heraldries = {3};
        const auto hero = sprites_of(state);
        CHECK(with_texture(hero, classes).size() == 1);
        CHECK(has(hero, classes, mage, 72, 113));
        CHECK(with_texture(hero, highlight).empty());
        CHECK(with_texture(hero, heraldries).size() == 1);
        CHECK(has(hero, heraldries, {110, 2, 35, 44}, 160, 365));
        CHECK(shows_centred(hero, SteamNewCharacter::Value, "11", 291, 269));
        CHECK(shows(hero, screen().fonts[SteamNewCharacter::Name], "Bran", 122, 50));
        CHECK(has(hero, buttons, button, 910, 948));
        CHECK(with_texture(hero, buttons).size() == 3);
    }
}

TEST_CASE("the backdrop of Steam's screen of a new character fills the screen, and a wide screen has its own image") {
    const auto usual = screen().backdrop(1280.0F, 1024.0F);
    CHECK(usual.texture == 0);
    CHECK(usual.source == Rect{0, 0, 1280, 1024});
    const auto wide = screen().backdrop(2560.0F, 1440.0F);
    CHECK(wide.texture == 1);
    CHECK(wide.source == Rect{0, 0, 1920, 1080});
    CHECK(wide.target == Rect{0, 0, 2560, 1440});
}

TEST_CASE("Steam's screen of a new character says what the class, the race, the attribute and the heraldry under the "
          "pointer are") {
    ui::SteamItemFrame frame;
    for (std::size_t style = 0; style < frame.fonts.size(); ++style) {
        frame.fonts[style] = font_of(static_cast<std::uint32_t>(40 + style), 6.0F);
    }
    const auto about = [&](const Spot& spot) {
        std::vector<Sprite> sprites;
        screen().describe(sprites, spot, frame, 1280.0F, 1024.0F);
        return sprites;
    };
    const auto letters = [&](const std::vector<Sprite>& sprites, ui::FrameLine::Style style) {
        return with_texture(sprites, static_cast<std::uint32_t>(40 + style)).size();
    };
    const auto wit = about({Kind::ArrowDown, 1});
    CHECK(letters(wit, ui::FrameLine::Title) == 3);
    CHECK(letters(wit, ui::FrameLine::Gold) == 14);
    CHECK(letters(about({Kind::Class, 3}), ui::FrameLine::Gold) == 15);
    CHECK(letters(about({Kind::Head, 5}), ui::FrameLine::Title) == 8);
    CHECK(letters(about({Kind::Heraldry, 1}), ui::FrameLine::GoldTitle) == 8);
    CHECK(letters(about({Kind::Heraldry, 1}), ui::FrameLine::Plain) == 8);
    CHECK(about({Kind::Next, 1}).empty());
    CHECK(about({Kind::Exit}).empty());
}
