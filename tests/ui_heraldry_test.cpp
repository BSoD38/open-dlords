#include "ui_sprites.h"

#include "engine/ui/heraldry_page.h"
#include "engine/ui/steam_heraldry_window.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::HeraldryPage;
using ui::Rect;
using ui::Sprite;
using ui::SteamHeraldryWindow;
using Kind = SteamHeraldryWindow::Spot::Kind;
using Spot = SteamHeraldryWindow::Spot;

namespace {

constexpr std::uint32_t icon_art = 1;
constexpr std::uint32_t window_art = 2;
constexpr std::uint32_t button_art = 3;
constexpr std::uint32_t frame_art = 4;
constexpr std::uint32_t frame_white = 5;
constexpr std::uint32_t first_font = 20;
constexpr std::array<std::uint8_t, 7> offered{0, 6, 9, 11, 12, 13, 15};

// Invented words.
std::vector<std::vector<std::string>> about() {
    std::vector<std::vector<std::string>> made;
    for (int number = 0; number < 40; ++number) {
        made.push_back({"SIGN " + std::to_string(number), "luck +" + std::to_string(number)});
    }
    return made;
}

} // namespace

TEST_CASE("the heraldry page of the Collector's Edition has five icons in a row, describes the one under the pointer, "
          "and a press on one takes it") {
    HeraldryPage page{.icons = {}, .about = about()};
    for (std::size_t number = 0; number < 40; ++number) {
        page.icons.push_back({icon_art, {30.0F * static_cast<float>(number), 0.0F, 28.0F, 37.0F}});
    }
    ui::ItemFrame frame;
    frame.white = {frame_white, 1, 1};
    frame.text_font = font_of(first_font, 6.0F);
    for (std::size_t piece = 0; piece < frame.pieces.size(); ++piece) {
        frame.pieces[piece] = {frame_art, 16.0F, 16.0F};
    }

    // The corner of the page.
    constexpr float left = 800.0F - 347.0F;
    constexpr float top = 360.0F;
    const HeraldryPage::State state{offered};
    const auto sprites_of = [&](std::optional<std::uint8_t> lit) {
        std::vector<Sprite> sprites;
        page.add(sprites, state, lit, frame, 800.0F, 600.0F);
        return sprites;
    };
    const auto shown = sprites_of({});
    const auto icons = with_texture(shown, icon_art);
    REQUIRE(icons.size() == offered.size());
    CHECK(icons[1] == Sprite{icon_art, page.icons[6].source, {left + 47.0F, top + 15.0F, 28.0F, 37.0F}});
    CHECK(icons[5] == Sprite{icon_art, page.icons[13].source, {left + 16.0F, top + 55.0F, 28.0F, 37.0F}});
    CHECK(with_texture(shown, first_font).empty());
    CHECK(with_texture(shown, frame_white).size() == 1);

    const auto described = sprites_of(9);
    CHECK(with_texture(described, first_font).size() == std::string("SIGN 9luck +9").size());
    CHECK(std::ranges::all_of(with_texture(described, first_font),
                              [](const Sprite& glyph) { return glyph.target.y < top && glyph.target.x > left - 6.0F; }));

    const auto taken = [&](float x, float y) { return page.pressed(state, x, y, 800.0F, 600.0F); };
    CHECK(taken(left + 47.0F, top + 15.0F) == 6);
    CHECK(taken(left + 43.9F, top + 91.0F) == 13);
    CHECK(!taken(left + 45.0F, top + 20.0F));
    CHECK(!taken(left + 109.0F, top + 60.0F));
    CHECK(!taken(10.0F, 10.0F));
    // On the right of a wider screen, at twice the size.
    CHECK(page.pressed(state, 2.0F * (1066.0F - 347.0F + 20.0F), 2.0F * (top + 20.0F), 2133.0F, 1200.0F) == 0);
}

TEST_CASE("the heraldry window of Steam lights the one chosen, describes the one under the pointer, and takes every "
          "press on it") {
    SteamHeraldryWindow window;
    window.texture = {window_art, 512, 512};
    window.icons = {icon_art, 512, 512};
    window.button = {button_art, 1024, 512};
    window.title_font = font_of(10, 9.0F);
    window.title = "ONE MORE SIGN";
    window.hint = "PICK IT";
    window.done_word = "FINE";
    window.about = about();
    ui::SteamItemFrame frame;
    frame.texture = {frame_art, 256, 256};
    frame.white = {frame_white, 1, 1};
    for (std::uint32_t style = 0; style < frame.fonts.size(); ++style) {
        frame.fonts[style] = font_of(first_font + style, 6.0F);
    }
    const auto& word_font = frame.fonts[SteamHeraldryWindow::word_font_style];
    const auto& lit_word_font = frame.fonts[SteamHeraldryWindow::lit_word_font_style];

    const SteamHeraldryWindow::State state{offered, 9};
    const auto sprites_of = [&](const std::optional<Spot>& lit) {
        std::vector<Sprite> sprites;
        window.add(sprites, state, lit, frame, 1280.0F, 1024.0F);
        return sprites;
    };
    const auto shown = sprites_of({});
    CHECK(with_texture(shown, window_art) ==
          std::vector<Sprite>{{window_art, {0, 0, 448, 323}, {416, 241, 448, 323}, Filter::Linear}});
    const auto icons = with_texture(shown, icon_art);
    REQUIRE(icons.size() == offered.size());
    CHECK(icons[1] == Sprite{icon_art, {218, 2, 35, 44}, {508, 335, 35, 44}, Filter::Linear});
    // The chosen one.
    CHECK(icons[2] == Sprite{icon_art, {326, 186, 35, 44}, {542, 335, 35, 44}, Filter::Linear});
    CHECK(icons[6] == Sprite{icon_art, {38, 48, 35, 44}, {474, 378, 35, 44}, Filter::Linear});
    CHECK(shows(shown, window.title_font, "One More Sign", 568.0F - 58.0F, 260.0F));
    CHECK(shows(shown, frame.fonts[SteamHeraldryWindow::hint_font_style], "Pick It", 568.0F - 21.0F, 301.0F));
    CHECK(with_texture(shown, button_art) ==
          std::vector<Sprite>{{button_art, {256, 43, 169, 52}, {492, 491, 169, 52}, Filter::Linear}});
    CHECK(shows(shown, word_font, "Fine", 575.0F - 12.0F, 517.0F));
    CHECK(with_texture(shown, frame_white).empty());

    const auto with_lit_button = sprites_of(Spot{Kind::Done});
    CHECK(with_texture(with_lit_button, button_art).front().source == Rect{436, 43, 169, 52});
    CHECK(shows(with_lit_button, lit_word_font, "Fine", 575.0F - 12.0F, 517.0F));
    const auto described = sprites_of(Spot{Kind::Heraldry, 13});
    CHECK(!with_texture(described, frame_white).empty());
    CHECK(with_texture(described, frame.fonts[ui::FrameLine::Plain].texture).size() == std::string("luck +13").size());

    const auto at = [&](float x, float y) { return SteamHeraldryWindow::pressed(state, x, y, 1280.0F, 1024.0F); };
    CHECK(at(480.0F, 340.0F) == Spot{Kind::Heraldry, 0});
    CHECK(at(508.5F, 340.0F) == Spot{Kind::Heraldry, 0});
    CHECK(at(509.5F, 340.0F) == Spot{Kind::Heraldry, 6});
    CHECK(at(480.0F, 400.0F) == Spot{Kind::Heraldry, 15});
    CHECK(at(520.0F, 400.0F) == Spot{Kind::Window});
    CHECK(at(493.0F, 492.0F) == Spot{Kind::Done});
    CHECK(at(417.0F, 242.0F) == Spot{Kind::Window});
    CHECK(!at(415.0F, 242.0F));
    CHECK(!at(600.0F, 565.0F));
    // In the middle of a wider screen, at the same size.
    CHECK(SteamHeraldryWindow::pressed(state, 480.0F * 1365.0F / 1280.0F + 200.0F, 340.0F, 1765.0F, 1024.0F) ==
          Spot{Kind::Heraldry, 0});
}
