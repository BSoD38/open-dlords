#include <doctest/doctest.h>

#include "engine/ui/lock_screen.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Colour;
using ui::Filter;
using ui::LockScreen;
using ui::Sprite;
using Attempt = LockScreen::Attempt;

namespace {

constexpr std::uint32_t white = 9;
constexpr std::uint32_t first_plain_symbol = 10;
constexpr std::uint32_t first_coloured_symbol = 20;
constexpr std::array<std::uint32_t, 4> countdown_textures{5, 6, 7, 8};
// The frame is 350 by 221, so on a screen of 800 by 600 its top left corner is here.
constexpr float left = 225.0F;
constexpr float top = 347.0F;
constexpr Colour opaque{1.0F, 1.0F, 1.0F, 1.0F};

// Every glyph of a font is 4 wide and moves the pen by `advance`.
ui::Font font_of(std::uint32_t texture, float advance) {
    ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

// Invented sizes and words. The font of the labels is texture 30, that of the values 31 and that of the hint 32.
LockScreen screen() {
    LockScreen made;
    made.frame = {1, 350.0F, 221.0F};
    made.button = {2, 81.0F, 23.0F};
    made.grey_frame = {3, 37.0F, 37.0F};
    made.gold_frame = {4, 37.0F, 37.0F};
    made.countdown = {{{5, 20.0F, 28.0F}, {6, 16.0F, 28.0F}, {7, 13.0F, 28.0F}, {8, 70.0F, 28.0F}}};
    for (std::uint32_t symbol = 0; symbol < LockScreen::symbol_count; ++symbol) {
        made.plain_symbols[symbol] = {first_plain_symbol + symbol, 27.0F, 27.0F};
        made.coloured_symbols[symbol] = {first_coloured_symbol + symbol, 27.0F, 27.0F};
    }
    made.white = {white, 1.0F, 1.0F};
    made.label_font = font_of(30, 6.0F);
    made.value_font = font_of(31, 8.0F);
    made.hint_font = font_of(32, 5.0F);
    made.words = {"Open Lock", "Stop Trap", "Stuck",   "Shut",  "OPEN", "STOP", "FORCE",
                  "PACK",      "GO AWAY",   "^ ABOVE", "< HERE", "KIND", "RANK", "LUCK"};
    made.effects[3] = "Loud wind";
    return made;
}

std::vector<Sprite> sprites_of(const Attempt& attempt, float width = 800.0F, float height = 600.0F) {
    std::vector<Sprite> sprites;
    screen().add(sprites, attempt, width, height);
    return sprites;
}

std::vector<Sprite> with_texture(const std::vector<Sprite>& sprites, std::uint32_t texture) {
    std::vector<Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found), [&](const Sprite& sprite) {
        return sprite.texture == texture;
    });
    return found;
}

// Whether `sprites` has `text` in `font`, with its top left corner at `x`, `y` of the frame.
bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, left + x, top + y);
    return !std::ranges::search(sprites, line).empty();
}

Sprite rectangle(float x, float y, float width, float height, const Colour& colour) {
    return {white, {0, 0, 1, 1}, {left + x, top + y, width, height}, Filter::Nearest, colour};
}

Sprite whole(std::uint32_t texture, float x, float y, float width, float height) {
    return {texture, {0, 0, width, height}, {left + x, top + y, width, height}, Filter::Nearest};
}

constexpr Colour black(int alpha) { return {0.0F, 0.0F, 0.0F, static_cast<float>(alpha) / 255.0F}; }

} // namespace

TEST_CASE("the screen of a lock stands in the middle of the screen across and 32 pixels above its lower edge, over "
          "a black rectangle that lets half of the scene through") {
    const auto sprites = sprites_of({});
    REQUIRE(sprites.size() > 2);
    CHECK(sprites[0] == rectangle(24, 65, 308, 146, black(128)));
    CHECK(sprites[1] == whole(1, 0, 0, 350, 221));

    SUBCASE("it is scaled by the height of the screen over 600, and filtered at a scale that is no whole number") {
        const auto doubled = sprites_of({}, 1600.0F, 1200.0F);
        CHECK(doubled[1] == Sprite{1, {0, 0, 350, 221}, {450, 694, 700, 442}, Filter::Nearest});
        // 1,920 over 1.8 is 1,066 and two thirds, whose half is cut to 533.
        const auto wide = sprites_of({}, 1920.0F, 1080.0F);
        CHECK(wide[1].filter == Filter::Linear);
        CHECK(wide[1].target.x == doctest::Approx(358.0F * 1.8F));
        CHECK(wide[1].target.y == doctest::Approx(347.0F * 1.8F));
        CHECK(wide[0].filter == Filter::Nearest);
    }
}

TEST_CASE("the screen names the lock or the trap, its level and the odds of the player") {
    const auto made = screen();
    const std::array<LockScreen::WantedSymbol, 5> symbols{};

    SUBCASE("a lock is locked or jammed, and a trap has the name of its effect, in capitals as the title is") {
        const auto lock = sprites_of({.level = 4, .chance = 55, .wanted_symbols = std::span(symbols).first(3)});
        CHECK(shows(lock, made.label_font, "KIND", 37, 75));
        CHECK(shows(lock, made.label_font, "RANK", 37, 100));
        CHECK(shows(lock, made.label_font, "LUCK", 143, 100));
        // Nine letters of 8 pixels, centred on 175.
        CHECK(shows(lock, made.value_font, "OPEN LOCK", 139, 36));
        CHECK(shows(lock, made.value_font, "SHUT", 86, 75));
        CHECK(shows(lock, made.value_font, "4", 99, 100));
        CHECK(shows(lock, made.value_font, "55%", 197, 100));

        CHECK(shows(sprites_of({.jammed = true}), made.value_font, "STUCK", 86, 75));
        const auto trap = sprites_of({.effect = 3, .level = 12});
        CHECK(shows(trap, made.value_font, "STOP TRAP", 139, 36));
        CHECK(shows(trap, made.value_font, "LOUD WIND", 86, 75));
        CHECK(shows(trap, made.value_font, "12", 95, 100));
    }
    SUBCASE("the odds are the chance and 10 for each symbol to find less than three, between 1 and 99") {
        const auto odds_of = [&](int chance, std::size_t wanted_symbols, bool automatic = false) {
            const auto sprites =
                sprites_of({.chance = chance,
                            .wanted_symbols = std::span(symbols).first(wanted_symbols),
                            .automatic = automatic});
            for (int odds = 1; odds < 100; ++odds) {
                const auto text = std::to_string(odds) + '%';
                if (shows(sprites, made.value_font, text, 209.0F - static_cast<float>(text.size()) * 4.0F, 100)) {
                    return odds;
                }
            }
            return 0;
        };
        CHECK(odds_of(55, 1) == 75);
        CHECK(odds_of(55, 5) == 35);
        CHECK(odds_of(95, 1) == 99);
        CHECK(odds_of(5, 5) == 1);
        // For the player that tries by itself, the chance is multiplied by itself over 100 for each symbol after the
        // first: 50, 25, 12.
        CHECK(odds_of(50, 1, true) == 50);
        CHECK(odds_of(50, 3, true) == 12);
    }
    SUBCASE("a word for the odds that is wider than the 40 pixels of its place is made as narrow as the place") {
        auto wordy = screen();
        wordy.words[LockScreen::Odds] = "HOW LIKELY";
        std::vector<Sprite> sprites;
        wordy.add(sprites, {}, 800.0F, 600.0F);
        const float width = ui::width_of(wordy.label_font, "HOW LIKELY");
        REQUIRE(width > 40.0F);
        std::vector<Sprite> narrowed;
        ui::add_text(narrowed, wordy.label_font, "HOW LIKELY", left + 143.0F, top + 100.0F, opaque,
                     {40.0F / width, 1.0F});
        CHECK(!std::ranges::search(sprites, narrowed).empty());
    }
}

TEST_CASE("the four buttons of the screen of a lock are there until the player starts, and LEAVE always") {
    const auto made = screen();
    const auto buttons_of = [](const Attempt& attempt) { return with_texture(sprites_of(attempt), 2); };
    const auto lock = sprites_of({});
    CHECK(with_texture(lock, 2) == std::vector<Sprite>{whole(2, 247, 106, 81, 23), whole(2, 247, 130, 81, 23),
                                                       whole(2, 247, 154, 81, 23), whole(2, 247, 178, 81, 23)});
    // A word is centred on its button, whose half is 40, and 6 pixels down.
    CHECK(shows(lock, made.label_font, "OPEN", 247 + 40 - 12, 112));
    CHECK(shows(lock, made.label_font, "FORCE", 247 + 40 - 15, 136));
    CHECK(shows(lock, made.label_font, "PACK", 247 + 40 - 12, 160));
    CHECK(shows(lock, made.label_font, "GO AWAY", 247 + 40 - 21, 184));
    CHECK(shows(sprites_of({.effect = 3}), made.label_font, "STOP", 247 + 40 - 12, 112));

    const std::vector<Sprite> leave_alone{whole(2, 247, 178, 81, 23)};
    CHECK(buttons_of({.jammed = true}) == leave_alone);
    CHECK(buttons_of({.countdown = 2.5F}) == leave_alone);
    CHECK(buttons_of({.running = true}) == leave_alone);
    CHECK(shows(sprites_of({.running = true}), made.label_font, "GO AWAY", 247 + 40 - 21, 184));
    // A trap has no jammed state.
    CHECK(buttons_of({.effect = 3, .jammed = true}).size() == 4);
}

TEST_CASE("the item that the player chose has its icon on the screen of a lock, drawn before the buttons") {
    const ui::Region icon{40, {132, 66, 66, 33}};
    const auto with_icon = [&](const Attempt& attempt) { return with_texture(sprites_of(attempt), 40); };
    const auto sprites = sprites_of({.chosen_item = icon});
    const Sprite drawn{40, {132, 66, 66, 33}, {left + 254, top + 69, 66, 33}, Filter::Nearest};
    CHECK(with_icon({.chosen_item = icon}) == std::vector<Sprite>{drawn});
    CHECK(with_icon({}).empty());
    // An icon that is higher than the 37 pixels above the first button is covered from there on.
    const auto first_button = std::ranges::find(sprites, std::uint32_t{2}, &Sprite::texture);
    CHECK(std::ranges::find(sprites, drawn) < first_button);
    CHECK(with_icon({.running = true, .chosen_item = icon}) == std::vector<Sprite>{drawn});

    SUBCASE("it is scaled as the screen is") {
        const auto wide = with_texture(sprites_of({.chosen_item = icon}, 1920.0F, 1080.0F), 40);
        REQUIRE(wide.size() == 1);
        CHECK(wide[0].source == ui::Rect{132, 66, 66, 33});
        CHECK(wide[0].target.x == doctest::Approx((358.0F + 254.0F) * 1.8F));
        CHECK(wide[0].target.y == doctest::Approx((347.0F + 69.0F) * 1.8F));
        CHECK(wide[0].target.width == doctest::Approx(66.0F * 1.8F));
        CHECK(wide[0].target.height == doctest::Approx(33.0F * 1.8F));
        CHECK(wide[0].filter == Filter::Linear);
    }
}

TEST_CASE("the screen of a lock counts the three seconds down, and says GO! while the pointer runs") {
    const auto shown = [](const Attempt& attempt) {
        const auto sprites = sprites_of(attempt);
        std::vector<Sprite> found;
        std::ranges::copy_if(sprites, std::back_inserter(found), [](const Sprite& sprite) {
            return std::ranges::find(countdown_textures, sprite.texture) != countdown_textures.end();
        });
        return found;
    };
    // Each is centred on 287, by a half of its width that is a whole number.
    const auto three = whole(5, 277, 127, 20, 28);
    const auto two = whole(6, 279, 127, 16, 28);
    const auto one = whole(7, 281, 127, 13, 28);
    CHECK(shown({}).empty());
    CHECK(shown({.countdown = 3.0F}) == std::vector{three});
    CHECK(shown({.countdown = 2.001F}) == std::vector{three});
    CHECK(shown({.countdown = 2.0F}) == std::vector{two});
    CHECK(shown({.countdown = 1.5F}) == std::vector{two});
    CHECK(shown({.countdown = 1.0F}) == std::vector{one});
    CHECK(shown({.countdown = 0.0004F}) == std::vector{one});
    CHECK(shown({.running = true}) == std::vector{whole(8, 252, 127, 70, 28)});
}

TEST_CASE("a place of the ring has the blue-grey symbol until the pointer reaches it, and the coloured one from then "
          "on") {
    const std::array<std::uint8_t, 7> ring{8, 0, 3, 3, 5, 1, 7};
    const auto ring_of = [&](const Attempt& attempt) {
        const auto sprites = sprites_of(attempt);
        std::vector<Sprite> found;
        std::ranges::copy_if(sprites, std::back_inserter(found), [](const Sprite& sprite) {
            return sprite.texture >= first_plain_symbol && sprite.target.y == top + 127.0F;
        });
        return found;
    };
    const auto places = [&](std::size_t coloured) {
        std::vector<Sprite> expected;
        for (std::size_t place = 0; place < ring.size(); ++place) {
            const auto first = place < coloured ? first_coloured_symbol : first_plain_symbol;
            expected.push_back(whole(first + ring[place], 37.0F + 28.0F * static_cast<float>(place), 127, 27, 27));
        }
        return expected;
    };
    CHECK(ring_of({.ring = ring}) == places(0));
    CHECK(ring_of({.ring = ring, .countdown = 1.0F}) == places(0));
    // The first place is reached as the pointer starts.
    CHECK(ring_of({.ring = ring, .running = true}) == places(1));
    CHECK(ring_of({.ring = ring, .running = true, .position = 2.99F}) == places(3));
    CHECK(ring_of({.ring = ring, .running = true, .position = 3.0F}) == places(4));
    CHECK(ring_of({.ring = ring, .running = true, .position = 6.5F}) == places(7));

    SUBCASE("a symbol that the game does not have is left out") {
        CHECK(ring_of({.ring = {9, 0, 0, 0, 0, 0, 0}}).size() == 6);
    }
}

TEST_CASE("a black rectangle covers the ring by how badly the player sees it, and fades in the three seconds before "
          "the pointer runs") {
    // The sprites of one colour after the rectangle behind the screen.
    const auto over_ring = [](const Attempt& attempt) {
        auto sprites = with_texture(sprites_of(attempt), white);
        sprites.erase(sprites.begin());
        return sprites;
    };
    const auto cover = [](int alpha) { return std::vector{rectangle(37, 127, 195, 27, black(alpha))}; };
    // 40 in a hundred of 255 is 102.
    CHECK(over_ring({.inspect_chance = 40}) == cover(153));
    CHECK(over_ring({}) == cover(255));
    CHECK(over_ring({.inspect_chance = 100}).empty());
    CHECK(over_ring({.inspect_chance = 40, .countdown = 3.0F}) == cover(153));
    // 1.5 seconds of 3 are 127 of 255.
    CHECK(over_ring({.inspect_chance = 40, .countdown = 1.5F}) == cover(25));
    CHECK(over_ring({.inspect_chance = 40, .countdown = 1.0F}).empty());

    SUBCASE("while the pointer runs it is gone, but for a player that tries by itself") {
        const Colour red{224.0F / 255.0F, 0.0F, 0.0F, 128.0F / 255.0F};
        // The pointer is the right edge of a red rectangle, 28 pixels a place.
        CHECK(over_ring({.inspect_chance = 40, .running = true, .position = 2.5F}) ==
              std::vector{rectangle(37, 127, 70, 27, red)});
        CHECK(over_ring({.inspect_chance = 40, .running = true, .automatic = true, .position = 2.5F}) ==
              std::vector{rectangle(37, 127, 195, 27, black(153)), rectangle(37, 127, 70, 27, red)});
        // 1 pixel at the least, and no wider than the ring.
        CHECK(over_ring({.running = true})[0].target.width == 1.0F);
        CHECK(over_ring({.running = true, .position = 7.5F})[0].target.width == 195.0F);
    }
}

TEST_CASE("a symbol to find is blue-grey in a grey frame, and coloured in a gold frame once it is found") {
    const auto made = screen();
    const std::array<LockScreen::WantedSymbol, 3> symbols{{{4, false}, {6, true}, {2, false}}};
    const auto below_ring = [](const Attempt& attempt) {
        const auto sprites = sprites_of(attempt);
        std::vector<Sprite> found;
        std::ranges::copy_if(sprites, std::back_inserter(found), [](const Sprite& sprite) {
            return sprite.target.y >= top + 164.0F && sprite.texture != 2 && sprite.texture < 30;
        });
        return found;
    };
    CHECK(below_ring({.wanted_symbols = symbols, .running = true}) ==
          std::vector<Sprite>{whole(3, 32, 164, 37, 37), whole(first_plain_symbol + 4, 37, 169, 27, 27),
                              whole(4, 74, 164, 37, 37), whole(first_coloured_symbol + 6, 79, 169, 27, 27),
                              whole(3, 116, 164, 37, 37), whole(first_plain_symbol + 2, 121, 169, 27, 27)});
    // Before the pointer runs none is shown as found.
    CHECK(below_ring({.wanted_symbols = symbols})[2] == whole(3, 74, 164, 37, 37));
    CHECK(below_ring({.wanted_symbols = symbols})[3] == whole(first_plain_symbol + 6, 79, 169, 27, 27));

    SUBCASE("with one symbol to find, two lines of a hint are beside it, unless the player tries by itself") {
        const auto one = std::span(symbols).first(1);
        const auto hinted = sprites_of({.wanted_symbols = one});
        CHECK(shows(hinted, made.hint_font, "^ ABOVE", 72, 163));
        CHECK(shows(hinted, made.hint_font, "< HERE", 74, 182));
        CHECK(with_texture(sprites_of({.wanted_symbols = one, .running = true, .automatic = true}), 32).empty());
        CHECK(with_texture(sprites_of({.wanted_symbols = std::span(symbols).first(2)}), 32).empty());
    }
}

TEST_CASE("a press of the mouse is on a button of the screen of a lock that is drawn, or on the frame of a symbol "
          "still to find while the pointer runs") {
    using Action = LockScreen::Action;
    const auto made = screen();
    const std::array<LockScreen::WantedSymbol, 3> symbols{{{4, false}, {6, true}, {2, false}}};
    // `x` and `y` are from the top left corner of the frame, on a screen of 800 by 600 pixels.
    const auto pressed = [&](const Attempt& attempt, float x, float y) {
        return made.pressed(attempt, left + x, top + y, 800.0F, 600.0F);
    };
    const auto action_at = [&](const Attempt& attempt, float x, float y) {
        const auto press = pressed(attempt, x, y);
        REQUIRE(press.has_value());
        return press->action;
    };

    // The buttons are 81 by 23, at 247 across and every 24 down from 106.
    const Attempt waiting{.wanted_symbols = symbols};
    CHECK(action_at(waiting, 247, 106) == Action::Start);
    CHECK(action_at(waiting, 327, 128) == Action::Start);
    CHECK(action_at(waiting, 280, 130) == Action::Bash);
    CHECK(action_at(waiting, 280, 154) == Action::Inventory);
    CHECK(action_at(waiting, 280, 178) == Action::Leave);
    CHECK(!pressed(waiting, 246, 110));
    CHECK(!pressed(waiting, 328, 110));
    CHECK(!pressed(waiting, 280, 105));
    CHECK(!pressed(waiting, 280, 129));
    CHECK(!pressed(waiting, 280, 201));
    // No symbol can be picked before the pointer runs.
    CHECK(!pressed(waiting, 40, 170));

    // Once the player has started, and at a lock that is jammed, LEAVE is the one button.
    const std::array<Attempt, 3> started{{{.wanted_symbols = symbols, .countdown = 2.0F},
                                          {.wanted_symbols = symbols, .running = true},
                                          {.jammed = true, .wanted_symbols = symbols}}};
    for (const auto& attempt : started) {
        CHECK(!pressed(attempt, 280, 110));
        CHECK(!pressed(attempt, 280, 134));
        CHECK(!pressed(attempt, 280, 158));
        CHECK(action_at(attempt, 280, 182) == Action::Leave);
    }
    // A trap is never jammed.
    CHECK(action_at({.effect = 3, .jammed = true, .wanted_symbols = symbols}, 280, 110) == Action::Start);

    // The frames are 37 by 37, at 164 down and every 42 across from 32.
    const Attempt running{.wanted_symbols = symbols, .running = true};
    const auto first = pressed(running, 32, 164);
    REQUIRE(first.has_value());
    CHECK(first->action == Action::Pick);
    CHECK(first->index == 0);
    const auto third = pressed(running, 152, 200);
    REQUIRE(third.has_value());
    CHECK(third->action == Action::Pick);
    CHECK(third->index == 2);
    CHECK(!pressed(running, 69, 170));
    CHECK(!pressed(running, 40, 201));
    // Not the symbol that is found, and none while the player tries by itself.
    CHECK(!pressed(running, 80, 170));
    CHECK(!pressed({.wanted_symbols = symbols, .running = true, .automatic = true}, 40, 170));

    SUBCASE("on a larger screen the places to press are scaled as the screen of the lock is") {
        // The frame has its top left corner at 450, 694 there.
        const auto doubled = made.pressed(running, 450.0F + 2.0F * 120.0F, 694.0F + 2.0F * 170.0F, 1600.0F, 1200.0F);
        REQUIRE(doubled.has_value());
        CHECK(doubled->index == 2);
        CHECK(!made.pressed(running, 450.0F + 120.0F, 694.0F + 170.0F, 1600.0F, 1200.0F));
    }
}
