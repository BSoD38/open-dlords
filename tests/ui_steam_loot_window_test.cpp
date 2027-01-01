#include <doctest/doctest.h>

#include "engine/ui/steam_loot_window.h"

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
using ui::SteamLootWindow;
using Kind = SteamLootWindow::Spot::Kind;
using Spot = SteamLootWindow::Spot;
using State = SteamLootWindow::State;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t highlight = 2;
constexpr std::uint32_t icons = 20;
constexpr ui::Region icon{icons, {2, 56, 52, 52}};
// On a screen of 1,280 by 1,024 a pixel of the layout is a pixel of the screen, and the window is here.
constexpr float left = 837.0F;
constexpr float top = 355.0F;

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
SteamLootWindow window() {
    SteamLootWindow made;
    made.texture = {art, 256.0F, 512.0F};
    made.highlight = {highlight, 256.0F, 128.0F};
    made.title_font = font_of(10, 9.0F);
    made.name_font = font_of(11, 10.0F);
    made.value_font = font_of(12, 6.0F);
    made.gold_word = "COINS";
    made.take_all_word = "GRAB IT";
    return made;
}

// Six rows, of which the second is taken. The third is gold.
State loot(std::size_t page = 0) {
    return {.name = "BOG RAT",
            .rows = {{{icon, "a hat", 12}},
                     std::nullopt,
                     {{icon, "coins", std::nullopt}},
                     {{icon, "LONG SWORD OF THE VERY DEEPEST BOG", 0}},
                     {{icon, "cup", 3}},
                     {{icon, "cap", 4}}},
            .page = page};
}

std::vector<Sprite> sprites_of(const State& state, const std::optional<Spot>& lit = std::nullopt) {
    std::vector<Sprite> sprites;
    window().add(sprites, state, lit, 1280.0F, 1024.0F);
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

// Whether `sprites` has `text` in `font`, with its pen starting at `x`, `y` of the window.
bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, left + x, top + y);
    return !std::ranges::search(sprites, line).empty();
}

} // namespace

TEST_CASE("Steam's loot window has four items to a page, each with its name and value, and leaves the row of a taken "
          "one empty") {
    using Places = std::vector<Rect>;
    const auto made = window();
    const auto first = sprites_of(loot());
    CHECK(places_of(first, art, {0, 0, 247, 315}) == Places{{left, top, 247, 315}});
    CHECK(places_of(first, icons, icon.source) ==
          Places{{left + 22, top + 34, 52, 52}, {left + 22, top + 154, 52, 52}, {left + 22, top + 214, 52, 52}});
    // Of 7 letters.
    CHECK(shows(first, made.title_font, "Bog Rat", 114 - 31, 18));
    CHECK(shows(first, made.title_font, "Grab It", 82 - 31, 300));
    CHECK(shows(first, made.name_font, "A Hat", 78, 47));
    CHECK(shows(first, made.value_font, "12 Coins", 78, 80));
    CHECK(shows(first, made.name_font, "Coins", 78, 47 + 120));
    // 14 letters fit. The rest is one line.
    CHECK(shows(first, made.name_font, "Long Sword Of", 78, 47 + 180));
    CHECK(shows(first, made.name_font, "The Very Deepest Bog", 78, 61 + 180));
    CHECK(shows(first, made.value_font, "0 Coins", 78, 80 + 180));
    // "12 Coins" and "0 Coins": gold has no value.
    CHECK(std::ranges::count(first, made.value_font.texture, &Sprite::texture) == 15);

    const auto second = sprites_of(loot(1));
    CHECK(places_of(second, icons, icon.source) ==
          Places{{left + 22, top + 34, 52, 52}, {left + 22, top + 94, 52, 52}});
    CHECK(shows(second, made.name_font, "Cap", 78, 107));

    const Rect button{20, 393, 123, 24};
    const Rect lit_button{20, 364, 123, 24};
    CHECK(places_of(first, art, button) == Places{{left + 21, top + 284, 123, 24}});
    CHECK(places_of(first, highlight, {90, 63, 50, 50}).empty());
    const auto lit = sprites_of(loot(), Spot{Kind::TakeAll});
    CHECK(places_of(lit, art, button).empty());
    CHECK(places_of(lit, art, lit_button) == Places{{left + 21, top + 284, 123, 24}});
    CHECK(shows(lit, made.name_font, "Grab It", 82 - 35, 300));
    CHECK(places_of(sprites_of(loot(), Spot{Kind::Item, 2}), highlight, {90, 63, 50, 50}) ==
          Places{{left + 23, top + 155, 50, 50}});
    CHECK(places_of(sprites_of(loot(), Spot{Kind::PageBack}), art, {172, 337, 24, 17}) ==
          Places{{left + 172, top + 287, 24, 17}});
    CHECK(places_of(sprites_of(loot(), Spot{Kind::PageOn}), art, {200, 337, 24, 17}) ==
          Places{{left + 200, top + 287, 24, 17}});
    CHECK(places_of(sprites_of(loot(), Spot{Kind::Cross}), art, {109, 339, 17, 17}) ==
          Places{{left + 209, top + 9, 17, 17}});

    CHECK(SteamLootWindow::page_count(1) == 1);
    CHECK(SteamLootWindow::page_count(4) == 1);
    CHECK(SteamLootWindow::page_count(5) == 2);
}

TEST_CASE("a press on Steam's loot window is on an item that is still there, a button or the window") {
    for (const auto& [width, height] : {std::pair{1280.0F, 1024.0F}, std::pair{1920.0F, 1080.0F}}) {
        CAPTURE(width);
        const float across = height * 4.0F / 3.0F / 1280.0F;
        const auto pressed = [&](float x, float y, std::size_t page = 0) {
            const bool is_wide = width > 1280.0F;
            return SteamLootWindow::pressed(loot(page), is_wide ? (left + x) * across + 240.0F : left + x,
                                            (top + y) * height / 1024.0F, width, height);
        };
        CHECK(pressed(23, 35) == Spot{Kind::Item, 0});
        CHECK(pressed(73, 85) == Spot{Kind::Item, 0});
        CHECK(pressed(23, 95) == Spot{Kind::Window});
        CHECK(pressed(23, 155) == Spot{Kind::Item, 2});
        CHECK(pressed(23, 35, 1) == Spot{Kind::Item, 4});
        CHECK(pressed(23, 155, 1) == Spot{Kind::Window});
        CHECK(pressed(100, 50) == Spot{Kind::Window});
        CHECK(pressed(180, 295) == Spot{Kind::PageBack});
        CHECK(pressed(210, 295) == Spot{Kind::PageOn});
        CHECK(pressed(80, 295) == Spot{Kind::TakeAll});
        CHECK(pressed(217, 17) == Spot{Kind::Cross});
        CHECK(!pressed(-2, 50));
        CHECK(!pressed(249, 50));
        CHECK(!pressed(100, 317));
    }
}
