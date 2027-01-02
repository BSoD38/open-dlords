#include <doctest/doctest.h>

#include "engine/ui/steam_classes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Rect;
using ui::Sprite;
using ui::SteamClasses;
using Kind = SteamClasses::Spot::Kind;
using Spot = SteamClasses::Spot;
using State = SteamClasses::State;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t grey_art = 2;
constexpr std::uint32_t heraldry_art = 3;
constexpr std::uint32_t frame_art = 4;
constexpr std::uint32_t frame_white = 5;
constexpr std::uint32_t first_frame_font = 20;
constexpr Rect skill_box{946, 256, 37, 41};
constexpr Rect lit_cross{612, 285, 17, 17};
constexpr std::size_t class_group = SteamClasses::group_count;

// Every glyph of a font is 4 wide and moves the pen by `advance`.
ui::Font font_of(std::uint32_t texture, float advance) {
    ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

// Invented words.
SteamClasses window() {
    SteamClasses made;
    made.texture = {art, 1024, 768};
    made.grey = {grey_art, 1024, 768};
    made.heraldry_icons = {heraldry_art, 512, 512};
    made.name_font = font_of(10, 9);
    made.label_font = font_of(11, 6);
    made.title_font = font_of(12, 8);
    made.points_font = font_of(13, 7);
    made.level_font = font_of(14, 5);
    made.words = {"CRESTS",          "TO SPEND",           "RANK: %d",     "%cLEARNT: %d%c%d (%d%c)", "%cthe art of %s",
                  "%cgives rank %d", "%cadds %d%c%d (%d%c)", "to become %s", "a %s"};
    made.groups = {"BLADES", "WALLS", "SPELLS", "LOCKS", "ODDS"};
    for (int number = 0; number < 43; ++number) {
        made.classes.push_back("TRADE " + std::to_string(number));
    }
    for (int number = 0; number < 57; ++number) {
        made.skills.push_back("KNACK " + std::to_string(number));
        made.about_skills.push_back({"helps with work", "of kind " + std::to_string(number)});
    }
    for (int number = 0; number < 40; ++number) {
        made.heraldries.push_back("SIGN " + std::to_string(number));
        made.about_heraldries.push_back({"LUCK: +" + std::to_string(number) + "%"});
    }
    return made;
}

ui::SteamItemFrame frame() {
    ui::SteamItemFrame made;
    made.texture = {frame_art, 256, 256};
    made.white = {frame_white, 1, 1};
    for (std::uint32_t style = 0; style < made.fonts.size(); ++style) {
        made.fonts[style] = font_of(first_frame_font + style, 6);
    }
    return made;
}

State one_class_state() {
    State state;
    state.heading = {"Mira", "Lvl 1 - Gnome Baker"};
    state.classes = {3, 0, 0, 0, 0};
    state.points = 0;
    state.skills = {{.number = 2, .group = 0, .level = 1, .experience_for_next_level = 100},
                    {.number = 12, .group = 1, .level = 1, .experience_for_next_level = 100},
                    {.number = 40, .group = 4, .level = 0, .experience_for_next_level = 100}};
    return state;
}

State five_class_state() {
    State state;
    state.heading = {"Mira Longname", "Lvl 30 - Gnome Baker"};
    state.classes = {1, 9, -14, 42, 7};
    state.points = 125;
    state.skills = {
        {.number = 1, .group = 0, .level = 30, .experience_for_next_level = 3000},
        {.number = 8,
         .group = class_group,
         .class_place = 0,
         .level = 4,
         .experience = 1,
         .experience_for_next_level = 400},
        {.number = 2, .group = 0, .level = 12, .experience = 600, .experience_for_next_level = 1200},
        {.number = 23, .group = class_group, .class_place = 4, .level = 0, .experience_for_next_level = 80},
        {.number = 24,
         .group = class_group,
         .class_place = 4,
         .level = 2,
         .experience = 199,
         .experience_for_next_level = 200},
        {.number = 11, .group = 1, .level = 3, .experience = 100, .experience_for_next_level = 240},
        {.number = 18, .group = 2, .level = 1, .experience = 30, .experience_for_next_level = 100},
        {.number = 27, .group = 3, .level = 1, .experience = 0, .experience_for_next_level = 100},
        {.number = 32, .group = 4, .level = 5, .experience = 50, .experience_for_next_level = 750}};
    state.heraldries = 0b1000'0000'0000'0101;
    return state;
}

std::vector<Sprite> sprites_of(const State& state, const std::optional<Spot>& lit = std::nullopt, float width = 1280,
                               float height = 1024) {
    std::vector<Sprite> sprites;
    window().add(sprites, state, lit, width, height);
    return sprites;
}

std::vector<Rect> places_of(const std::vector<Sprite>& sprites, std::uint32_t texture, const Rect& source) {
    std::vector<Rect> places;
    for (const auto& sprite : sprites) {
        if (sprite.texture == texture && sprite.source == source) {
            places.push_back(sprite.target);
        }
    }
    return places;
}

// Whether `sprites` has `text` in `font`, with its pen starting at `x`, `y`.
bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, x, y);
    return !std::ranges::search(sprites, line).empty();
}

// The texts of `sprites` in the fonts of the frame, one for each line, each with the style of its font before it.
std::vector<std::pair<ui::FrameLine::Style, std::string>> described(const std::vector<Sprite>& sprites) {
    std::vector<std::pair<ui::FrameLine::Style, std::string>> lines;
    float line_y = -1;
    float pen = 0;
    for (const auto& sprite : sprites) {
        if (sprite.texture < first_frame_font) {
            continue;
        }
        if (sprite.target.y != line_y) {
            lines.emplace_back(static_cast<ui::FrameLine::Style>(sprite.texture - first_frame_font), "");
            line_y = sprite.target.y;
            pen = sprite.target.x;
        }
        // A glyph is there for each character code, the space too.
        CHECK(sprite.target.x == pen);
        pen += 6;
        lines.back().second += static_cast<char>(sprite.source.x);
    }
    return lines;
}

std::vector<std::pair<ui::FrameLine::Style, std::string>> description_of(const State& state, const Spot& spot) {
    std::vector<Sprite> sprites;
    window().describe(sprites, state, spot, frame(), 1280, 1024);
    return described(sprites);
}

using Places = std::vector<Rect>;
using Lines = std::vector<std::pair<ui::FrameLine::Style, std::string>>;

} // namespace

TEST_CASE("Steam's window of the classes has the name of the player, its classes, its points and the five groups") {
    const auto made = window();
    const auto sprites = sprites_of(one_class_state());
    CHECK(places_of(sprites, art, {0, 0, 562, 635}) == Places{{16, 152, 562, 635}});
    // Both lines start half of the width of the name before 122.
    CHECK(shows(sprites, made.name_font, "Mira", 122 - 18, 186));
    CHECK(shows(sprites, made.label_font, "Lvl 1 - Gnome Baker", 122 - 18, 203));
    CHECK(shows(sprites, made.title_font, "Trade 3", 101 - 28, 245));
    CHECK(places_of(sprites, art, {612 + 2 * 54, 320, 52, 52}) == Places{{77, 259, 52, 52}});
    CHECK(shows(sprites, made.label_font, "To Spend", 202 - 24, 398));
    CHECK(places_of(sprites, art, {895, 256, 36, 28}) == Places{{254, 380, 36, 28}});
    CHECK(shows(sprites, made.points_font, "0", 270 - 3, 397));
    CHECK(shows(sprites, made.title_font, "Blades", 56, 445));
    CHECK(shows(sprites, made.title_font, "Walls", 56, 495));
    CHECK(shows(sprites, made.title_font, "Spells", 56, 545));
    CHECK(shows(sprites, made.title_font, "Locks", 56, 595));
    CHECK(shows(sprites, made.title_font, "Odds", 56, 645));
    CHECK(shows(sprites, made.title_font, "Crests", 56, 723));
    CHECK(std::ranges::count(sprites, grey_art, &Sprite::texture) == 0);
    CHECK(std::ranges::count(sprites, heraldry_art, &Sprite::texture) == 0);

    CHECK(places_of(sprites, art, lit_cross).empty());
    CHECK(places_of(sprites_of(one_class_state(), Spot{Kind::Cross}), art, lit_cross) == Places{{522, 184, 17, 17}});
}

TEST_CASE("Steam's window of the classes shows five of them, and in grey the one whose quest is open") {
    const auto made = window();
    const auto sprites = sprites_of(five_class_state());
    CHECK(places_of(sprites, art, {612, 320, 52, 52}) == Places{{77, 259, 52, 52}});
    CHECK(places_of(sprites, art, {612 + 54, 374, 52, 52}) == Places{{173, 259, 52, 52}});
    CHECK(places_of(sprites, grey_art, {612 + 6 * 54, 374, 52, 52}) == Places{{269, 259, 52, 52}});
    CHECK(places_of(sprites, art, {612 + 6 * 54, 320 + 5 * 54, 52, 52}) == Places{{365, 259, 52, 52}});
    CHECK(places_of(sprites, art, {612 + 6 * 54, 320, 52, 52}) == Places{{461, 259, 52, 52}});
    CHECK(std::ranges::count(sprites, grey_art, &Sprite::texture) == 1);
    CHECK(shows(sprites, made.title_font, "Trade 14", 101 + 192 - 32, 245));
    CHECK(shows(sprites, made.points_font, "125", 270 - 10, 397));
}

TEST_CASE("Steam's window of the classes has the skills of a group side by side, and those of a class under it") {
    const auto made = window();
    const auto sprites = sprites_of(five_class_state());
    CHECK(places_of(sprites, art, skill_box) ==
          Places{{157, 420, 37, 41}, {65, 321, 37, 41}, {194, 420, 37, 41}, {449, 321, 37, 41}, {489, 321, 37, 41},
                 {157, 470, 37, 41}, {157, 520, 37, 41}, {157, 570, 37, 41}, {157, 620, 37, 41}});
    const auto icon = [&](float column, float row) {
        return places_of(sprites, art, {614 + 37 * column, 4 + 37 * row, 29, 29});
    };
    CHECK(icon(1, 0) == Places{{161, 424, 29, 29}});
    CHECK(icon(8, 0) == Places{{69, 325, 29, 29}});
    CHECK(icon(1, 2) == Places{{453, 325, 29, 29}});
    CHECK(icon(10, 2) == Places{{161, 624, 29, 29}});
    // The level ends 29 across and stands 29 down, also at 0.
    CHECK(shows(sprites, made.level_font, "30", 157 + 29 - 10, 449));
    CHECK(shows(sprites, made.level_font, "4", 65 + 29 - 5, 350));
    CHECK(shows(sprites, made.level_font, "0", 449 + 29 - 5, 350));
}

TEST_CASE("the bar of a skill in Steam is a pixel longer than its share of the next level, and none without any") {
    const auto sprites = sprites_of(five_class_state());
    Places bars;
    for (const auto& sprite : sprites) {
        if (sprite.texture == art && sprite.source.x == 950) {
            CHECK(sprite.source == Rect{950, 301, sprite.target.width, 2});
            bars.push_back(sprite.target);
        }
    }
    // 1 of 400, 600 of 1200, 199 of 200, 100 of 240, 30 of 100 and 50 of 750, of a width of 29.
    CHECK(bars == Places{{69, 357, 1, 2}, {198, 456, 15, 2}, {493, 357, 29, 2}, {161, 506, 13, 2},
                         {161, 556, 9, 2}, {161, 656, 2, 2}});
}

TEST_CASE("Steam's window of the classes shows 22 heraldries at the most, 11 in a row") {
    const auto places_with = [](std::uint64_t heraldries) {
        auto state = one_class_state();
        state.heraldries = heraldries;
        Places places;
        for (const auto& sprite : sprites_of(state)) {
            if (sprite.texture == heraldry_art) {
                places.push_back(sprite.target);
            }
        }
        return places;
    };
    CHECK(places_with(0).empty());
    CHECK(places_with(1) == Places{{157, 680, 35, 44}});
    const auto all = places_with((std::uint64_t{1} << 40) - 1);
    REQUIRE(all.size() == 22);
    CHECK(all[10] == Rect{157 + 340, 680, 35, 44});
    CHECK(all[11] == Rect{157, 723, 35, 44});
    CHECK(all[21] == Rect{157 + 340, 723, 35, 44});

    const auto sprites = sprites_of(five_class_state());
    CHECK(places_of(sprites, heraldry_art, {2, 2, 35, 44}) == Places{{157, 680, 35, 44}});
    CHECK(places_of(sprites, heraldry_art, {2 + 2 * 36, 2, 35, 44}) == Places{{191, 680, 35, 44}});
    CHECK(places_of(sprites, heraldry_art, {2 + 36, 48, 35, 44}) == Places{{225, 680, 35, 44}});
}

TEST_CASE("Steam's window of the classes stays over the middle 4:3 of a wide screen") {
    // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area starts 240 pixels in.
    const auto sprites = sprites_of(five_class_state(), std::nullopt, 1920, 1080);
    CHECK(places_of(sprites, art, {0, 0, 562, 635}) == Places{{258, 160, 632, 670}});
    CHECK(places_of(sprites, art, skill_box).front() == Rect{std::round(157 * 1.125F) + 240, 443, 42, 43});
}

TEST_CASE("a press on Steam's window of the classes is on the cross, a class, a skill or a heraldry") {
    auto state = five_class_state();
    state.heraldries = (std::uint64_t{1} << 40) - 1;
    for (const auto& [width, height] : {std::pair{1280.0F, 1024.0F}, std::pair{1920.0F, 1080.0F}}) {
        CAPTURE(width);
        const float across = height * 4.0F / 3.0F < width ? height * 4.0F / 3.0F / 1280.0F : width / 1280.0F;
        const float margin = (width - 1280.0F * across) / 2.0F;
        // At `x`, `y` of the layout.
        const auto pressed = [&](float x, float y) {
            return SteamClasses::pressed(state, x * across + margin, y * height / 1024.0F, width, height);
        };
        // Whether `spot` alone is all over `place` and not beside its lower right corner.
        const auto check = [&](const Spot& spot, const Rect& place) {
            CAPTURE(spot.number);
            CHECK(pressed(place.x + 1.5F, place.y + 0.5F) == spot);
            CHECK(pressed(place.x + place.width - 0.5F, place.y + place.height - 0.5F) == spot);
            CHECK(pressed(place.x + place.width + 0.5F, place.y + place.height + 0.5F) != spot);
        };
        check({Kind::Cross}, {522, 184, 17, 17});
        check({Kind::Class, 1}, {77, 259, 52, 52});
        check({Kind::Class, 14}, {269, 259, 52, 52});
        check({Kind::Class, 7}, {461, 259, 52, 52});
        check({Kind::Skill, 1}, {157, 420, 37, 41});
        check({Kind::Skill, 2}, {194, 420, 37, 41});
        check({Kind::Skill, 8}, {65, 321, 37, 41});
        check({Kind::Skill, 23}, {449, 321, 37, 41});
        check({Kind::Skill, 24}, {489, 321, 37, 41});
        check({Kind::Skill, 11}, {157, 470, 37, 41});
        check({Kind::Skill, 18}, {157, 520, 37, 41});
        check({Kind::Skill, 27}, {157, 570, 37, 41});
        check({Kind::Skill, 32}, {157, 620, 37, 41});
        // A heraldry covers a pixel of the next one across and of the one below it, which is its own.
        check({Kind::Heraldry, 0}, {157, 680, 35, 44});
        check({Kind::Heraldry, 10}, {157 + 340, 680, 35, 44});
        check({Kind::Heraldry, 21}, {157 + 340, 724, 35, 43});
        CHECK(!pressed(300, 560));
        CHECK(!pressed(231.5F, 440));
        CHECK(!pressed(5, 600));
    }
    CHECK(!SteamClasses::pressed(one_class_state(), 180, 280, 1280, 1024));
}

TEST_CASE("Steam's window describes a class by its name, and by its quest while that is open") {
    using Style = ui::FrameLine::Style;
    CHECK(description_of(five_class_state(), {Kind::Class, 9}) == Lines{{Style::Title, "A Trade 9"}});
    CHECK(description_of(five_class_state(), {Kind::Class, 14}) == Lines{{Style::Title, "To Become Trade 14"}});
    CHECK(description_of(five_class_state(), {Kind::Cross}).empty());
}

TEST_CASE("Steam's window describes a heraldry and a skill, with what the next point does to the skill") {
    using Style = ui::FrameLine::Style;
    const auto state = five_class_state();
    CHECK(description_of(state, {Kind::Heraldry, 15}) ==
          Lines{{Style::GoldTitle, "Sign 15"}, {Style::Plain, "Luck: +15%"}});
    const auto about = [&](std::size_t number, const char* rank, const char* learnt, const char* next) {
        CHECK(description_of(state, {Kind::Skill, number}) ==
              Lines{{Style::Title, "The Art Of Knack " + std::to_string(number)},
                    {Style::Gold, "helps with work"},
                    {Style::Gold, "of kind " + std::to_string(number)},
                    {Style::Plain, rank},
                    {Style::Gold, learnt},
                    {Style::Green, next}});
    };
    about(2, "Rank: 12", "Learnt: 600/1200 (50%)", "Adds 700/1200 (58%)");
    about(24, "Rank: 2", "Learnt: 199/200 (99%)", "Gives Rank 3");
    about(23, "Rank: 0", "Learnt: 0/80 (0%)", "Gives Rank 1");
    // The words of the game say so where a point is just enough.
    about(27, "Rank: 1", "Learnt: 0/100 (0%)", "Adds 100/100 (100%)");
    // One that the window does not show.
    CHECK(description_of(state, {Kind::Skill, 3}).empty());
}

TEST_CASE("the descriptions of Steam's window end at 1260, 899 of the layout") {
    std::vector<Sprite> sprites;
    window().describe(sprites, five_class_state(), {Kind::Class, 1}, frame(), 1280, 1024);
    REQUIRE(!sprites.empty());
    float right = 0;
    float bottom = 0;
    for (const auto& sprite : sprites) {
        if (sprite.texture == frame_white) {
            right = std::max(right, sprite.target.x + sprite.target.width);
            bottom = std::max(bottom, sprite.target.y + sprite.target.height);
        }
    }
    // The black ends 10 above the lower edge.
    CHECK(right == 1260.0F);
    CHECK(bottom == 889.0F);
}
