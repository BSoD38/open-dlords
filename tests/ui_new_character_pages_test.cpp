#include <doctest/doctest.h>

#include "engine/ui/new_character_pages.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using Pages = ui::NewCharacterPages;
using Kind = Pages::Spot::Kind;
using Spot = Pages::Spot;
using Step = Pages::Step;
using State = Pages::State;
using OnPage = ui::CharacterPage::Spot::Kind;

namespace {

constexpr std::uint32_t middle = 3;
constexpr std::uint32_t button = 4;
constexpr std::uint32_t left_arrow = 5;
constexpr std::uint32_t right_arrow = 6;
constexpr std::uint32_t white = 7;
constexpr std::uint32_t icons = 8;
constexpr std::uint32_t first_arrow_glow = 10;
constexpr std::uint32_t first_attribute_glow = 20;
constexpr std::uint32_t first_skill_glow = 30;
constexpr std::uint32_t spark = 45;
constexpr std::uint32_t first_piece = 50;

// Invented words. The sizes are those of the art of the game.
Pages pages() {
    Pages made;
    auto& page = made.page;
    page.left = {1, 183, 455};
    page.right = {2, 399, 470};
    page.plus = {9, 16, 15};
    page.lit_cross = {70, 20, 20};
    for (std::uint32_t i = 0; i < page.attribute_glow.size(); ++i) {
        page.attribute_glow[i] = {first_attribute_glow + i, 166, 23};
        made.arrow_glow[i] = {first_arrow_glow + i, 166, 23};
    }
    for (std::uint32_t i = 0; i < page.skill_glow.size(); ++i) {
        page.skill_glow[i] = {first_skill_glow + i, 39, 39};
    }
    page.sparks = {{{spark, 8, 8}, {spark + 1, 6, 6}}};
    page.class_icons.assign(4, {{icons, {0, 0, 41, 39}}, {icons, {0, 50, 41, 39}}});
    page.skill_icons.assign(3, {{icons, {50, 0, 35, 35}}, {icons, {50, 50, 35, 35}}});
    for (int i = 0; i < 7; ++i) {
        page.heraldry_icons.push_back({icons, {100.0F + 30.0F * static_cast<float>(i), 0, 25, 36}});
    }
    page.label_font = font_of(60, 6);
    page.value_font = font_of(61, 8);
    page.about_attributes.assign(6, {"Arms", "lift"});
    page.about_classes = {{}, {"Baker", "bakes"}, {"Tinker", "mends"}};
    page.about_skills = {{}, {"Kneading", "dough"}};
    page.about_heraldries.assign(7, {"The Oven", "warm"});
    made.status_bar.name_font = font_of(62, 7);
    made.middle = {middle, 178, 486};
    made.button = {button, 174, 23};
    made.left_arrow = {left_arrow, 16, 15};
    made.right_arrow = {right_arrow, 16, 15};
    made.white = {white, 1, 1};
    made.buttons = {"BACK", "ON", "GO", "NEW", "OUT"};
    made.rows = {"KIN", "TRADE", "LEFT", "HIDE", "LOCKS", "DYE"};
    made.right_handed = "RIGHT";
    made.help = {{{}, {"PICK", "A LOOK"}, {"BUY"}, {"PICK ONE"}, {"TYPE"}, {"DONE"}}};
    return made;
}

ui::ItemFrame frame() {
    ui::ItemFrame made;
    for (std::uint32_t i = 0; i < made.pieces.size(); ++i) {
        made.pieces[i] = {first_piece + i, 20, 20};
    }
    made.white = {71, 1, 1};
    made.text_font = font_of(63, 6);
    made.cost_font = font_of(64, 5);
    return made;
}

State at(Step step) {
    State state{.step = step, .heraldries = {0, 1, 2, 3, 4}};
    state.hero.attributes[0].can_raise = true;
    state.hero.classes[0] = 2;
    state.hero.skills = {{.number = 1, .price = 300, .can_raise = true}};
    return state;
}

std::vector<ui::Sprite> sprites_of(const Pages& made, const State& state, std::optional<Spot> lit = {},
                                   float width = 800, float height = 600) {
    std::vector<ui::Sprite> sprites;
    made.add(sprites, state, lit, frame(), 0.0, width, height);
    return sprites;
}

std::optional<Spot> pressed(const State& state, float x, float y) { return pages().pressed(state, x, y, 800, 600); }

} // namespace

TEST_CASE("each step of the new character of the Collector's Edition has its own buttons, from the left") {
    const auto made = pages();
    const auto numbers_of = [&](const State& state) {
        std::vector<std::size_t> numbers;
        for (int place = 0; place < 4; ++place) {
            const auto spot = made.pressed(state, 17.0F + 192.0F * static_cast<float>(place), 572.0F, 800, 600);
            if (spot) {
                CHECK(spot->kind == Kind::Button);
                numbers.push_back(spot->number);
            }
        }
        CHECK(with_texture(sprites_of(made, state), button).size() == numbers.size());
        return numbers;
    };
    using Numbers = std::vector<std::size_t>;
    auto first = at(Step::LastHero);
    CHECK(numbers_of(first) == Numbers{Pages::MakeNew, Pages::Exit});
    first.has_last_hero = true;
    CHECK(numbers_of(first) == Numbers{Pages::Play, Pages::MakeNew, Pages::Exit});
    CHECK(numbers_of(at(Step::Looks)) == Numbers{Pages::GoBack, Pages::Continue});
    CHECK(numbers_of(at(Step::Points)) == Numbers{Pages::GoBack, Pages::Continue});
    CHECK(numbers_of(at(Step::Heraldry)) == Numbers{Pages::GoBack});
    CHECK(numbers_of(at(Step::Name)) == Numbers{Pages::GoBack, Pages::Continue});
    CHECK(numbers_of(at(Step::Result)) == Numbers{Pages::GoBack, Pages::Play});

    const auto sprites = sprites_of(made, at(Step::Result));
    CHECK(with_texture(sprites, button) == std::vector{whole(made.button, 16, 550), whole(made.button, 208, 550)});
    CHECK(shows(sprites, made.page.label_font, "GO", 208 + 87 - 6, 555));
}

TEST_CASE("the arrows of a new character of the Collector's Edition are there in the step of the looks, and those of "
          "the hair answer for a race with hair alone") {
    const auto made = pages();
    auto state = at(Step::Looks);
    CHECK(pressed(state, 217, 384) == Spot{Kind::Previous, Pages::Race});
    CHECK(pressed(state, 359, 384 + 23) == Spot{Kind::Next, Pages::Class});
    CHECK(pressed(state, 359, 384 + 5 * 23) == Spot{Kind::Next, Pages::HairColour});
    CHECK(!pressed(state, 300, 384));
    CHECK(!pressed(at(Step::Points), 217, 384));

    auto sprites = sprites_of(made, state);
    CHECK(with_texture(sprites, left_arrow).size() == 6);
    CHECK(with_texture(sprites, right_arrow).back() == whole(made.right_arrow, 358, 383 + 5 * 23));
    // Each row is three bitmaps ahead of the one above.
    CHECK(with_texture(sprites, first_arrow_glow) == std::vector{whole(made.arrow_glow[0], 212, 379)});
    CHECK(with_texture(sprites, first_arrow_glow + 3) == std::vector{whole(made.arrow_glow[3], 212, 379 + 23)});
    CHECK(shows(sprites, made.page.label_font, "LEFT", 294 - 12, 431));
    CHECK(shows(sprites, made.page.label_font, "DYE", 294 - 9, 500));

    state.has_hair = false;
    state.is_right_handed = true;
    sprites = sprites_of(made, state);
    CHECK(!pressed(state, 359, 384 + 4 * 23));
    CHECK(pressed(state, 359, 384 + 3 * 23) == Spot{Kind::Next, Pages::Skin});
    CHECK(with_texture(sprites, left_arrow).size() == 6);
    CHECK(with_texture(sprites, first_arrow_glow + 4).empty());
    CHECK(shows(sprites, made.page.label_font, "RIGHT", 294 - 15, 431));
    CHECK(!shows(sprites, made.page.label_font, "DYE", 294 - 9, 500));
}

TEST_CASE("the two halves of a new character of the Collector's Edition sell points in the step of the points alone") {
    const auto made = pages();
    const Spot arms{Kind::Page, 0, {OnPage::Attribute, 0}};
    const Spot kneading{Kind::Page, 0, {OnPage::Skill, 1}};
    const Spot cross{Kind::Page, 0, {OnPage::Cross}};
    for (std::size_t i = 0; i < Pages::step_count; ++i) {
        const auto step = static_cast<Step>(i);
        CAPTURE(i);
        const auto state = at(step);
        const bool sells = step == Step::Points;
        CHECK((pressed(state, 100, 120) == arms) == sells);
        CHECK((pressed(state, 430, 160) == kneading) == sells);
        CHECK((pressed(state, 775, 35) == cross) == (step != Step::Name));
        const auto sprites = sprites_of(made, state);
        CHECK(with_texture(sprites, first_attribute_glow).empty() != sells);
        CHECK(with_texture(sprites, first_skill_glow).empty() != sells);
        CHECK(with_texture(sprites, middle) == std::vector{whole(made.middle, 205, 37)});
    }
    auto poor = at(Step::Points);
    poor.hero.attributes[0].can_raise = false;
    CHECK(!pressed(poor, 100, 120));
    CHECK(made.under(poor, 100, 120, 800, 600) == arms);
}

TEST_CASE("the third step of a new character of the Collector's Edition offers the heraldries over the labels") {
    const auto made = pages();
    const auto state = at(Step::Heraldry);
    CHECK(pressed(state, 224, 388) == Spot{Kind::Heraldry, 0});
    CHECK(pressed(state, 224 + 4 * 31, 388) == Spot{Kind::Heraldry, 4});
    CHECK(!pressed(at(Step::Points), 224, 388));
    const auto sprites = sprites_of(made, state, Spot{Kind::Heraldry, 4});
    CHECK(with_texture(sprites, icons).back() == ui::Sprite{icons, {220, 0, 25, 36}, {348, 388, 25, 36}});
    // That around the heraldries and that of the text.
    CHECK(with_texture(sprites, first_piece).size() == 2);
}

TEST_CASE("the help of a new character of the Collector's Edition has a golden edge, and makes room for the text "
          "about a class or a skill") {
    const auto made = pages();
    const auto& font = made.page.value_font;
    const auto shows_the_help = [&](const State& state, std::optional<Spot> lit, std::string_view line) {
        const auto sprites = sprites_of(made, state, lit);
        const bool is_there = shows(sprites, font, line, 800 - 205 - 4.0F * static_cast<float>(line.size()), 514);
        CHECK(with_texture(sprites, white).size() == (is_there ? 4 : 0));
        return is_there;
    };
    CHECK(shows_the_help(at(Step::Looks), {}, "PICK"));
    CHECK(shows(sprites_of(made, at(Step::Looks)), font, "A LOOK", 800 - 205 - 24, 526));
    CHECK(!shows_the_help(at(Step::Looks), Spot{Kind::Next, Pages::Class}, "PICK"));
    CHECK(shows_the_help(at(Step::Looks), Spot{Kind::Next, Pages::Race}, "PICK"));
    CHECK(shows_the_help(at(Step::Points), Spot{Kind::Page, 0, {OnPage::Attribute, 0}}, "BUY"));
    CHECK(!shows_the_help(at(Step::Points), Spot{Kind::Page, 0, {OnPage::Skill, 1}}, "BUY"));
    CHECK(with_texture(sprites_of(made, at(Step::LastHero)), white).empty());
    const auto edge = with_texture(sprites_of(made, at(Step::Result)), white);
    REQUIRE(edge.size() == 4);
    CHECK(edge[0].target == ui::Rect{413, 498, 365, 2});
    CHECK(edge[1].target == ui::Rect{413, 577, 365, 2});
}

TEST_CASE("the name of a new character of the Collector's Edition is typed in the status bar") {
    const auto made = pages();
    auto state = at(Step::Name);
    ui::TypedName typed{.name = "Bo"};
    state.typed = &typed;
    const auto& font = made.status_bar.name_font;
    auto sprites = sprites_of(made, state);
    CHECK(shows(sprites, font, "Bo", 114 - 7, 6));
    CHECK(!shows(sprites, font, "\x03", 114 - 7 + 14 + 1, 6));
    CHECK(with_texture(sprites, white).back().target == ui::Rect{54, 6, 120, 10});
    typed.shows_cursor = true;
    sprites = sprites_of(made, state);
    CHECK(shows(sprites, font, "\x03", 114 - 7 + 14 + 1, 6));
}

TEST_CASE("the sparks of an arrow fly from all along its row") {
    auto made = pages();
    const auto state = at(Step::Looks);
    made.throw_sparks({Kind::Next, Pages::Skin}, state, 800, 600);
    const auto sparks = with_texture(sprites_of(made, state), spark);
    REQUIRE(!sparks.empty());
    for (const auto& each : sparks) {
        CHECK(each.target.x >= 204.0F);
        CHECK(each.target.x <= 376.0F);
        CHECK(each.target.y >= 452.0F);
        CHECK(each.target.y <= 462.0F);
    }
}

TEST_CASE("on a wide screen the right half and the help of a new character keep to the right edge") {
    const auto made = pages();
    const auto state = at(Step::Looks);
    const auto sprites = sprites_of(made, state, {}, 2400, 1200);
    CHECK(with_texture(sprites, 2).front().target.x == 1586.0F);
    CHECK(with_texture(sprites, white).front().target == ui::Rect{2 * (1200 - 387), 2 * 498, 730, 4});
    CHECK(made.pressed(state, 2 * 217, 2 * 384, 2400, 1200) == Spot{Kind::Previous, Pages::Race});
    CHECK(made.pressed(state, 2 * (1200 - 30), 2 * 30, 2400, 1200)->on_page.kind == OnPage::Cross);
}
