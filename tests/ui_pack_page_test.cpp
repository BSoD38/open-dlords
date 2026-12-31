#include <doctest/doctest.h>

#include "engine/ui/pack_page.h"
#include "ui_sprites.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::PackIcon;
using ui::PackPage;
using ui::PackScroll;
using ui::Sprite;
using ui::Texture;
using Kind = PackPage::Spot::Kind;
using Spot = PackPage::Spot;

namespace {

constexpr std::uint32_t icon_sheet = 20;
constexpr Texture white{9, 1, 1};
// The left edge of the page on a screen of 800 by 600.
constexpr float left = 445.0F;

ui::Region icon_at(std::size_t number) { return {icon_sheet, {100.0F * static_cast<float>(number), 0, 66, 66}}; }

// Invented words. The sizes are those of the game, by which the page finds what is pressed.
PackPage page() {
    PackPage made{.page = {1, 347, 457},
                  .tab = {2, 76, 23},
                  .open_tab = {3, 76, 23},
                  .up = {4, 21, 12},
                  .down = {5, 21, 12},
                  .skull = {6, 11, 14},
                  .lit_cross = {7, 20, 20},
                  .white = white,
                  .label_font = font_of(30, 6),
                  .value_font = font_of(31, 8),
                  .gold_word = "COINS",
                  .captions = {},
                  .titles = {}};
    for (std::size_t tab = 0; tab < PackPage::tab_count; ++tab) {
        made.captions[tab] = "T" + std::to_string(tab);
        made.titles[tab] = "LIST " + std::to_string(tab);
    }
    return made;
}

std::vector<PackIcon> icons_of(std::size_t count) {
    std::vector<PackIcon> icons;
    for (std::size_t i = 0; i < count; ++i) {
        icons.push_back({.icon = icon_at(i)});
    }
    return icons;
}

std::vector<Sprite> sprites_of(const PackPage::State& state, float x = 0, float y = 0, float width = 800,
                               float height = 600) {
    std::vector<Sprite> sprites;
    page().add(sprites, state, x, y, width, height);
    return sprites;
}

std::optional<Spot> under(const PackPage::State& state, float x, float y) {
    return page().under(state, x, y, 800, 600);
}

} // namespace

TEST_CASE("the pack stands at the right edge of the screen, with its gold and the title of the open tab") {
    const auto made = page();
    const auto sprites = sprites_of({.tab = 6, .gold = 4321});
    CHECK(sprites.front() == whole(made.page, left, 32));
    CHECK(shows(sprites, made.label_font, "COINS", left + 135, 458));
    CHECK(shows(sprites, made.value_font, "4321", left + 280 - 32, 458));
    CHECK(shows(sprites, made.value_font, "LIST 6", left + 208 - 24, 65));
    CHECK(with_texture(sprites, 6) == std::vector<Sprite>{whole(made.skull, left + 323, 103)});
    CHECK(with_texture(sprites, 4).empty());
    CHECK(with_texture(sprites, 5).empty());

    SUBCASE("on a wide screen it is as large as the height gives, and its left edge is a whole pixel of the layout") {
        const auto wide = sprites_of({}, 0, 0, 1920, 1080);
        CHECK(wide.front().target.x == doctest::Approx(711 * 1.8F));
        CHECK(wide.front().target.y == doctest::Approx(32 * 1.8F));
        CHECK(wide.front().target.height == doctest::Approx(457 * 1.8F));
        CHECK(wide.front().filter == ui::Filter::Linear);
        CHECK(page().under({}, (711 + 320) * 1.8F, 60 * 1.8F, 1920, 1080) == Spot{Kind::Cross});
        CHECK(page().under({}, (711 + 12) * 1.8F, 98 * 1.8F, 1920, 1080) == Spot{Kind::Tab, 0});
    }
}

TEST_CASE("the pack has eleven tabs, and an empty row for TRADE") {
    const auto made = page();
    const auto sprites = sprites_of({.tab = 6});
    CHECK(with_texture(sprites, 2).size() == 10);
    CHECK(with_texture(sprites, 3) == std::vector<Sprite>{whole(made.open_tab, left + 9, 95 + 6 * 27)});
    CHECK(shows(sprites, made.value_font, "T0", left + 9 + 38 - 8, 101));
    CHECK(shows(sprites, made.value_font, "T11", left + 9 + 38 - 12, 101 + 11 * 27));
    CHECK(!shows(sprites, made.value_font, "T5", left + 9 + 38 - 8, 101 + 5 * 27));
    for (std::size_t tab = 0; tab < PackPage::tab_count; ++tab) {
        const float y = 95.0F + 27.0F * static_cast<float>(tab);
        const auto expected = tab == 5 ? std::nullopt : std::optional(Spot{Kind::Tab, tab});
        CHECK(under({}, left + 9, y) == expected);
        CHECK(under({}, left + 9 + 75, y + 22) == expected);
        CHECK(under({}, left + 9, y + 23) == std::nullopt);
    }
}

TEST_CASE("the pack shows fifteen icons at a time, three in a row, and the pointer finds the item that shows") {
    const auto icons = icons_of(20);
    const auto shown = with_texture(sprites_of({.icons = icons}), icon_sheet);
    REQUIRE(shown.size() == 15);
    CHECK(shown[0] == Sprite{icon_sheet, {0, 0, 66, 66}, {left + 104, 90, 66, 66}, ui::Filter::Nearest});
    CHECK(shown[5].target == ui::Rect{left + 104 + 142, 90 + 71, 66, 66});
    CHECK(shown[14].target == ui::Rect{left + 104 + 142, 90 + 284, 66, 66});
    CHECK(under({.icons = icons}, left + 104, 90) == Spot{Kind::Icon, 0});
    CHECK(under({.icons = icons}, left + 104 + 142 + 65, 90 + 284 + 65) == Spot{Kind::Icon, 14});
    CHECK(under({.icons = icons}, left + 104 + 67, 90) == std::nullopt);

    const PackPage::State scrolled{.icons = icons, .scroll = {.row = 2}};
    const auto rest = with_texture(sprites_of(scrolled), icon_sheet);
    REQUIRE(rest.size() == 14);
    CHECK(rest[0].source == icon_at(6).source);
    CHECK(under(scrolled, left + 104, 90) == Spot{Kind::Icon, 6});
    CHECK(PackPage::place_of(scrolled, 7, 800, 600) == ui::Rect{left + 104 + 71, 90, 66, 66});
    CHECK(under({}, left + 104, 90) == std::nullopt);
}

TEST_CASE("the cross of the pack is lit under the pointer") {
    const auto made = page();
    CHECK(with_texture(sprites_of({}, left + 314, 48), 7).empty());
    CHECK(with_texture(sprites_of({}, left + 315, 48), 7) ==
          std::vector<Sprite>{whole(made.lit_cross, left + 317, 49)});
    CHECK(under({}, left + 340, 69) == Spot{Kind::Cross});
    CHECK(under({}, left + 341, 69) == std::nullopt);
}

TEST_CASE("under the quantity box nothing of the pack answers, and for a lock no tab does") {
    const auto icons = icons_of(1);
    const PackPage::State covered{.icons = icons, .is_covered = true};
    const PackPage::State for_a_lock{.icons = icons, .for_a_lock = true};
    CHECK(under(covered, left + 320, 60) == std::nullopt);
    CHECK(under(covered, left + 12, 98) == std::nullopt);
    CHECK(under(covered, left + 104, 90) == std::nullopt);
    CHECK(with_texture(sprites_of(covered, left + 320, 60), 7).empty());
    CHECK(under(for_a_lock, left + 320, 60) == Spot{Kind::Cross});
    CHECK(under(for_a_lock, left + 12, 98) == std::nullopt);
    CHECK(under(for_a_lock, left + 104, 90) == Spot{Kind::Icon, 0});
}

TEST_CASE("the scroll bar answers above and below its skull, and lights an arrow that was pressed") {
    const PackPage::State state{.scroll = {.skull = 100, .up_lit = 0.1F}};
    CHECK(under(state, left + 318, 87) == Spot{Kind::Up});
    CHECK(under(state, left + 318, 87 + 111) == Spot{Kind::Up});
    CHECK(under(state, left + 321, 202) == Spot{Kind::Skull});
    CHECK(under(state, left + 334, 216) == Spot{Kind::Skull});
    CHECK(under(state, left + 318, 218) == Spot{Kind::Down});
    CHECK(under(state, left + 338, 442) == Spot{Kind::Down});
    CHECK(under(state, left + 338, 443) == std::nullopt);
    const auto made = page();
    CHECK(with_texture(sprites_of(state), 4) == std::vector<Sprite>{whole(made.up, left + 318, 87)});
    CHECK(with_texture(sprites_of(state), 5).empty());
    CHECK(with_texture(sprites_of({.scroll = {.down_lit = 0.1F}}), 5) ==
          std::vector<Sprite>{whole(made.down, left + 318, 431)});
}

TEST_CASE("the pack scrolls by a row from its first to its last") {
    PackScroll scroll;
    SUBCASE("fifteen items need no scrolling, though the arrow is lit") {
        scroll.down(15);
        CHECK(scroll.row == 0);
        CHECK(scroll.skull == 0);
        CHECK(scroll.down_lit > 0.0F);
        scroll.advance(0.15F);
        CHECK(scroll.down_lit > 0.0F);
        scroll.advance(0.15F);
        CHECK(scroll.down_lit == 0.0F);
        scroll.drag(300, 15);
        CHECK(scroll.row == 0);
        CHECK(scroll.skull == 0);
    }
    SUBCASE("sixteen have one row more, and 22 have three, a third of the track each") {
        scroll.down(16);
        scroll.down(16);
        CHECK(scroll.row == 1);
        CHECK(scroll.skull == 311);
        scroll = {};
        scroll.down(22);
        CHECK(scroll.skull == 103);
        for (int i = 0; i < 5; ++i) {
            scroll.down(22);
        }
        CHECK(scroll.row == 3);
        CHECK(scroll.skull == 309);
        for (int i = 0; i < 5; ++i) {
            scroll.up(22);
        }
        CHECK(scroll.row == 0);
        CHECK(scroll.skull == 0);
        CHECK(scroll.up_lit > 0.0F);
    }
    SUBCASE("the wheel scrolls by its steps and lights nothing") {
        scroll.turn_the_wheel(-2, 40);
        CHECK(scroll.row == 2);
        scroll.turn_the_wheel(1, 40);
        CHECK(scroll.row == 1);
        scroll.turn_the_wheel(9, 40);
        CHECK(scroll.row == 0);
        CHECK(scroll.up_lit == 0.0F);
        CHECK(scroll.down_lit == 0.0F);
    }
    SUBCASE("a dragged skull stays at the pointer, within its track") {
        scroll.drag(103 + 150, 22);
        CHECK(scroll.row == 1);
        CHECK(scroll.skull == 150);
        scroll.drag(10'000, 22);
        CHECK(scroll.row == 3);
        CHECK(scroll.skull == 311);
        scroll.fit(22);
        CHECK(scroll.skull == 311);
        scroll.drag(-50, 22);
        CHECK(scroll.row == 0);
        CHECK(scroll.skull == 0);
    }
    SUBCASE("a list that has become shorter shows its last row") {
        scroll.drag(10'000, 40);
        CHECK(scroll.row == 9);
        scroll.fit(18);
        CHECK(scroll.row == 1);
        scroll.fit(3);
        CHECK(scroll.row == 0);
        CHECK(scroll.skull == 0);
    }
}

TEST_CASE("an icon of the pack shows wear, charge and that it is worn") {
    std::vector<Sprite> sprites;
    const ui::CollectorsCanvas canvas(sprites, ui::CollectorsLayout(800, 600));
    PackIcon icon{.icon = icon_at(1)};

    SUBCASE("the part that is worn off is red, from the bottom, 4 pixels inside the icon") {
        icon.worn_off = 50;
        icon.add(canvas, white, 10, 20);
        REQUIRE(sprites.size() == 2);
        CHECK(sprites[1].target == ui::Rect{14, 20 + 66 - 4 - 29, 58, 29});
        CHECK(sprites[1].colour == ui::Colour{240.0F / 255, 0, 0, 64.0F / 255});
    }
    SUBCASE("a charge is the lower rows of the icon under the upper ones of the empty icon") {
        const auto split_at = [&](PackIcon::Charge charge, int charges) {
            icon.charge = charge;
            icon.spent = icon_at(2);
            icon.charges = charges;
            icon.max_charges = 10;
            sprites.clear();
            icon.add(canvas, white, 10, 20);
            float upper = 0;
            for (const auto& sprite : sprites) {
                if (sprite.source.x == icon_at(2).source.x) {
                    CHECK(sprite.target.y == 20.0F);
                    upper = sprite.target.height;
                } else {
                    CHECK(sprite.source.y == upper);
                    CHECK(sprite.target == ui::Rect{10, 20 + upper, 66, 66 - upper});
                }
            }
            return upper;
        };
        CHECK(split_at(PackIcon::Charge::Crystal, 10) == 0.0F);
        CHECK(split_at(PackIcon::Charge::Crystal, 5) == 33.0F);
        CHECK(split_at(PackIcon::Charge::Rune, 5) == 37.0F);
        CHECK(split_at(PackIcon::Charge::Rune, 0) == 66.0F);
        icon.max_charges = 1000;
        CHECK(split_at(PackIcon::Charge::Crystal, 0) == 66.0F);
    }
    SUBCASE("the frame of a worn item is over all") {
        icon.worn_off = 10;
        icon.frame = icon_at(3);
        icon.add(canvas, white, 10, 20);
        CHECK(sprites.back() == Sprite{icon_sheet, icon_at(3).source, {10, 20, 66, 66}, ui::Filter::Nearest});
    }
}
