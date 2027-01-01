#include <doctest/doctest.h>

#include "engine/ui/steam_spellbook.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Rect;
using ui::Sprite;
using ui::SteamSpellbook;
using Kind = SteamSpellbook::Spot::Kind;
using Spot = SteamSpellbook::Spot;
using State = SteamSpellbook::State;
using Places = std::vector<Rect>;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t highlight = 2;
constexpr ui::Region icon{20, {2, 56, 52, 52}};
constexpr ui::Region grey_icon{21, {2, 56, 52, 52}};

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
SteamSpellbook book() {
    SteamSpellbook made;
    made.texture = {art, 1024.0F, 768.0F};
    made.highlight = {highlight, 256.0F, 128.0F};
    made.name_font = font_of(10, 8.0F);
    made.player_level_font = font_of(11, 5.0F);
    made.title_font = font_of(12, 12.0F);
    made.level_font = font_of(13, 6.0F);
    made.spell_font = font_of(14, 7.0F);
    made.unknown_spell_font = font_of(15, 7.0F);
    made.count_font = font_of(16, 6.0F);
    made.titles = {"SEA", "SKY", "BOG", "HILL", "REST", "BOTTLES"};
    made.level_words = "Step %d Tricks";
    return made;
}

// A page of the second school with a known spell in each column, and an unknown one in the first.
State school() {
    State state;
    state.heading = {"Ada", "Lvl 3 - Newt Cook"};
    state.tab = 1;
    state.page = 2;
    state.spells[0] = {icon, "RAIN OF FROGS", true};
    state.spells[4] = {grey_icon, "WET SOCK", false};
    state.spells[7] = {icon, "HICCUP", true};
    return state;
}

State reagents() {
    State state;
    state.tab = SteamSpellbook::reagents_tab;
    state.reagents.fill({icon, 0});
    state.reagents[5].count = 12;
    return state;
}

std::vector<Sprite> sprites_of(const State& state, const std::optional<Spot>& lit = std::nullopt) {
    std::vector<Sprite> sprites;
    book().add(sprites, state, lit, 1280.0F, 1024.0F);
    return sprites;
}

Places places_of(const std::vector<Sprite>& sprites, std::uint32_t texture, const Rect& source) {
    Places places;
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

} // namespace

TEST_CASE("Steam's spellbook has two levels of a school side by side, with a grey icon for a spell that the player does "
          "not know") {
    const auto made = book();
    const auto shown = sprites_of(school());
    CHECK(places_of(shown, art, {0, 0, 612, 557}) == Places{{16, 152, 612, 557}});
    CHECK(shows(shown, made.name_font, "Ada", 122 - 12, 176));
    CHECK(shows(shown, made.player_level_font, "Lvl 3 - Newt Cook", 122 - 12, 192));
    CHECK(shows(shown, made.title_font, "Sky", 177 - 18, 263));
    CHECK(shows(shown, made.title_font, "Sky", 465 - 18, 263));
    // The third page, and 13 letters.
    CHECK(shows(shown, made.level_font, "Step 5 Tricks", 177 - 39, 281));
    CHECK(shows(shown, made.level_font, "Step 6 Tricks", 465 - 39, 281));

    CHECK(places_of(shown, icon.texture, icon.source) == Places{{70, 329, 52, 52}, {358, 457, 52, 52}});
    CHECK(places_of(shown, grey_icon.texture, icon.source) == Places{{70, 585, 52, 52}});
    CHECK(shows(shown, made.spell_font, "Rain Of Frogs", 132, 342));
    CHECK(shows(shown, made.spell_font, "Hiccup", 420, 470));
    CHECK(shows(shown, made.unknown_spell_font, "Wet Sock", 132, 598));

    // Only the open tab has its coloured icon.
    CHECK(places_of(shown, art, {112, 575, 65, 64}).size() == SteamSpellbook::tab_count);
    CHECK(places_of(shown, art, {530, 586, 44, 44}) == Places{{617, 411, 44, 44}});
    CHECK(places_of(shown, art, {484, 586, 44, 44}) == Places{{617, 343, 44, 44}});
    CHECK(places_of(shown, art, {438, 586, 44, 44}).empty());

    CHECK(places_of(sprites_of(school(), Spot{Kind::PageBack}), art, {255, 594, 45, 40}) == Places{{492, 640, 45, 40}});
    CHECK(places_of(sprites_of(school(), Spot{Kind::PageOn}), art, {300, 594, 45, 40}) == Places{{539, 640, 45, 40}});
    CHECK(places_of(sprites_of(school(), Spot{Kind::Cross}), art, {5, 608, 17, 17}) == Places{{572, 174, 17, 17}});

    auto general = school();
    general.tab = SteamSpellbook::general_tab;
    CHECK(shows(sprites_of(general), made.title_font, "Rest", 177 - 24, 263));
    CHECK(std::ranges::count(sprites_of(general), made.level_font.texture, &Sprite::texture) == 0);
}

TEST_CASE("Steam's spellbook has every reagent, with the number of those that the player has") {
    const auto made = book();
    const auto shown = sprites_of(reagents(), Spot{Kind::Reagent, 24});
    const auto places = places_of(shown, icon.texture, icon.source);
    REQUIRE(places.size() == SteamSpellbook::reagent_count);
    CHECK(places[0] == Rect{65, 298, 52, 52});
    CHECK(places[23] == Rect{236, 583, 52, 52});
    CHECK(places[24] == Rect{353, 298, 52, 52});
    CHECK(shows(shown, made.title_font, "Bottles", 172 - 42, 263));
    // The number of the sixth ends 45 right of its frame.
    CHECK(shows(shown, made.count_font, "12", 62 + 57 + 45 - 12, 295 + 57 + 45));
    CHECK(std::ranges::count(shown, made.count_font.texture, &Sprite::texture) == 2);
    CHECK(places_of(shown, highlight, {90, 63, 50, 50}) == Places{{354, 299, 50, 50}});
}

TEST_CASE("a press on Steam's spellbook is on a tab, a button, a reagent or a spell that the player knows") {
    for (const auto& [width, height] : {std::pair{1280.0F, 1024.0F}, std::pair{1920.0F, 1080.0F}}) {
        CAPTURE(width);
        const float across = height * 4.0F / 3.0F / 1280.0F;
        const auto pressed = [&](const State& state, float x, float y) {
            return SteamSpellbook::pressed(state, width > 1280.0F ? x * across + 240.0F : x, y * height / 1024.0F,
                                           width, height);
        };
        CHECK(pressed(school(), 71, 330) == Spot{Kind::Spell, 0});
        CHECK(pressed(school(), 121, 380) == Spot{Kind::Spell, 0});
        CHECK(pressed(school(), 359, 458) == Spot{Kind::Spell, 7});
        // The edge of the frame, the name, an unknown spell and an empty place.
        CHECK(!pressed(school(), 68, 340));
        CHECK(!pressed(school(), 140, 345));
        CHECK(!pressed(school(), 90, 600));
        CHECK(!pressed(school(), 90, 410));
        CHECK(pressed(school(), 620, 260) == Spot{Kind::Tab, 4});
        CHECK(pressed(school(), 620, 340) == Spot{Kind::Tab, 0});
        CHECK(pressed(school(), 670, 680) == Spot{Kind::Tab, 5});
        CHECK(pressed(school(), 500, 650) == Spot{Kind::PageBack});
        CHECK(pressed(school(), 570, 670) == Spot{Kind::PageOn});
        CHECK(pressed(school(), 580, 180) == Spot{Kind::Cross});
        CHECK(pressed(reagents(), 66, 299) == Spot{Kind::Reagent, 0});
        CHECK(pressed(reagents(), 354, 299) == Spot{Kind::Reagent, 24});
        CHECK(!pressed(reagents(), 300, 600));
    }
}
