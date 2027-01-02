#include <doctest/doctest.h>

#include "ui_sprites.h"

#include "engine/ui/steam_equipment.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamEquipment;
using Kind = SteamEquipment::Spot::Kind;
using Spot = SteamEquipment::Spot;
using State = SteamEquipment::State;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t highlight = 2;
constexpr std::uint32_t icons = 20;
constexpr Rect panel_of_numbers{13, 654, 207, 91};
constexpr Rect panel_of_points{242, 637, 211, 108};

// Invented words.
SteamEquipment window() {
    SteamEquipment made;
    made.texture = {art, 512, 1024};
    made.highlight = {highlight, 256, 128};
    made.name_font = font_of(10, 9);
    made.level_font = font_of(11, 5);
    made.label_font = font_of(12, 8);
    made.value_font = font_of(13, 6);
    made.attribute_font = font_of(14, 7);
    made.words = {"LIFE", "POWER", "SHELL", "DEEDS", "TO SPEND"};
    for (std::size_t i = 0; i < SteamEquipment::attribute_count; ++i) {
        const auto letter = std::string(1, static_cast<char>('A' + i));
        made.attributes[i] = "TRAIT " + letter;
        made.numbers[i] = "FIGURE " + letter;
        made.about_attributes[i] = {"TRAIT " + letter, "one line", "and a second"};
        made.about_numbers[i] = {"FIGURE " + letter, "one line"};
    }
    return made;
}

State state(std::optional<int> points) {
    State made;
    made.heading = {"Mira", "Lvl 7 - Gnome Baker"};
    made.attributes = {{{10}, {110}, {12}, {13}, {14}, {15}}};
    made.points = points;
    made.numbers = {"(Lvl 7)  95%", "2-9/1-4", "5.14%", "+100", "0.00/3.64", "15.5%"};
    made.hit_points = 40;
    made.max_hit_points = 55;
    made.mana = 6;
    made.max_mana = 30;
    made.armour = 21;
    made.experience = 12345;
    return made;
}

std::vector<Sprite> sprites_of(const State& state, const std::optional<Spot>& lit = std::nullopt, float width = 1280,
                               float height = 1024) {
    std::vector<Sprite> sprites;
    window().add(sprites, state, lit, width, height);
    return sprites;
}

Sprite piece(std::uint32_t texture, const Rect& source, float x, float y) {
    return {texture, source, {x, y, source.width, source.height}, Filter::Linear};
}

bool has(const std::vector<Sprite>& sprites, const Sprite& sprite) {
    return std::ranges::find(sprites, sprite) != sprites.end();
}

} // namespace

TEST_CASE("Steam's equipment window has the numbers of the player in it, and those of the fight without points") {
    const auto made = window();
    const auto sprites = sprites_of(state(std::nullopt));
    CHECK(sprites.front() == piece(art, {0, 0, 500, 598}, 16, 152));
    CHECK(has(sprites, piece(art, panel_of_numbers, 268, 242)));
    CHECK(with_texture(sprites, art).size() == 2);
    // The second line starts below the first letter of the name, which has its middle at 106.
    CHECK(shows(sprites, made.name_font, "Mira", 16 + 106 - 18, 152 + 24));
    CHECK(shows(sprites, made.level_font, "Lvl 7 - Gnome Baker", 16 + 106 - 18, 152 + 40));
    CHECK(shows(sprites, made.label_font, "Trait A", 16 + 52, 152 + 85));
    CHECK(shows(sprites, made.attribute_font, "10", 16 + 224 - 14, 152 + 85));
    CHECK(shows(sprites, made.attribute_font, "110", 16 + 224 - 21, 152 + 85 + 18));
    CHECK(shows(sprites, made.label_font, "Trait F", 16 + 52, 152 + 85 + 90));
    CHECK(shows(sprites, made.attribute_font, "15", 16 + 224 - 14, 152 + 85 + 90));

    CHECK(shows(sprites, made.label_font, "Life", 16 + 98, 152 + 547));
    CHECK(shows(sprites, made.value_font, "40/55", 16 + 227 - 30, 152 + 547));
    CHECK(shows(sprites, made.label_font, "Power", 16 + 98, 152 + 565));
    CHECK(shows(sprites, made.value_font, "6/30", 16 + 227 - 24, 152 + 565));
    CHECK(shows(sprites, made.label_font, "Shell", 16 + 270, 152 + 547));
    CHECK(shows(sprites, made.value_font, "21", 16 + 399 - 12, 152 + 547));
    CHECK(shows(sprites, made.label_font, "Deeds", 16 + 270, 152 + 565));
    CHECK(shows(sprites, made.value_font, "12345", 16 + 399 - 30, 152 + 565));

    CHECK(shows(sprites, made.label_font, "Figure A", 16 + 272, 152 + 85));
    CHECK(shows(sprites, made.value_font, "(Lvl 7)  95%", 16 + 444 - 72, 152 + 85));
    CHECK(shows(sprites, made.value_font, "2-9/1-4", 16 + 444 - 42, 152 + 85 + 18));
    CHECK(shows(sprites, made.label_font, "Figure F", 16 + 272, 152 + 85 + 90));
    CHECK(shows(sprites, made.value_font, "15.5%", 16 + 444 - 30, 152 + 85 + 90));
    CHECK(!shows(sprites, made.label_font, "To Spend", 16 + 398 - 32, 152 + 85));
}

TEST_CASE("Steam's equipment window has the points to spend in place of the numbers of the fight, also once none is "
          "left") {
    const auto made = window();
    for (const int points : {0, 12}) {
        CAPTURE(points);
        const auto sprites = sprites_of(state(points));
        CHECK(has(sprites, piece(art, panel_of_points, 258, 224)));
        CHECK(with_texture(sprites, art).size() == 2);
        CHECK(shows(sprites, made.label_font, "To Spend", 16 + 398 - 32, 152 + 85));
        CHECK(shows(sprites, made.value_font, std::to_string(points), 16 + 396 - (points < 10 ? 3 : 6), 152 + 130));
        // Half of 21 is 10.
        CHECK(shows(sprites, made.attribute_font, "10", 16 + 283 - 7, 152 + 85));
        CHECK(shows(sprites, made.attribute_font, "110", 16 + 283 - 10, 152 + 85 + 18));
        CHECK(!shows(sprites, made.label_font, "Figure A", 16 + 272, 152 + 85));
        CHECK(shows(sprites, made.value_font, "40/55", 16 + 227 - 30, 152 + 547));
    }
}

TEST_CASE("the gear that a player of Steam wears stands in two columns of seven slots") {
    CHECK(SteamEquipment::slot_place(0) == Rect{45, 349, 52, 52});
    CHECK(SteamEquipment::slot_place(6) == Rect{45, 349 + 330, 52, 52});
    CHECK(SteamEquipment::slot_place(7) == Rect{434, 349, 52, 52});
    CHECK(SteamEquipment::slot_place(13) == Rect{434, 349 + 330, 52, 52});

    auto worn = state(std::nullopt);
    for (std::size_t i = 0; i < worn.icons.size(); ++i) {
        worn.icons[i] = ui::Region{icons, {2.0F + 54.0F * static_cast<float>(i), 56, 52, 52}};
    }
    const auto near = with_texture(sprites_of(worn), icons);
    const auto wide = with_texture(sprites_of(worn, std::nullopt, 1920, 1080), icons);
    REQUIRE(near.size() == SteamEquipment::slot_count);
    REQUIRE(wide.size() == SteamEquipment::slot_count);
    for (std::size_t i = 0; i < near.size(); ++i) {
        CAPTURE(i);
        const auto place = SteamEquipment::slot_place(i);
        CHECK(near[i] == Sprite{icons, worn.icons[i]->source, place, Filter::Linear});
        // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area of 4:3 starts 240 in.
        CHECK(wide[i].target == Rect{std::round(place.x * 1.125F) + 240, std::round(place.y * 1.0546875F), 59, 55});
    }
    worn.icons[3].reset();
    CHECK(with_texture(sprites_of(worn), icons).size() == SteamEquipment::slot_count - 1);
}

TEST_CASE("the player stands over Steam's equipment window and its slots, as wide as it is high on any screen") {
    auto made = window();
    auto worn = state(std::nullopt);
    worn.icons[0] = ui::Region{icons, {0, 0, 52, 52}};
    const auto last_on = [&](float width, float height) {
        std::vector<Sprite> sprites;
        made.add(sprites, worn, Spot{Kind::Cross}, width, height);
        return sprites.back();
    };
    CHECK(last_on(1280, 1024).texture == art);
    made.figure = {30, 500, 648};
    CHECK(last_on(1280, 1024) == piece(30, {0, 0, 500, 648}, 16, 152));
    // On a wide screen the layout is 1.125 wide and 1.055 high, and begins at 240.
    made.figure = {30, 528, 684};
    const auto wide = last_on(1920, 1080);
    CHECK(wide.source == Rect{0, 0, 528, 684});
    CHECK(wide.target == Rect{std::round(240 + 266 * 1.125F - 264), std::round(152 * 1080.0F / 1024), 528, 684});
}

TEST_CASE("Steam's equipment window lights the slot, the arrow and the cross that the pointer is over") {
    const auto plain = sprites_of(state(3)).size();
    const auto light = [&](const std::optional<Spot>& lit) {
        const auto sprites = sprites_of(state(3), lit);
        return std::vector<Sprite>(sprites.begin() + static_cast<std::ptrdiff_t>(plain), sprites.end());
    };
    CHECK(light(Spot{}).empty());
    CHECK(light(Spot{Kind::Attribute, 2}).empty());
    CHECK(light(Spot{Kind::Cross}) == std::vector{piece(art, {18, 612, 17, 17}, 16 + 446, 152 + 22)});
    const Rect square{90, 63, 50, 50};
    CHECK(has(sprites_of(state(3), Spot{Kind::Slot, 0}), piece(highlight, square, 46, 350)));
    CHECK(has(sprites_of(state(3), Spot{Kind::Slot, 13}), piece(highlight, square, 435, 350 + 330)));
    for (std::size_t i = 0; i < SteamEquipment::attribute_count; ++i) {
        const float y = 152.0F + 69.0F + 18.0F * static_cast<float>(i);
        const auto down = sprites_of(state(3), Spot{Kind::ArrowDown, i});
        CHECK(down.size() == plain + 1);
        CHECK(has(down, piece(art, {238, 608, 30, 25}, 16 + 238, y)));
        CHECK(has(sprites_of(state(3), Spot{Kind::ArrowUp, i}), piece(art, {302, 608, 30, 25}, 16 + 302, y)));
    }
}

TEST_CASE("a press on Steam's equipment window is on a slot, the cross, an attribute, a number or an arrow with a "
          "point") {
    for (const auto& [width, height] : {std::pair{1280.0F, 1024.0F}, std::pair{1920.0F, 1080.0F}}) {
        CAPTURE(width);
        const float across = std::min(width, height * 4.0F / 3.0F) / 1280.0F;
        const float down = height / 1024.0F;
        const float margin = (width - 1280.0F * across) / 2.0F;
        // At `x`, `y` of the layout.
        const auto pressed = [&](const State& state, float x, float y) {
            return SteamEquipment::pressed(state, x * across + margin, y * down, width, height);
        };
        const auto fills = [&](const State& state, const Rect& place, const Spot& spot) {
            CHECK(pressed(state, place.x + 0.5F, place.y + 0.5F) == spot);
            CHECK(pressed(state, place.x + place.width - 0.5F, place.y + place.height - 0.5F) == spot);
        };
        auto spent = state(0);
        for (auto& attribute : spent.attributes) {
            attribute.put_in = 1;
        }
        const auto fight = state(std::nullopt);
        for (const auto& shown : {fight, state(2), spent}) {
            for (std::size_t i = 0; i < SteamEquipment::slot_count; ++i) {
                const auto place = SteamEquipment::slot_place(i);
                fills(shown, place, {Kind::Slot, i});
                CHECK(pressed(shown, place.x + 26.0F, place.y + 53.5F) == Spot{});
            }
            fills(shown, {16 + 446, 152 + 22, 17, 17}, {Kind::Cross});
            CHECK(pressed(shown, 16.5F, 152.5F) == Spot{});
            CHECK(pressed(shown, 515.5F, 749.5F) == Spot{});
            CHECK(!pressed(shown, 15.0F, 400.0F));
            CHECK(!pressed(shown, 517.0F, 400.0F));
            CHECK(!pressed(shown, 200.0F, 151.0F));
            CHECK(!pressed(shown, 200.0F, 751.0F));
        }
        for (std::size_t i = 0; i < SteamEquipment::attribute_count; ++i) {
            CAPTURE(i);
            const float y = 152.0F + 72.0F + 18.0F * static_cast<float>(i);
            const Rect arrow_down{16 + 242, y, 27, 17};
            const Rect arrow_up{16 + 302, y, 27, 17};
            fills(fight, {16 + 52, y, 190, 17}, {Kind::Attribute, i});
            fills(fight, {16 + 272, y, 190, 17}, {Kind::Number, i});
            CHECK(pressed(fight, 16 + 250.0F, y + 8.0F) == Spot{});

            fills(state(2), {16 + 52, y, 190, 17}, {Kind::Attribute, i});
            fills(state(2), arrow_up, {Kind::ArrowUp, i});
            CHECK(pressed(state(2), arrow_down.x + 9.0F, y + 8.0F) == Spot{});
            CHECK(pressed(state(2), 16 + 400.0F, y + 8.0F) == Spot{});
            fills(spent, arrow_down, {Kind::ArrowDown, i});
            CHECK(pressed(spent, arrow_up.x + 9.0F, y + 8.0F) == Spot{});
        }
    }
}

TEST_CASE("Steam's equipment window says what an attribute and a number of the fight are for") {
    ui::SteamItemFrame frame;
    frame.texture = {3, 256, 256};
    frame.white = {4, 1, 1};
    for (std::uint32_t style = 0; style < frame.fonts.size(); ++style) {
        frame.fonts[style] = font_of(30 + style, 6);
    }
    const auto described = [&](const Spot& spot) {
        std::vector<Sprite> sprites;
        window().describe(sprites, spot, frame, 1280, 1024);
        return sprites;
    };
    const auto expected = [&](std::vector<ui::FrameLine> lines) {
        std::vector<Sprite> sprites;
        frame.add(sprites, lines, -1260, -924, 1280, 1024);
        return sprites;
    };
    using Line = ui::FrameLine;
    const auto trait_item =
        expected({{"TRAIT C", Line::Title}, {"one line", Line::Gold}, {"and a second", Line::Gold}});
    CHECK(described({Kind::Attribute, 2}) == trait_item);
    CHECK(described({Kind::ArrowUp, 2}) == trait_item);
    CHECK(described({Kind::ArrowDown, 2}) == trait_item);
    CHECK(described({Kind::Number, 5}) == expected({{"FIGURE F", Line::Title}, {"one line", Line::Gold}}));
    CHECK(described({}).empty());
    CHECK(described({Kind::Cross}).empty());
    CHECK(described({Kind::Slot, 1}).empty());
}
