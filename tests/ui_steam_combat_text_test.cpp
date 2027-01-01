#include <doctest/doctest.h>

#include "engine/ui/steam_combat_text.h"
#include "tests/ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Sprite;
using ui::SteamCombatText;
using enum SteamCombatText::Kind;
using enum SteamCombatText::Look;
using Place = SteamCombatText::Place;

namespace {

constexpr std::uint32_t rat = 7;
constexpr std::uint32_t me = 1;

// The texture of each font is its look, and the character code of a glyph is where it is in the texture.
SteamCombatText text_with_fonts() {
    SteamCombatText made;
    for (std::size_t look = 0; look < made.fonts.size(); ++look) {
        made.fonts[look] = font_of(static_cast<std::uint32_t>(look), 10);
    }
    made.words = {"Missed", "Dodged", "Parried", "Block", "Not now", "No target"};
    return made;
}

std::vector<Sprite> sprites_of(const SteamCombatText& text, const SteamCombatText::PlaceOf& place_of,
                               float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    text.add(sprites, place_of, width, height);
    return sprites;
}

std::optional<Place> in_the_middle(std::uint32_t) { return Place{640.0F, 512.0F}; }

} // namespace

TEST_CASE("the combat text of Steam says what a hit did, in the colour of its kind") {
    const auto shown = [](SteamCombatText::Kind kind, bool is_player, int amount = 0) {
        auto text = text_with_fonts();
        text.push(kind, rat, is_player, amount);
        std::pair<SteamCombatText::Look, std::string> found;
        for (const auto& sprite : sprites_of(text, in_the_middle)) {
            found.first = static_cast<SteamCombatText::Look>(sprite.texture);
            found.second += static_cast<char>(sprite.source.x);
        }
        return found;
    };
    CHECK(shown(Damage, false, 12) == std::pair{Gold, std::string("12")});
    CHECK(shown(Damage, true, 12) == std::pair{Red, std::string("12")});
    CHECK(shown(CriticalDamage, false, 12) == std::pair{White, std::string("12 (2x)")});
    CHECK(shown(CriticalDamage, true, 12) == std::pair{White, std::string("12 (2x)")});
    CHECK(shown(Healed, true, 12) == std::pair{Blue, std::string("+12")});
    CHECK(shown(Missed, false) == std::pair{Gold, std::string("Missed")});
    CHECK(shown(Dodged, false) == std::pair{Gold, std::string("Dodged")});
    CHECK(shown(Parried, false) == std::pair{Gold, std::string("Parried")});
    CHECK(shown(Blocked, false) == std::pair{Gold, std::string("Block")});
    CHECK(shown(CannotNow, true) == std::pair{Red, std::string("Not now")});
    CHECK(shown(NeedsTarget, true) == std::pair{Red, std::string("No target")});
}

TEST_CASE("a combat text rises faster and faster, and is gone once it is 200 pixels up") {
    auto text = text_with_fonts();
    text.push(Damage, rat, false, 123);
    const auto check_at = [&](float y) {
        const auto sprites = sprites_of(text, in_the_middle);
        CHECK(sprites.size() == 3);
        CHECK(shows(sprites, text.fonts[0], "123", 625, y));
    };
    check_at(512);
    text.advance(0.5F);
    check_at(487);
    text.advance(0.5F);
    check_at(412);
    text.advance(0.375F);
    check_at(323);
    text.advance(0.0625F);
    CHECK(sprites_of(text, in_the_middle).empty());
}

TEST_CASE("each combat text has an age of its own and follows whom it is over, and no more than 32 are held") {
    auto text = text_with_fonts();
    text.push(Damage, rat, false, 1);
    text.advance(1.0F);
    text.push(Damage, me, true, 2);
    const auto sprites = sprites_of(text, [](std::uint32_t number) {
        return number == rat ? Place{100.0F, 300.0F} : Place{700.0F, 800.0F};
    });
    CHECK(sprites.size() == 2);
    CHECK(shows(sprites, text.fonts[0], "1", 95, 200));
    CHECK(shows(sprites, text.fonts[1], "2", 695, 800));

    for (int i = 0; i < 40; ++i) {
        text.push(Damage, me, true, 3);
    }
    CHECK(sprites_of(text, in_the_middle).size() == 32);
}

TEST_CASE("a combat text without a place on the screen is not drawn, and its age goes on") {
    auto text = text_with_fonts();
    text.push(Damage, rat, false, 1);
    CHECK(sprites_of(text, [](std::uint32_t) { return std::nullopt; }).empty());
    text.advance(1.0F);
    CHECK(shows(sprites_of(text, in_the_middle), text.fonts[0], "1", 635, 412));
}

TEST_CASE("a combat text is over its place anywhere on a wide screen") {
    auto text = text_with_fonts();
    text.push(Damage, rat, false, 12);
    text.advance(1.0F);
    // A pixel of the layout is 1.125 wide and 1.0546875 high.
    const auto sprites = sprites_of(text, [](std::uint32_t) { return Place{1800.0F, 540.0F}; }, 1920, 1080);
    REQUIRE(sprites.size() == 2);
    CHECK(sprites[0].target.x == doctest::Approx(1800.0F - 10.0F * 1.125F));
    CHECK(sprites[0].target.y == doctest::Approx(540.0F - 100.0F * 1.0546875F));
}
