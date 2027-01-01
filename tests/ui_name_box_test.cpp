#include <doctest/doctest.h>

#include "engine/ui/name_box.h"
#include "ui_sprites.h"

#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::NameBox;
using ui::Sprite;
using Answer = NameBox::Answer;
using Key = NameBox::Key;

namespace {

NameBox made_box(float advance = 4) { return {.box = {1, 320, 155}, .font = font_of(2, advance), .title = "Call It"}; }

std::vector<Sprite> sprites_of(const NameBox::State& state, float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    made_box().add(sprites, state, width, height);
    return sprites;
}

} // namespace

TEST_CASE("the naming box is in the middle of the screen with its title, the name and a cursor after it") {
    const auto made = made_box();
    NameBox::State state{.name = "Well"};
    const auto sprites = sprites_of(state);
    CHECK(sprites.front() == whole(made.box, 234, 223));
    CHECK(shows(sprites, made.font, "Call It", 400 - 14, 242));
    CHECK(shows(sprites, made.font, "Well", 400 - 8, 324));
    CHECK(!shows(sprites, made.font, "\x03", 409, 324));

    state.shows_cursor = true;
    CHECK(shows(sprites_of(state), made.font, "\x03", 409, 324));
    CHECK(shows(sprites_of({.shows_cursor = true}), made.font, "\x03", 401, 324));

    // 1066 pixels of the layout, whose half is 533, at 1.8 pixels of the screen each.
    const auto wide = sprites_of(state, 1920, 1080);
    CHECK(wide.front().target.x == doctest::Approx(367 * 1.8F));
    CHECK(wide.front().target.y == doctest::Approx(223 * 1.8F));
    CHECK(wide.back().target.x == doctest::Approx(542 * 1.8F));
    CHECK(wide.back().target.y == doctest::Approx(324 * 1.8F));
}

TEST_CASE("the cursor of the naming box comes and goes every 200 ms") {
    NameBox::State state;
    state.advance(0.125F);
    CHECK(!state.shows_cursor);
    state.advance(0.125F);
    CHECK(state.shows_cursor);
    state.advance(0.125F);
    CHECK(state.shows_cursor);
    state.advance(0.125F);
    CHECK(!state.shows_cursor);
}

TEST_CASE("a name takes 28 characters, and no more than there is room for") {
    SUBCASE("characters") {
        const auto made = made_box();
        NameBox::State state{.name = "\u00e9"};
        made.type(state, std::string(40, 'a'));
        CHECK(state.name == "\u00e9" + std::string(27, 'a'));
    }
    SUBCASE("width") {
        const auto made = made_box(10);
        NameBox::State state;
        made.type(state, std::string(40, 'a'));
        CHECK(state.name == std::string(14, 'a'));
    }
    SUBCASE("a character that is narrow enough goes where a wide one does not") {
        auto made = made_box(10);
        made.font.glyphs['i'].advance = 2;
        NameBox::State state;
        made.type(state, std::string(13, 'a') + "iai");
        CHECK(state.name == std::string(13, 'a') + "ii");
    }
}

TEST_CASE("a name takes only characters that the font has") {
    auto made = made_box();
    NameBox::State state;
    made.type(state, "a\nb\x7F\u0142\u9F8D");
    CHECK(state.name == "ab\x7F");

    // With the fallback font, its characters are those that show.
    for (const char32_t character : {U'a', U'b', U'\u0142'}) {
        made.font.fallback[character] = {{0, 0, 4, 8}, 4};
    }
    state.name.clear();
    made.type(state, "a\nb\x7F\u0142\u9F8D");
    CHECK(state.name == "ab\u0142");
}

TEST_CASE("the naming box answers to four keys") {
    NameBox::State state{.name = "a\u00e9\u0142"};
    CHECK(state.press(Key::Backspace) == std::nullopt);
    CHECK(state.name == "a\u00e9");
    CHECK(state.press(Key::Backspace) == std::nullopt);
    CHECK(state.name == "a");
    CHECK(state.press(Key::Enter) == Answer::Done);
    CHECK(state.press(Key::Escape) == Answer::GivenUp);
    CHECK(state.name == "a");
    state.press(Key::Backspace);
    state.press(Key::Backspace);
    CHECK(state.name.empty());

    state.name = "Well";
    CHECK(state.press(Key::Clear) == std::nullopt);
    CHECK(state.name.empty());
}
