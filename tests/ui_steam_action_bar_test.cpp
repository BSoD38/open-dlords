#include <doctest/doctest.h>

#include "engine/ui/steam_action_bar.h"
#include "ui_sprites.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamActionBar;
using On = SteamActionBar::Press::On;
using Press = SteamActionBar::Press;
using State = SteamActionBar::State;

namespace {

constexpr std::uint32_t bar = 1;
constexpr std::uint32_t buttons = 2;
constexpr std::uint32_t highlight = 3;
constexpr std::uint32_t shade = 4;
constexpr std::uint32_t white = 5;
constexpr std::uint32_t red = 6;
constexpr std::uint32_t icons = 20;
constexpr Rect key_plate{62, 150, 14, 15};
constexpr Rect glow{6, 150, 52, 56};
constexpr Rect lit_square{90, 63, 50, 50};
constexpr Rect used_square{32, 63, 50, 50};
constexpr float shade_alpha = 154.0F / 255.0F;

SteamActionBar action_bar() {
    SteamActionBar made;
    made.bar = {bar, 1280.0F, 128.0F};
    made.buttons = {buttons, 512.0F, 256.0F};
    made.highlight = {highlight, 256.0F, 128.0F};
    made.shade = {shade, 1024.0F, 512.0F};
    made.font = font_of(white, 7.0F);
    made.red_font = font_of(red, 7.0F);
    made.window_keys = {"K", "B", "", "L", "M", "*"};
    return made;
}

ui::Region icon(std::uint32_t number) { return {icons + number, {2, 2, 52, 52}}; }

std::vector<Sprite> sprites_of(const State& state, const std::optional<Press>& lit = std::nullopt,
                               float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    action_bar().add(sprites, state, lit, width, height);
    return sprites;
}

Sprite piece(std::uint32_t texture, const Rect& source, const Rect& target, float alpha = 1.0F) {
    return {texture, source, target, Filter::Linear, {alpha, alpha, alpha, alpha}};
}

bool has(const std::vector<Sprite>& sprites, const Sprite& sprite) {
    return std::ranges::find(sprites, sprite) != sprites.end();
}

// What is drawn over the square of the slot whose top left corner is at `x`, `y`, and its icon, without a text.
std::vector<Sprite> on_slot(const std::vector<Sprite>& sprites, float x, float y) {
    std::vector<Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found), [&](const Sprite& sprite) {
        return sprite.texture != bar && sprite.texture != white && sprite.texture != red &&
               sprite.source != key_plate && ui::contains({x, y, 52, 52}, sprite.target.x, sprite.target.y);
    });
    return found;
}

std::vector<Rect> places_of(const std::vector<Sprite>& sprites, const Rect& source) {
    std::vector<Rect> places;
    for (const auto& sprite : with_texture(sprites, buttons)) {
        if (sprite.source == source) {
            places.push_back(sprite.target);
        }
    }
    return places;
}

} // namespace

TEST_CASE("Steam's action bar has twelve slots with their keys, and a slot of the second row once it is filled") {
    State state;
    auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, bar) == std::vector{piece(bar, {0, 56, 1280, 72}, {0, 952, 1280, 72})});
    CHECK(places_of(sprites, key_plate).size() == 12);
    CHECK(has(sprites, piece(buttons, key_plate, {308, 1002, 14, 15})));
    CHECK(has(sprites, piece(buttons, key_plate, {924, 1002, 14, 15})));
    const auto font = action_bar().font;
    // A letter of 7 pixels in the middle of 5: a half of a pixel is cut off.
    CHECK(shows(sprites, font, "1", 307 + 2, 1011));
    CHECK(shows(sprites, font, "0", 307 + 9 * 56 + 2, 1011));
    CHECK(shows(sprites, font, "=", 923 + 2, 1011));
    CHECK(!shows(sprites, font, "f1", 307 - 2, 947));

    state.slots[12].icon = icon(0);
    state.slots[23].icon = icon(1);
    sprites = sprites_of(state);
    CHECK(places_of(sprites, key_plate).size() == 14);
    CHECK(has(sprites, piece(icons, {2, 2, 52, 52}, {307, 902, 52, 52})));
    CHECK(has(sprites, piece(icons + 1, {2, 2, 52, 52}, {923, 902, 52, 52})));
    CHECK(shows(sprites, font, "f1", 307 - 2, 947));
    CHECK(shows(sprites, font, "f12", 923 - 5, 947));

    state.shows_empty_slots = true;
    sprites = sprites_of(state);
    CHECK(places_of(sprites, key_plate).size() == 24);
    CHECK(sprites.front() == piece(bar, {311, 11, 660, 44}, {311, 907, 660, 44}));
}

TEST_CASE("a slot of Steam's action bar shows its count, its wait and whether it can be used") {
    State state;
    auto& slot = state.slots[1];
    slot.icon = icon(0);
    const auto picture = piece(icons, {2, 2, 52, 52}, {363, 966, 52, 52});
    const auto shaded = [](const Rect& cell) { return piece(shade, cell, {367, 970, 44, 44}, shade_alpha); };
    const auto lit = piece(highlight, lit_square, {364, 967, 50, 50});
    const auto used = piece(highlight, used_square, {364, 967, 50, 50});
    const Press over{On::Slot, 1};
    const auto drawn = [&](const std::optional<Press>& at = std::nullopt) {
        return on_slot(sprites_of(state, at), 363, 966);
    };
    CHECK(drawn() == std::vector{picture});
    CHECK(drawn(over) == std::vector{picture, lit});
    CHECK(drawn(Press{On::Slot, 2}) == std::vector{picture});

    // The clock has 172 cells, 22 in a row.
    slot.wait = 1.0F;
    CHECK(drawn() == std::vector{picture, shaded({2, 2, 44, 44})});
    slot.wait = 0.5F;
    CHECK(drawn(over) == std::vector{picture, lit, shaded({2 + 46 * 20, 2 + 46 * 3, 44, 44})});
    slot.wait = 0.0001F;
    CHECK(drawn() == std::vector{picture, shaded({2 + 46 * 17, 2 + 46 * 7, 44, 44})});

    state.used = 1;
    CHECK(drawn(over) == std::vector{picture, shaded({2 + 46 * 17, 2 + 46 * 7, 44, 44}), used});
    slot.is_usable = false;
    CHECK(drawn(over) == std::vector{picture, shaded({2, 2, 44, 44})});

    const auto bar_part = action_bar();
    CHECK(shows(sprites_of(state), bar_part.font, "2", 363 + 2, 1011));
    slot.has_red_key = true;
    CHECK(shows(sprites_of(state), bar_part.red_font, "2", 363 + 2, 1011));
    CHECK(with_texture(sprites_of(state), red).size() == 1);

    for (const auto& [count, text] :
         std::vector<std::pair<int, std::string_view>>{{0, "0"}, {12, "12"}, {999, "999"}, {1000, "***"}}) {
        CAPTURE(count);
        slot.count = count;
        CHECK(shows(sprites_of(state), bar_part.font, text, 363 + 42 - 7 * static_cast<float>(text.size()), 980));
    }
}

TEST_CASE("Steam's action bar shows the weapon in use, or a cover in its place") {
    constexpr Rect cover{160, 150, 65, 70};
    State state;
    CHECK(places_of(sprites_of(state), cover) == std::vector<Rect>{{242, 954, 65, 70}});
    state.weapon = icon(0);
    const auto weapon = piece(icons, {2, 2, 52, 52}, {246, 966, 52, 52});
    const auto sprites = sprites_of(state);
    CHECK(places_of(sprites, cover).empty());
    CHECK(on_slot(sprites, 246, 966) == std::vector{weapon});
    CHECK(has(sprites, piece(buttons, key_plate, {247, 1002, 14, 15})));
    CHECK(shows(sprites, action_bar().font, "Q", 246 + 2, 1011));
    CHECK(on_slot(sprites_of(state, Press{On::Weapon}), 246, 966) ==
          std::vector{weapon, piece(highlight, lit_square, {247, 967, 50, 50})});
}

TEST_CASE("the glow of an open window on Steam's action bar comes and goes, and that of an open bag stays") {
    State state;
    auto sprites = sprites_of(state);
    CHECK(places_of(sprites, glow).empty());
    CHECK(places_of(sprites, {43, 52, 36, 39}) == std::vector<Rect>{{44, 976, 36, 39}});
    CHECK(has(sprites, piece(buttons, {78, 150, 14, 15}, {3, 1003, 14, 15})));
    CHECK(shows(sprites, action_bar().font, "K", 5 - 1, 1011));
    // From the left, the third bag has the last button of the art.
    CHECK(places_of(sprites, {207, 94, 36, 39}) == std::vector<Rect>{{1122, 976, 36, 39}});
    CHECK(places_of(sprites, {84, 94, 36, 39}) == std::vector<Rect>{{1161, 976, 36, 39}});

    state.windows[0].is_open = true;
    state.windows[1].has_news = true;
    state.open_bags[2] = true;
    for (const auto& [seconds, alpha] :
         std::vector<std::pair<float, float>>{{0.25F, 0.25F}, {1.0F, 1.0F}, {1.75F, 0.25F}, {5.0F, 0.0F}}) {
        CAPTURE(seconds);
        state.seconds = seconds;
        sprites = sprites_of(state);
        CHECK(has(sprites, piece(buttons, glow, {-3, 968, 52, 56}, alpha)) == (alpha > 0.0F));
        CHECK(has(sprites, piece(buttons, glow, {36, 968, 52, 56}, alpha)) == (alpha > 0.0F));
        CHECK(has(sprites, piece(buttons, glow, {1114, 968, 52, 56})));
        CHECK(places_of(sprites, glow).size() == (alpha > 0.0F ? 3 : 1));
    }
    CHECK(places_of(sprites, {248, 52, 36, 39}) == std::vector<Rect>{{5, 976, 36, 39}});
    CHECK(places_of(sprites, {43, 52, 36, 39}).size() == 1);
    CHECK(places_of(sprites, {453, 94, 36, 39}) == std::vector<Rect>{{1122, 976, 36, 39}});

    CHECK(has(sprites_of(state, Press{On::Window, 5}), piece(buttons, glow, {192, 968, 52, 56})));
    CHECK(has(sprites_of(state, Press{On::Bag, 5}), piece(buttons, glow, {1231, 968, 52, 56})));
}

TEST_CASE("the shield on Steam's action bar is grey only in point-and-click mode without the shield block mode") {
    constexpr Rect shield{10, 926, 31, 37};
    constexpr Rect pointer{49, 926, 31, 37};
    for (const bool clicks : {false, true}) {
        for (const bool blocks : {false, true}) {
            CAPTURE(clicks);
            CAPTURE(blocks);
            State state;
            state.is_point_and_click = clicks;
            state.is_blocking = blocks;
            const auto sprites = sprites_of(state);
            CHECK(has(sprites, piece(buttons, {248, clicks && !blocks ? 150.0F : 190.0F, 31, 37}, shield)));
            CHECK(has(sprites, piece(buttons, {285, clicks ? 190.0F : 150.0F, 31, 37}, pointer)));
        }
    }
}

TEST_CASE("Steam's action bar is in the middle of a wide screen, and has an end at each side there") {
    constexpr Rect left_end{111, 150, 17, 56};
    constexpr Rect right_end{135, 150, 17, 56};
    CHECK(places_of(sprites_of({}), left_end).empty());
    CHECK(places_of(sprites_of({}), right_end).empty());
    // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area of 4:3 starts 240 pixels in.
    const auto sprites = sprites_of({}, std::nullopt, 1920.0F, 1080.0F);
    CHECK(with_texture(sprites, bar) == std::vector{piece(bar, {0, 56, 1280, 72}, {240, 1004, 1440, 76})});
    CHECK(places_of(sprites, left_end) == std::vector<Rect>{{223, 1021, 19, 59}});
    CHECK(places_of(sprites, right_end) == std::vector<Rect>{{1678, 1021, 19, 59}});
}

TEST_CASE("a press on Steam's action bar is on a slot, a button or the weapon that shows") {
    State state;
    const auto pressed = [&](float x, float y) { return SteamActionBar::pressed(state, x, y, 1280.0F, 1024.0F); };
    CHECK(pressed(307, 966) == Press{On::Slot, 0});
    CHECK(pressed(358, 1017) == Press{On::Slot, 0});
    CHECK(pressed(359, 1000) == std::nullopt);
    CHECK(pressed(363, 966) == Press{On::Slot, 1});
    CHECK(pressed(974, 1017) == Press{On::Slot, 11});
    CHECK(pressed(5, 976) == Press{On::Window, 0});
    CHECK(pressed(235, 1014) == Press{On::Window, 5});
    CHECK(pressed(1044, 976) == Press{On::Bag, 0});
    CHECK(pressed(1122, 1000) == Press{On::Bag, 2});
    CHECK(pressed(1274, 1014) == Press{On::Bag, 5});
    CHECK(pressed(10, 926) == Press{On::BlockMode});
    CHECK(pressed(79, 962) == Press{On::PointerMode});
    CHECK(pressed(640, 955) == std::nullopt);
    CHECK(pressed(640, 400) == std::nullopt);

    CHECK(pressed(250, 1000) == std::nullopt);
    state.weapon = icon(0);
    CHECK(pressed(250, 1000) == Press{On::Weapon});

    CHECK(pressed(310, 910) == std::nullopt);
    state.slots[12].icon = icon(1);
    CHECK(pressed(310, 910) == Press{On::Slot, 12});
    CHECK(pressed(923, 953) == std::nullopt);
    state.shows_empty_slots = true;
    CHECK(pressed(923, 953) == Press{On::Slot, 23});

    CHECK(SteamActionBar::pressed(state, 240 + 308 * 1.125F, 1030, 1920.0F, 1080.0F) == Press{On::Slot, 0});
    CHECK(SteamActionBar::pressed(state, 308, 1030, 1920.0F, 1080.0F) == Press{On::Window, 1});
}
