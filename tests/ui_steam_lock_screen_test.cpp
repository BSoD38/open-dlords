#include <doctest/doctest.h>

#include "engine/ui/steam_lock_screen.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Colour;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamLockScreen;
using Action = SteamLockScreen::Action;
using Attempt = SteamLockScreen::Attempt;
using Press = SteamLockScreen::Press;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t highlight = 2;
constexpr std::uint32_t white = 3;
constexpr std::uint32_t icons = 20;
// On a screen of 1,280 by 1,024 a pixel of the layout is a pixel of the screen, and the panel is here.
constexpr float left = 760.0F;
constexpr float top = 296.0F;
constexpr Rect lit_square{90, 63, 50, 50};

// Every glyph of a font is 4 wide and moves the pen by `advance`.
ui::Font font_of(std::uint32_t texture, float advance) {
    ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

// Invented words. The font of the title is texture 10, that of the labels 11, of the values 12, of the captions 13
// and of the countdown 14.
SteamLockScreen screen() {
    SteamLockScreen made;
    made.texture = {art, 1024.0F, 512.0F};
    made.highlight = {highlight, 256.0F, 128.0F};
    made.white = {white, 1.0F, 1.0F};
    made.title_font = font_of(10, 9.0F);
    made.label_font = font_of(11, 6.0F);
    made.value_font = font_of(12, 7.0F);
    made.caption_font = font_of(13, 5.0F);
    made.countdown_font = font_of(14, 8.0F);
    made.words = {"OPEN LOCK", "STOP TRAP", "STUCK",   "SHUT", "open",    "stop",   "force \xC3\xA9", "go away",
                  "^ ABOVE",   "< HERE",    "KIND",    "RANK", "HOW HARD", "FORCED", "Light",          "Middling",
                  "Heavy",     "Very Heavy", "THE RING", "PICKS", "...SOON...", "...NOW...", "Off",     "BOLT"};
    made.effects[3] = "LOUD WIND";
    return made;
}

std::vector<Sprite> sprites_of(const Attempt& attempt, const std::optional<Press>& lit = std::nullopt,
                               float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    screen().add(sprites, attempt, lit, width, height);
    return sprites;
}

std::vector<Sprite> with_texture(const std::vector<Sprite>& sprites, std::uint32_t texture) {
    std::vector<Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found), [&](const Sprite& sprite) {
        return sprite.texture == texture;
    });
    return found;
}

// Whether `sprites` has `text` in `font`, with its pen starting at `x`, `y` of the panel.
bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, left + x, top + y);
    return !std::ranges::search(sprites, line).empty();
}

// The same for a text with its middle at `x`.
bool shows_centred(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x,
                   float y) {
    return shows(sprites, font, text, x - std::trunc(ui::width_of(font, text) / 2.0F), y);
}

// A piece of the texture `from` with its top left corner at `x`, `y` of the panel.
Sprite piece(std::uint32_t from, const Rect& source, float x, float y) {
    return {from, source, {left + x, top + y, source.width, source.height}, Filter::Linear};
}

Sprite rectangle(float x, float y, float width, float height, const Colour& colour) {
    return {white, {0, 0, 1, 1}, {left + x, top + y, width, height}, Filter::Nearest, colour};
}

constexpr Colour black(int alpha) { return {0.0F, 0.0F, 0.0F, static_cast<float>(alpha) / 255.0F}; }
constexpr Colour red{224.0F / 255.0F, 0.0F, 0.0F, 128.0F / 255.0F};

bool has(const std::vector<Sprite>& sprites, const Sprite& wanted) {
    return std::ranges::find(sprites, wanted) != sprites.end();
}

constexpr std::array<ui::LockScreen::WantedSymbol, 3> three_to_find{{{4, false}, {7, true}, {0, false}}};

} // namespace

TEST_CASE("Steam's screen of a lock is a panel of 380 by 433 pixels of its layout, from 760 across and 296 down") {
    const auto sprites = sprites_of({});
    REQUIRE(!sprites.empty());
    CHECK(sprites.front() == Sprite{art, {0, 0, 380, 433}, {760, 296, 380, 433}, Filter::Linear});

    SUBCASE("on a wider screen the layout is the area of 4:3 in its middle, and each side is rounded by itself") {
        // A pixel of the layout is 1.125 pixels wide and 1.0546875 high, and the area starts 240 pixels in.
        const auto wide = sprites_of({}, std::nullopt, 1920.0F, 1080.0F);
        CHECK(wide.front() == Sprite{art, {0, 0, 380, 433}, {1095, 312, 428, 457}, Filter::Linear});
    }
    SUBCASE("on a narrower screen the layout is as wide as the screen") {
        const auto narrow = sprites_of({}, std::nullopt, 1024.0F, 1024.0F);
        CHECK(narrow.front() == Sprite{art, {0, 0, 380, 433}, {608, 296, 304, 433}, Filter::Linear});
    }
}

TEST_CASE("Steam's screen of a lock names the lock or the trap, its level, how hard it is and how far the Bash is, "
          "each word with a capital first") {
    const auto made = screen();
    SUBCASE("a lock") {
        const auto lock = sprites_of({.level = 4, .chance = 30, .wanted_symbols = three_to_find, .bash_chance = 55});
        CHECK(shows_centred(lock, made.title_font, "Open Lock", 184, 46));
        CHECK(shows(lock, made.label_font, "Bolt", 66, 90));
        CHECK(shows(lock, made.label_font, "Rank", 66, 108));
        CHECK(shows(lock, made.label_font, "How Hard", 66, 126));
        CHECK(shows(lock, made.label_font, "Forced", 66, 144));
        CHECK(shows(lock, made.value_font, "Shut", 159, 90));
        CHECK(shows(lock, made.value_font, "4", 159, 108));
        CHECK(shows(lock, made.value_font, "Heavy (30%/55%)", 159, 126));
        CHECK(shows(sprites_of({.jammed = true}), made.value_font, "Stuck", 159, 90));
    }
    SUBCASE("a trap has the name of its effect") {
        const auto trap = sprites_of({.effect = 3});
        CHECK(shows_centred(trap, made.title_font, "Stop Trap", 184, 46));
        CHECK(shows(trap, made.label_font, "Kind", 66, 90));
        CHECK(shows(trap, made.value_font, "Loud Wind", 159, 90));
    }
    SUBCASE("the difficulty is worded by the chance, and one symbol to find makes it 40 easier") {
        const auto difficulty = [&](int chance, std::size_t wanted_symbols, bool automatic = false) {
            const auto sprites = sprites_of({.chance = chance,
                                             .wanted_symbols = std::span(three_to_find).first(wanted_symbols),
                                             .automatic = automatic,
                                             .bash_chance = 5});
            for (const std::string word : {"Very Heavy", "Heavy", "Middling", "Light"}) {
                for (int shown = 1; shown < 100; ++shown) {
                    const auto text = word + " (" + std::to_string(shown) + "%/5%)";
                    if (shows(sprites, made.value_font, text, 159, 126)) {
                        return text;
                    }
                }
            }
            return std::string();
        };
        CHECK(difficulty(0, 3) == "Very Heavy (1%/5%)");
        CHECK(difficulty(24, 3) == "Very Heavy (24%/5%)");
        CHECK(difficulty(25, 3) == "Heavy (25%/5%)");
        CHECK(difficulty(49, 2) == "Heavy (49%/5%)");
        CHECK(difficulty(50, 3) == "Middling (50%/5%)");
        CHECK(difficulty(74, 3) == "Middling (74%/5%)");
        CHECK(difficulty(75, 3) == "Light (75%/5%)");
        CHECK(difficulty(150, 3) == "Light (99%/5%)");
        CHECK(difficulty(10, 1) == "Middling (50%/5%)");
        // Not for the attempt that the player makes by itself.
        CHECK(difficulty(10, 1, true) == "Very Heavy (10%/5%)");
    }
}

TEST_CASE("Steam's screen of a lock fills its bar from the left as far as the Bash is, and says so in percent") {
    const auto made = screen();
    const auto bar_of = [&](int progress) {
        const auto sprites = sprites_of({.bash_progress = progress});
        std::vector<Sprite> bars;
        std::ranges::copy_if(sprites, std::back_inserter(bars), [](const Sprite& sprite) {
            return sprite.texture == art && sprite.source.x == 602.0F && sprite.source.y == 196.0F;
        });
        return bars;
    };
    CHECK(bar_of(0).empty());
    // 155 pixels at the most, and 1 at the least.
    CHECK(bar_of(1) == std::vector{piece(art, {602, 196, 1, 13}, 156, 134)});
    CHECK(bar_of(50) == std::vector{piece(art, {602, 196, 77, 13}, 156, 134)});
    CHECK(bar_of(100) == std::vector{piece(art, {602, 196, 155, 13}, 156, 134)});
    CHECK(bar_of(130) == std::vector{piece(art, {602, 196, 155, 13}, 156, 134)});
    CHECK(shows_centred(sprites_of({}), made.value_font, "0%", 233, 144));
    CHECK(shows_centred(sprites_of({.bash_progress = 50}), made.value_font, "50%", 233, 144));
}

TEST_CASE("Steam's screen of a lock has the words of its three buttons in capitals, and lights what the pointer is "
          "over") {
    const auto made = screen();
    const auto lock = sprites_of({});
    CHECK(shows_centred(lock, made.value_font, "OPEN", 278, 351));
    // The letters from U+00E0 on have capitals too.
    CHECK(shows_centred(lock, made.value_font, "FORCE \xC3\x89", 278, 377));
    CHECK(shows_centred(lock, made.value_font, "GO AWAY", 278, 403));
    CHECK(shows_centred(sprites_of({.effect = 3}), made.value_font, "STOP", 278, 351));
    // The words stay when the buttons no longer answer.
    CHECK(shows_centred(sprites_of({.running = true}), made.value_font, "OPEN", 278, 351));

    const Rect lit_button{621, 161, 112, 27};
    CHECK(!has(lock, piece(art, lit_button, 225, 335)));
    CHECK(has(sprites_of({}, Press{Action::Start}), piece(art, lit_button, 225, 335)));
    CHECK(has(sprites_of({}, Press{Action::Bash}), piece(art, lit_button, 225, 361)));
    CHECK(has(sprites_of({}, Press{Action::Leave}), piece(art, lit_button, 225, 387)));
    CHECK(!has(sprites_of({}, Press{Action::Leave}), piece(art, lit_button, 225, 335)));
    const Rect lit_cross{411, 189, 17, 17};
    CHECK(!has(lock, piece(art, lit_cross, 324, 32)));
    CHECK(has(sprites_of({}, Press{Action::Close}), piece(art, lit_cross, 324, 32)));
}

TEST_CASE("Steam's screen of a lock counts the seconds down at both sides of its caption, and says Go while the "
          "pointer runs") {
    const auto made = screen();
    const auto waiting = sprites_of({});
    CHECK(shows_centred(waiting, made.caption_font, "The Ring", 184, 188));
    CHECK(with_texture(waiting, 14).empty());
    CHECK(shows_centred(waiting, made.caption_font, "Picks", 122, 342));

    const auto soon = sprites_of({.countdown = 2.5F});
    CHECK(shows_centred(soon, made.caption_font, "...Soon...", 184, 188));
    CHECK(shows_centred(soon, made.countdown_font, "3", 91, 188));
    CHECK(shows_centred(soon, made.countdown_font, "3", 286, 188));
    CHECK(shows_centred(sprites_of({.countdown = 2.0F}), made.countdown_font, "2", 91, 188));
    CHECK(shows_centred(sprites_of({.countdown = 0.001F}), made.countdown_font, "1", 286, 188));

    const auto running = sprites_of({.running = true});
    CHECK(shows_centred(running, made.caption_font, "...Now...", 184, 188));
    CHECK(shows_centred(running, made.countdown_font, "Off", 91, 188));
    CHECK(shows_centred(running, made.countdown_font, "Off", 286, 188));
}

TEST_CASE("Steam's screen of a lock has the seven places of the ring 39 pixels apart, blue-grey until the pointer "
          "reaches them") {
    const std::array<std::uint8_t, 7> ring{8, 0, 3, 3, 5, 1, 9};
    // A symbol is 38 by 38 and 40 from the next in the texture, from 406 across: blue-grey at 16 down, coloured at 56.
    const auto place = [&](std::size_t index, bool coloured) {
        return piece(art, {406.0F + 40.0F * static_cast<float>(ring[index]), coloured ? 56.0F : 16.0F, 38, 38},
                     52.0F + 39.0F * static_cast<float>(index), 205);
    };
    const auto waiting = sprites_of({.inspect_chance = 100, .ring = ring});
    for (std::size_t index = 0; index < 6; ++index) {
        CHECK(has(waiting, place(index, false)));
    }
    // The game has nine symbols.
    CHECK(std::ranges::none_of(waiting, [](const Sprite& sprite) { return sprite.source.x == 406.0F + 40.0F * 9.0F; }));

    // The pointer is 2 places and a pixel and a half along: the third place has just been reached.
    const auto running = sprites_of({.ring = ring, .running = true, .position = 79.5F / 39.0F});
    CHECK(has(running, place(0, true)));
    CHECK(has(running, place(1, true)));
    CHECK(has(running, place(2, true)));
    CHECK(has(running, place(3, false)));
    CHECK(has(sprites_of({.ring = ring, .running = true, .position = 77.5F / 39.0F}), place(2, false)));

    SUBCASE("a black rectangle covers the ring until the pointer runs, less so the better the player sees it") {
        const auto cover_of = [](const Attempt& attempt) {
            const auto found = with_texture(sprites_of(attempt), white);
            return found.size() == 1 ? std::optional(found.front()) : std::nullopt;
        };
        CHECK(cover_of({}) == rectangle(52, 205, 272, 38, black(255)));
        CHECK(cover_of({.inspect_chance = 40}) == rectangle(52, 205, 272, 38, black(153)));
        CHECK(!cover_of({.inspect_chance = 100}));
        // It fades in the three seconds before the pointer runs.
        CHECK(cover_of({.countdown = 1.5F}) == rectangle(52, 205, 272, 38, black(127)));
        CHECK(!cover_of({.inspect_chance = 60, .countdown = 1.0F}));
    }
    SUBCASE("the pointer is the right edge of a red rectangle, 1 pixel wide at the least and no wider than the ring") {
        const auto pointer_of = [](float position, bool automatic = false) {
            const auto found = with_texture(
                sprites_of({.inspect_chance = 100, .running = true, .automatic = automatic, .position = position}),
                white);
            return found.size() == 1 ? std::optional(found.front()) : std::nullopt;
        };
        CHECK(pointer_of(0.0F) == rectangle(52, 205, 1, 38, red));
        CHECK(pointer_of(79.5F / 39.0F) == rectangle(52, 205, 79, 38, red));
        CHECK(pointer_of(9.0F) == rectangle(52, 205, 272, 38, red));
        // The attempt that the player makes by itself keeps the cover under it.
        const auto both = with_texture(sprites_of({.running = true, .automatic = true, .position = 1.0F}), white);
        CHECK(both == std::vector{rectangle(52, 205, 272, 38, black(255)), rectangle(52, 205, 39, 38, red)});
    }
}

TEST_CASE("Steam's screen of a lock has each symbol to find coloured in a frame, golden once it is found, and a "
          "square around the one that the pointer is over") {
    const Rect frame{411, 226, 56, 56};
    const auto symbol = [](std::uint8_t number, float row) { return Rect{406.0F + 40.0F * number, row, 38, 38}; };
    const auto waiting = sprites_of({.wanted_symbols = three_to_find});
    for (const float x : {52.0F, 106.0F, 160.0F}) {
        CHECK(has(waiting, piece(art, frame, x, 259)));
    }
    CHECK(has(waiting, piece(art, symbol(4, 56), 60, 267)));
    // What is found is golden only while the pointer runs.
    CHECK(has(waiting, piece(art, symbol(7, 56), 114, 267)));
    CHECK(has(waiting, piece(art, symbol(0, 56), 168, 267)));
    const auto running = sprites_of({.wanted_symbols = three_to_find, .running = true});
    CHECK(has(running, piece(art, symbol(4, 56), 60, 267)));
    CHECK(has(running, piece(art, symbol(7, 96), 114, 267)));
    CHECK(with_texture(running, highlight).empty());

    // The square is drawn over the frame and under the symbol.
    const auto lit = sprites_of({.wanted_symbols = three_to_find, .running = true}, Press{Action::Pick, 2});
    const std::vector<Sprite> third{piece(art, frame, 160, 259), piece(highlight, lit_square, 161, 260),
                                    piece(art, symbol(0, 56), 168, 267)};
    CHECK(!std::ranges::search(lit, third).empty());
    CHECK(with_texture(lit, highlight).size() == 1);

    SUBCASE("one symbol to find has two lines of a hint beside it") {
        const auto made = screen();
        const auto hinted = sprites_of({.wanted_symbols = std::span(three_to_find).first(1)});
        CHECK(shows(hinted, made.value_font, "^ Above", 126, 275));
        CHECK(shows(hinted, made.value_font, "< Here", 126, 300));
        CHECK(!shows(waiting, made.value_font, "^ Above", 126, 275));
        const auto by_itself = sprites_of({.wanted_symbols = std::span(three_to_find).first(1), .automatic = true});
        CHECK(!shows(by_itself, made.value_font, "^ Above", 126, 275));
    }
}

TEST_CASE("Steam's screen of a lock shows each of its three lockpicks that the player carries, and a square around "
          "the one that is chosen") {
    const ui::Region first{icons, {2, 2, 52, 52}};
    const ui::Region third{icons + 1, {110, 56, 52, 52}};
    Attempt attempt;
    attempt.lockpicks = {first, std::nullopt, third};
    const auto carried = sprites_of(attempt);
    CHECK(with_texture(carried, icons) == std::vector{piece(icons, first.source, 44, 352)});
    CHECK(with_texture(carried, icons + 1) == std::vector{piece(icons + 1, third.source, 152, 352)});
    CHECK(with_texture(carried, highlight).empty());
    CHECK(with_texture(sprites_of({}), icons).empty());

    attempt.chosen_lockpick = 2;
    const auto chosen = sprites_of(attempt);
    const std::vector<Sprite> with_square{piece(icons + 1, third.source, 152, 352),
                                          piece(highlight, lit_square, 153, 353)};
    CHECK(!std::ranges::search(chosen, with_square).empty());
    CHECK(with_texture(chosen, highlight).size() == 1);
    // The pointer over a lockpick lights it too.
    const auto lit = sprites_of(attempt, Press{Action::Choose, 0});
    CHECK(with_texture(lit, highlight) ==
          std::vector{piece(highlight, lit_square, 45, 353), piece(highlight, lit_square, 153, 353)});
}

TEST_CASE("a press on Steam's screen of a lock is on a button that answers, on the cross, on a symbol to find while "
          "the pointer runs, or on a lockpick until it runs") {
    const auto made = screen();
    // At `x`, `y` of the panel.
    const auto pressed = [&](const Attempt& attempt, float x, float y) {
        return made.pressed(attempt, left + x, top + y, 1280.0F, 1024.0F);
    };
    Attempt waiting{.wanted_symbols = three_to_find};
    waiting.lockpicks = {ui::Region{icons, {2, 2, 52, 52}}, std::nullopt, ui::Region{icons, {56, 2, 52, 52}}};

    // The buttons are 112 by 27, at 225 across and every 26 down from 335.
    CHECK(pressed(waiting, 225, 335) == Press{Action::Start});
    CHECK(pressed(waiting, 336, 360) == Press{Action::Start});
    CHECK(pressed(waiting, 300, 362) == Press{Action::Bash});
    CHECK(pressed(waiting, 300, 400) == Press{Action::Leave});
    CHECK(!pressed(waiting, 224, 340));
    CHECK(!pressed(waiting, 337, 340));
    CHECK(!pressed(waiting, 300, 414));
    // The cross is 17 by 17 at 324, 32.
    CHECK(pressed(waiting, 324, 32) == Press{Action::Close});
    CHECK(pressed(waiting, 340, 48) == Press{Action::Close});
    CHECK(!pressed(waiting, 341, 40));

    // Only LEAVE and the cross answer once the player has started, and at a lock that is jammed.
    Attempt soon = waiting;
    soon.countdown = 2.0F;
    Attempt running = waiting;
    running.running = true;
    Attempt jammed = waiting;
    jammed.jammed = true;
    for (const auto& attempt : {soon, running, jammed}) {
        CHECK(!pressed(attempt, 300, 340));
        CHECK(!pressed(attempt, 300, 362));
        CHECK(pressed(attempt, 300, 400) == Press{Action::Leave});
        CHECK(pressed(attempt, 330, 40) == Press{Action::Close});
    }
    // A trap is never jammed.
    jammed.effect = 3;
    CHECK(pressed(jammed, 300, 340) == Press{Action::Start});

    // The frames of the symbols are 56 by 56, at 259 down and every 54 across from 52.
    CHECK(!pressed(waiting, 60, 270));
    CHECK(!pressed(soon, 60, 270));
    CHECK(pressed(running, 52, 259) == Press{Action::Pick, 0});
    CHECK(pressed(running, 200, 300) == Press{Action::Pick, 2});
    CHECK(!pressed(running, 51, 270));
    CHECK(!pressed(running, 60, 315));
    // Not the symbol that is found.
    CHECK(!pressed(running, 130, 270));
    Attempt by_itself = running;
    by_itself.automatic = true;
    CHECK(!pressed(by_itself, 60, 270));

    // The places of the lockpicks are 56 by 56, at 352 down and every 54 across from 44.
    CHECK(pressed(waiting, 44, 352) == Press{Action::Choose, 0});
    CHECK(pressed(waiting, 170, 400) == Press{Action::Choose, 2});
    CHECK(pressed(soon, 60, 360) == Press{Action::Choose, 0});
    // Not the lockpick that the player does not carry.
    CHECK(!pressed(waiting, 120, 360));
    CHECK(!pressed(running, 60, 360));
    by_itself.running = false;
    CHECK(!pressed(by_itself, 60, 360));

    SUBCASE("on a wider screen the places to press are where the panel is drawn") {
        // The panel has its top left corner at 1,095, 312 there, and is 1.125 times as wide.
        CHECK(made.pressed(waiting, 1095.0F + 300.0F * 1.125F, 312.0F + 400.0F * 1.0546875F, 1920.0F, 1080.0F) ==
              Press{Action::Leave});
        CHECK(!made.pressed(waiting, left + 300.0F, top + 400.0F, 1920.0F, 1080.0F));
    }
}
