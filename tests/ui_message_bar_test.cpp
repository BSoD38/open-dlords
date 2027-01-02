#include <doctest/doctest.h>

#include "engine/ui/message_bar.h"
#include "tests/ui_sprites.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::MessageBar;
using ui::Sprite;

namespace {

constexpr MessageBar::InteractableName no_name;

MessageBar bar_with_art() {
    MessageBar bar;
    bar.plate = {1, 220, 21};
    bar.divider = {2, 9, 17};
    bar.health = {ui::Texture{3, 88, 11}, ui::Texture{4, 88, 11}, ui::Texture{5, 88, 11}};
    bar.text_font = font_of(6, 8);
    bar.number_font = font_of(7, 6);
    bar.critical_word = "CRITICAL";
    bar.dies_word = "DIES";
    return bar;
}

std::vector<Sprite> sprites_of(const MessageBar& bar, const MessageBar::InteractableName& interactable = no_name,
                               float width = 800.0F, float height = 600.0F) {
    std::vector<Sprite> sprites;
    bar.add(sprites, interactable, width, height);
    return sprites;
}

std::string written(const std::vector<Sprite>& sprites, std::uint32_t font) {
    std::string text;
    for (const auto& sprite : with_texture(sprites, font)) {
        text += static_cast<char>(sprite.source.x);
    }
    return text;
}

// The text in the font of the notices, with a door ahead.
std::string shown(const MessageBar& bar) { return written(sprites_of(bar, {.name = "door"}), 6); }

Sprite piece(const ui::Texture& texture, float source_x, float width, float x, float y) {
    return {texture.number, {source_x, 0, width, texture.height}, {x, y, width, texture.height}, ui::Filter::Nearest};
}

} // namespace

TEST_CASE("the bar names what is ahead while it has nothing else to show, and is not there without that") {
    auto bar = bar_with_art();
    CHECK(sprites_of(bar).empty());
    CHECK(shown(bar) == "DOOR");
    bar.push("hat acquired");
    CHECK(shown(bar) == "HAT ACQUIRED");
    bar.advance(1.375F);
    CHECK(shown(bar) == "HAT ACQUIRED");
    bar.advance(0.125F);
    CHECK(shown(bar) == "DOOR");
    bar.push(MessageBar::Damage{"rat", 3, 5, 8});
    CHECK(shown(bar) == "RAT");
    bar.advance(0.875F);
    CHECK(shown(bar) == "RAT");
    bar.advance(0.125F);
    CHECK(shown(bar) == "DOOR");
}

TEST_CASE("a notice on the bar takes the place of any other text, and one that waits comes after it") {
    auto bar = bar_with_art();
    SUBCASE("one that waits for nothing shows at once") {
        bar.push("5 exp", true);
        CHECK(shown(bar) == "5 EXP");
    }
    SUBCASE("the last one that waits comes, for its whole time") {
        bar.push("hat");
        bar.push("5 exp", true);
        bar.push("6 exp", true);
        CHECK(shown(bar) == "HAT");
        bar.advance(60.0F);
        CHECK(shown(bar) == "6 EXP");
        bar.advance(1.375F);
        CHECK(shown(bar) == "6 EXP");
        bar.advance(0.125F);
        CHECK(shown(bar) == "DOOR");
    }
    SUBCASE("a notice that does not wait drops the one that does") {
        bar.push("hat");
        bar.push("5 exp", true);
        bar.push("key");
        CHECK(shown(bar) == "KEY");
        bar.advance(1.5F);
        CHECK(shown(bar) == "DOOR");
    }
    SUBCASE("damage does not") {
        bar.push("hat");
        bar.push("5 exp", true);
        bar.push(MessageBar::Damage{"rat", 3, 5, 8});
        CHECK(shown(bar) == "RAT");
        bar.advance(1.0F);
        CHECK(shown(bar) == "5 EXP");
    }
    SUBCASE("it can be cleared of both") {
        bar.push("hat");
        bar.push("5 exp", true);
        bar.clear();
        CHECK(shown(bar) == "DOOR");
        bar.advance(60.0F);
        CHECK(shown(bar) == "DOOR");
    }
}

TEST_CASE("the plate of a notice is as wide as its text asks for, and the longest text goes past its ends") {
    auto bar = bar_with_art();
    const auto check = [&](const MessageBar::InteractableName& interactable, const ui::Font& font, float half,
                           float art) {
        const auto sprites = sprites_of(bar, interactable);
        const auto plate = with_texture(sprites, 1);
        REQUIRE(plate.size() == 2);
        CHECK(plate[0] == piece(bar.plate, 0, art, 400.0F - half, 571));
        CHECK(plate[1] == piece(bar.plate, 220.0F - art, art, 400, 571));
        const auto width = static_cast<float>(interactable.name.size()) * font.glyphs['A'].advance;
        CHECK(shows(sprites, font, interactable.name, 400.0F - width / 2.0F, 576));
    };
    check({.name = "CHEST"}, bar.text_font, 70, 70);
    check({.name = std::string(20, 'A')}, bar.text_font, 96, 96);
    check({.name = std::string(60, 'A')}, bar.text_font, 256, 220);
    check({.name = "CAVE", .is_passage = true}, bar.number_font, 110, 110);
    check({.name = std::string(40, 'A'), .is_passage = true}, bar.number_font, 136, 136);
}

TEST_CASE("the bar of the damage has the name, the health that is left in its colour, and the number") {
    auto bar = bar_with_art();
    const auto sprites_after = [&](const MessageBar::Damage& damage) {
        bar.push(damage);
        return sprites_of(bar);
    };
    // A name of 24 pixels, and the health of 40 hit points, which is 35 wide.
    auto sprites = sprites_after({"rat", 12, 30, 40});
    CHECK(with_texture(sprites, 1) ==
          std::vector{piece(bar.plate, 0, 45, 358, 571), piece(bar.plate, 181, 39, 403, 571)});
    CHECK(with_texture(sprites, 2) == std::vector{whole(bar.divider, 394, 573)});
    CHECK(with_texture(sprites, 3) == std::vector{piece(bar.health[0], 0, 26, 402, 576)});
    CHECK(shows(sprites, bar.text_font, "RAT", 368, 576));
    CHECK(shows(sprites, bar.number_font, "12", 413, 576));

    const auto health_of = [&](int left, int most) {
        for (const std::uint32_t texture : {3U, 4U, 5U}) {
            if (const auto found = with_texture(sprites_after({"rat", 1, left, most}), texture); !found.empty()) {
                return std::pair{texture, found.front().source.width};
            }
        }
        return std::pair{0U, 0.0F};
    };
    CHECK(health_of(40, 40) == std::pair{3U, 35.0F});
    CHECK(health_of(20, 40) == std::pair{3U, 17.0F});
    CHECK(health_of(19, 40) == std::pair{4U, 16.0F});
    CHECK(health_of(8, 40) == std::pair{4U, 7.0F});
    CHECK(health_of(7, 40) == std::pair{5U, 6.0F});
    CHECK(health_of(1, 40) == std::pair{5U, 1.0F});
    CHECK(health_of(0, 40) == std::pair{0U, 0.0F});
    CHECK(health_of(100, 100) == std::pair{3U, 50.0F});
    CHECK(health_of(101, 101) == std::pair{3U, 60.0F});
    CHECK(health_of(900, 900) == std::pair{3U, 88.0F});
}

TEST_CASE("the bar says of a target that it dies, or that the blow was a killing one, and grows for a wide word") {
    auto bar = bar_with_art();
    // "DIES" is 24 pixels wide, in the 45 that 80 hit points ask for.
    bar.push(MessageBar::Damage{"rat", 12, -3, 80});
    auto sprites = sprites_of(bar);
    CHECK(with_texture(sprites, 1).front().target.x == 353.0F);
    CHECK(shows(sprites, bar.number_font, "DIES", 404, 576));
    // "CRITICAL" is 48 wide and asks for 52.
    bar.push(MessageBar::Damage{"rat", 12, 0, 80, true});
    sprites = sprites_of(bar);
    CHECK(with_texture(sprites, 1).back() == piece(bar.plate, 164, 56, 395, 571));
    CHECK(shows(sprites, bar.number_font, "CRITICAL", 394, 576));
}

TEST_CASE("the name of a target is cut to 150 pixels on the bar") {
    auto bar = bar_with_art();
    bar.push(MessageBar::Damage{std::string(30, 'a'), 1, 1, 1});
    CHECK(shown(bar) == std::string(18, 'A'));
}

TEST_CASE("the bar is at the bottom of a screen of any size, in its middle") {
    auto bar = bar_with_art();
    const auto plate = with_texture(sprites_of(bar, {.name = "CHEST"}, 1920, 1200), 1);
    REQUIRE(plate.size() == 2);
    CHECK(plate[0].target == ui::Rect{820, 1142, 140, 42});
    CHECK(plate[1].target == ui::Rect{960, 1142, 140, 42});
}
