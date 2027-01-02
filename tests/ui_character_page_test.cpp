#include <doctest/doctest.h>

#include "engine/ui/character_page.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::CharacterPage;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using Kind = CharacterPage::Spot::Kind;
using Spot = CharacterPage::Spot;
using State = CharacterPage::State;

namespace {

constexpr std::uint32_t left_half = 1;
constexpr std::uint32_t right_half = 2;
constexpr std::uint32_t plus = 3;
constexpr std::uint32_t lit_cross = 4;
constexpr std::uint32_t icons = 5;
constexpr std::uint32_t first_attribute_glow = 10;
constexpr std::uint32_t first_skill_glow = 20;
constexpr std::uint32_t first_spark = 40;
constexpr std::uint32_t title_plate = 58;
constexpr std::uint32_t cost_bar = 59;
// The left edge of the right half on a screen of 800 by 600.
constexpr float right = 393.0F;

// Every glyph of a font is 4 wide and moves the pen by `advance`.
ui::Font font_of(std::uint32_t texture, float advance) {
    ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

ui::Region icon(float column, float row, float width, float height) {
    return {icons, {50 * column, 50 * row, width, height}};
}

// Invented words. The sizes of the two halves and of the icons are those of the game, by which it places things.
CharacterPage page() {
    CharacterPage made;
    made.left = {left_half, 183, 455};
    made.right = {right_half, 399, 470};
    made.plus = {plus, 16, 15};
    made.lit_cross = {lit_cross, 20, 20};
    for (std::uint32_t i = 0; i < made.attribute_glow.size(); ++i) {
        made.attribute_glow[i] = {first_attribute_glow + i, 166, 23};
    }
    for (std::uint32_t i = 0; i < made.skill_glow.size(); ++i) {
        made.skill_glow[i] = {first_skill_glow + i, 39, 39};
    }
    made.sparks = {{{first_spark, 8, 8}, {first_spark + 1, 6, 6}}};
    for (int i = 0; i < 6; ++i) {
        const auto column = static_cast<float>(i);
        made.class_icons.push_back({icon(column, 0, 41, 39), icon(column, 1, 41, 39)});
        made.skill_icons.push_back({icon(column, 2, 35, 35), icon(column, 3, 35, 35)});
    }
    for (int i = 0; i < 12; ++i) {
        made.heraldry_icons.push_back(icon(static_cast<float>(i), 4, 25, 36));
    }
    made.gold_frame = icon(9, 2, 35, 35);
    made.label_font = font_of(30, 6);
    made.value_font = font_of(31, 8);
    made.words = {"CRESTS", "TRADES", "RANK", "LEARNT", "LEFT", "MISSING", "HARDINESS"};
    made.races = {"Gnome", "Giant"};
    made.sexes = {"He", "She"};
    made.attributes = {"Arms", "Head", "Hands", "Feet", "Heart", "Word"};
    made.numbers = {"HEALTH", "AIM", "HARM", "HASTE", "WARD", "CHARM"};
    made.groups = {"BLADES", "WALLS", "ODDS", "SPELLS", "LOCKS", "SECRETS"};
    made.resistances = {"SPELL", "HEAT", "STONE", "VENOM", "COLD", "FUMES"};
    made.about_attributes.assign(6, {"Arms", "lifts what is heavy"});
    made.about_classes = {{}, {"Baker", "bakes"}, {"Tinker", "mends"}};
    made.about_skills = {{}, {"Kneading", "of dough"}, {"Whistling", "a tune"}};
    made.about_heraldries.assign(12, {"The Oven", "WARMTH: +2%"});
    return made;
}

ui::ItemFrame description() {
    ui::ItemFrame frame;
    for (std::uint32_t i = 0; i < frame.pieces.size(); ++i) {
        frame.pieces[i] = {50 + i, 20, 20};
    }
    frame.white = {60, 1, 1};
    frame.text_font = font_of(61, 6);
    frame.cost_font = font_of(62, 5);
    frame.cost_word = "ASKS";
    return frame;
}

State state() {
    State shown;
    shown.race = 1;
    shown.is_female = true;
    shown.attributes = {{{31, 28, 400, true}, {12, 12, 900, false}, {20, 20}, {21, 21}, {22, 22}, {23, 23}}};
    shown.numbers = {{{44, 60}, {20, 23}, {5, -10}, {-3, 0}, {8, 7}, {12, 16}}};
    shown.resistances = {{{10, 35}}};
    shown.level = 3;
    shown.experience = 5200;
    shown.points = 640;
    shown.experience_to_next_level = 800;
    shown.classes = {1, -2, 0, 0, 0};
    shown.skills = {{.number = 1, .group = 0, .level = 2, .price = 300, .can_raise = true},
                    {.number = 4, .group = 2, .level = 0, .favoured = true},
                    {.number = 2, .group = 0, .level = 11}};
    return shown;
}

std::vector<Sprite> sprites_of(const CharacterPage& made, const State& shown, float x = -1, float y = -1,
                               float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    made.add(sprites, shown, description(), x, y, width, height);
    return sprites;
}

bool shows(const std::vector<Sprite>& sprites, const Sprite& sprite) {
    return std::ranges::find(sprites, sprite) != sprites.end();
}

bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, x, y);
    return !std::ranges::search(sprites, line).empty();
}

std::vector<Sprite> with_texture(const std::vector<Sprite>& sprites, std::uint32_t texture) {
    std::vector<Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found),
                         [&](const Sprite& sprite) { return sprite.texture == texture; });
    return found;
}

Sprite whole(std::uint32_t texture, float x, float y, float width, float height) {
    return {texture, {0, 0, width, height}, {x, y, width, height}, Filter::Nearest};
}

Sprite icon_at(const ui::Region& region, float x, float y) {
    return {region.texture, region.source, {x, y, region.source.width, region.source.height}, Filter::Nearest};
}

} // namespace

TEST_CASE("the left half of the character page has the race, the attributes and the numbers of the player") {
    const auto made = page();
    const auto sprites = sprites_of(made, state());
    REQUIRE(!sprites.empty());
    CHECK(sprites[0] == whole(left_half, 8, 68, 183, 455));
    // Nine letters of 8.
    CHECK(shows(sprites, made.value_font, "GIANT SHE", 104 - 36, 77));
    CHECK(shows(sprites, made.label_font, "Arms", 31, 115));
    CHECK(shows(sprites, made.value_font, "31", 115 - 8, 115));
    CHECK(shows(sprites, made.value_font, "28", 148 - 8, 115));
    CHECK(shows(sprites, made.label_font, "Word", 31, 115 + 5 * 23));
    CHECK(shows(sprites, made.value_font, "CRESTS", 57 - 24, 263));
    CHECK(shows(sprites, made.label_font, "HEALTH", 31, 385));
    CHECK(shows(sprites, made.value_font, "44", 119 - 8, 385));
    CHECK(shows(sprites, made.value_font, "60", 160 - 8, 385));
    CHECK(shows(sprites, made.value_font, "+5", 119 - 8, 385 + 2 * 23));
    CHECK(shows(sprites, made.value_font, "-10", 160 - 12, 385 + 2 * 23));
    CHECK(shows(sprites, made.value_font, "-3", 119 - 8, 385 + 3 * 23));
    CHECK(shows(sprites, made.value_font, "+0", 160 - 8, 385 + 3 * 23));
    CHECK(shows(sprites, made.value_font, "7", 160 - 4, 385 + 4 * 23));

    // Only the attribute that the player can pay has the plus sign and the glow.
    CHECK(with_texture(sprites, plus) == std::vector{whole(plus, 166, 113, 16, 15)});
    CHECK(with_texture(sprites, first_attribute_glow) ==
          std::vector{whole(first_attribute_glow, 20, 109, 166, 23)});
}

TEST_CASE("the character page shows ten heraldries at the most, five in a row") {
    const auto made = page();
    auto shown = state();
    shown.heraldries = 0b1111'1111'1110;
    const auto sprites = sprites_of(made, shown);
    CHECK(shows(sprites, icon_at(made.heraldry_icons[1], 29, 281)));
    CHECK(shows(sprites, icon_at(made.heraldry_icons[5], 29 + 4 * 31, 281)));
    CHECK(shows(sprites, icon_at(made.heraldry_icons[6], 29, 321)));
    CHECK(shows(sprites, icon_at(made.heraldry_icons[10], 29 + 4 * 31, 321)));
    CHECK(std::ranges::none_of(sprites, [&](const Sprite& sprite) {
        return sprite.source == made.heraldry_icons[11].source;
    }));
}

TEST_CASE("the right half of the character page has the level, the classes and the skills by their groups") {
    const auto made = page();
    const auto sprites = sprites_of(made, state());
    CHECK(shows(sprites, whole(right_half, right, 8, 399, 470)));
    CHECK(shows(sprites, made.label_font, "RANK", right + 71 - 12, 24));
    CHECK(shows(sprites, made.value_font, "3", right + 71 - 4, 41));
    CHECK(shows(sprites, made.label_font, "LEARNT", right + 335 - 18, 24));
    CHECK(shows(sprites, made.value_font, "5200", right + 334 - 16, 41));
    CHECK(shows(sprites, made.label_font, "LEFT", right + 45 - 12, 74));
    CHECK(shows(sprites, made.value_font, "640", right + 45 - 12, 91));
    CHECK(shows(sprites, made.label_font, "MISSING", right + 361 - 21, 74));
    CHECK(shows(sprites, made.value_font, "+800", right + 361 - 16, 91));
    CHECK(shows(sprites, made.value_font, "TRADES", right + 203 - 24, 41));

    // The class whose quest is still open is grey.
    CHECK(shows(sprites, icon_at(made.class_icons[0].coloured, right + 88, 68)));
    CHECK(shows(sprites, icon_at(made.class_icons[1].grey, right + 88 + 47, 68)));

    CHECK(shows(sprites, made.value_font, "BLADES", right + 55 - 24, 130));
    CHECK(shows(sprites, made.value_font, "SECRETS", right + 55 - 28, 130 + 5 * 58));
    const auto first = icon_at(made.skill_icons[1].coloured, right + 20, 146);
    const auto second = icon_at(made.skill_icons[2].coloured, right + 20 + 37, 146);
    const auto unlearned = icon_at(made.skill_icons[4].grey, right + 20, 146 + 2 * 58);
    CHECK(shows(sprites, first));
    CHECK(shows(sprites, second));
    CHECK(shows(sprites, unlearned));
    // A level ends 8 before the right edge of its icon.
    CHECK(shows(sprites, made.value_font, "2", right + 20 + 35 - 8 - 8, 146 + 35 - 18));
    CHECK(shows(sprites, made.value_font, "11", right + 57 + 35 - 16 - 8, 146 + 35 - 18));
    // The glow is around the skill that can be raised, and the golden frame on the other that a class favours.
    CHECK(with_texture(sprites, first_skill_glow) == std::vector{whole(first_skill_glow, right + 18, 144, 39, 39)});
    CHECK(shows(sprites, icon_at(made.gold_frame, right + 20, 146 + 2 * 58)));
}

TEST_CASE("the character page is scaled by the height of the screen, and its right half stays at the right edge") {
    const auto made = page();
    const auto sprites = sprites_of(made, state(), -1, -1, 1920, 1080);
    CHECK(sprites[0].filter == Filter::Linear);
    CHECK(sprites[0].target.x == doctest::Approx(8 * 1.8F));
    CHECK(sprites[0].target.height == doctest::Approx(455 * 1.8F));
    const auto halves = with_texture(sprites, right_half);
    REQUIRE(halves.size() == 1);
    // 1,920 over 1.8 is 1,066 and two thirds.
    CHECK(halves[0].target.x == doctest::Approx((1066 - 407) * 1.8F));

    const auto on_cross = made.pressed(state(), (1066 - 407 + 380) * 1.8F, 30 * 1.8F, 1920, 1080);
    CHECK(on_cross == Spot{Kind::Cross});
    CHECK(!made.pressed(state(), right + 380, 30, 1920, 1080));
}

TEST_CASE("a press on the character page raises what glows, and the cross closes it") {
    const auto made = page();
    const auto shown = state();
    const auto pressed = [&](float x, float y) { return made.pressed(shown, x, y, 800, 600); };
    CHECK(pressed(23, 111) == Spot{Kind::Attribute, 0});
    CHECK(pressed(182.9F, 129.9F) == Spot{Kind::Attribute, 0});
    CHECK(!pressed(183, 120));
    CHECK(!pressed(100, 130));
    // The player cannot pay this one, nor this skill, and this one is not for it now.
    CHECK(!pressed(100, 140));
    CHECK(!pressed(right + 60, 150));
    CHECK(!pressed(right + 25, 146 + 2 * 58 + 5));
    CHECK(pressed(right + 25, 150) == Spot{Kind::Skill, 1});
    CHECK(pressed(right + 373, 25) == Spot{Kind::Cross});
    CHECK(!pressed(right + 373 + 23, 25));
    CHECK(!pressed(right + 90, 70));
    CHECK(!pressed(350, 300));
}

TEST_CASE("the character page describes what is under the pointer, with the price of what can be raised") {
    const auto made = page();
    auto shown = state();
    shown.heraldries = 0b1000;
    const auto under = [&](float x, float y) { return made.under(shown, x, y, 800, 600); };
    CHECK(!under(-1, -1));
    CHECK(!under(350, 300));
    CHECK(under(100, 140) == Spot{Kind::Attribute, 1});
    CHECK(under(30, 285) == Spot{Kind::Heraldry, 3});
    CHECK(under(right + 90 + 47, 70) == Spot{Kind::Class, 2});
    CHECK(under(right + 60, 150) == Spot{Kind::Skill, 2});
    CHECK(under(10, 10) == Spot{Kind::Corner});

    const auto frame = description();
    CHECK(with_texture(sprites_of(made, shown), title_plate).empty());
    // Beside the left half, at the height of the row.
    const auto attribute_sprites = sprites_of(made, shown, 100, 140);
    CHECK(shows(attribute_sprites, frame.text_font, "lifts what is heavy", 201 + 16 + 78 - 57, 134 + 22));
    CHECK(with_texture(attribute_sprites, cost_bar).size() == 1);
    CHECK(shows(attribute_sprites, frame.text_font, "900", 201 + 16 + 78 - 10 + 102 - 9, 134 + 22 + 16 + 5));
    // A heraldry has no price. A line with a colon ends its first part where the others do.
    const auto heraldry_sprites = sprites_of(made, shown, 30, 285);
    CHECK(shows(heraldry_sprites, frame.text_font, "WARMTH: +2%", 201 + 16, 281 + 22));
    CHECK(with_texture(heraldry_sprites, cost_bar).empty());
    // Those of the classes and the skills are over the lower edge of the right half.
    const auto class_sprites = sprites_of(made, shown, right + 90, 70);
    CHECK(shows(class_sprites, frame.text_font, "Baker", 419 + 16 + 78 - 15, 490 - 3));
    const auto skill_sprites = sprites_of(made, shown, right + 25, 150);
    CHECK(shows(skill_sprites, frame.text_font, "300", 419 + 16 + 78 - 10 + 102 - 9, 490 + 22 + 16 + 5));
    CHECK(shows(sprites_of(made, shown, 10, 10), frame.text_font, "SPELL: 35% (10%)", 12 + 16, 202 + 22));
    CHECK(shows(sprites_of(made, shown, right + 380, 30), whole(lit_cross, right + 374, 26, 20, 20)));
    // The skill 4 has no description.
    CHECK(with_texture(sprites_of(made, shown, right + 25, 146 + 2 * 58 + 5), title_plate).empty());
}

TEST_CASE("the glow of the character page is a loop of its bitmaps, 66 ms each") {
    auto made = page();
    const auto shown = state();
    made.advance(0.07F);
    CHECK(with_texture(sprites_of(made, shown), first_attribute_glow + 1).size() == 1);
    CHECK(with_texture(sprites_of(made, shown), first_skill_glow + 1).size() == 1);
    made.advance(0.066F * 8);
    CHECK(with_texture(sprites_of(made, shown), first_attribute_glow + 1).size() == 1);
    CHECK(with_texture(sprites_of(made, shown), first_skill_glow + 9).size() == 1);
}

TEST_CASE("the glow of an attribute is ahead of that of the one before it, and so is that of a skill in the order") {
    auto shown = state();
    for (auto& attribute : shown.attributes) {
        attribute.can_raise = true;
    }
    shown.skills = {{.number = 1, .can_raise = true}, {.number = 2, .place = 2, .can_raise = true}};
    const auto sprites = sprites_of(page(), shown);
    constexpr std::array<std::uint32_t, 6> ahead{0, 3, 6, 1, 4, 7};
    for (std::uint32_t i = 0; i < ahead.size(); ++i) {
        CAPTURE(i);
        CHECK(with_texture(sprites, first_attribute_glow + ahead[i]) ==
              std::vector{whole(first_attribute_glow + ahead[i], 20, 109 + 23 * static_cast<float>(i), 166, 23)});
    }
    CHECK(with_texture(sprites, first_skill_glow).size() == 1);
    CHECK(with_texture(sprites, first_skill_glow + 1).size() == 1);
}

TEST_CASE("sparks fly for a moment from what was raised") {
    auto made = page();
    const auto shown = state();
    const auto sparks = [&] {
        auto found = with_texture(sprites_of(made, shown), first_spark);
        const auto later = with_texture(sprites_of(made, shown), first_spark + 1);
        found.insert(found.end(), later.begin(), later.end());
        return found;
    };
    CHECK(sparks().empty());
    made.throw_sparks({Kind::Skill, 2}, shown, 800, 600);
    REQUIRE(sparks().size() == 48);
    for (const auto& spark : sparks()) {
        CHECK(spark.target.x == doctest::Approx(right + 57 + 11).epsilon(0.01));
        CHECK(spark.colour[3] > 0.8F);
    }
    made.advance(0.1F);
    CHECK(sparks().size() == 53);
    // The first of them come from the whole width of a row.
    made.throw_sparks({Kind::Attribute, 1}, shown, 800, 600);
    const auto [first, last] = std::ranges::minmax(sparks(), {}, [](const Sprite& spark) { return spark.target.x; });
    CHECK(first.target.x > 101.0F - 85.0F);
    CHECK(last.target.x < 101.0F + 85.0F);
    CHECK(last.target.x - first.target.x > 80.0F);
    for (int i = 0; i < 5; ++i) {
        made.advance(0.1F);
    }
    CHECK(!sparks().empty());
    CHECK(with_texture(sprites_of(made, shown), first_spark).empty());
    for (int i = 0; i < 12; ++i) {
        made.advance(0.1F);
    }
    CHECK(sparks().empty());
}
