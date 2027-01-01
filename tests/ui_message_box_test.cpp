#include <doctest/doctest.h>

#include "engine/ui/message_box.h"
#include "ui_sprites.h"

#include <optional>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::MessageBox;
using ui::Sprite;
using Answer = MessageBox::Answer;
using Message = MessageBox::Message;

namespace {

// The sizes are those of the game, by which the box finds what is pressed.
MessageBox made_box() {
    return {.box = {1, 320, 155}, .yes = {2, 35, 35}, .no = {3, 35, 35}, .ok = {4, 35, 35}, .text_font = font_of(5, 8)};
}

std::vector<Sprite> sprites_of(const Message& message, float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    made_box().add(sprites, message, width, height);
    return sprites;
}

} // namespace

TEST_CASE("the message box stands below the middle of the screen, with a question or with a message") {
    const auto made = made_box();
    const auto shown = [&](const std::vector<Sprite>& sprites, std::string_view line, float y) {
        return shows(sprites, made.text_font, line, 400.0F - 4.0F * static_cast<float>(line.size()), y);
    };

    SUBCASE("a question has YES and NO, and two lines") {
        const auto sprites = sprites_of({.text = "Eat It?~Now?", .asks = true});
        CHECK(sprites.front() == whole(made.box, 234, 395));
        CHECK(with_texture(sprites, 2) == std::vector{whole(made.yes, 271, 451)});
        CHECK(with_texture(sprites, 3) == std::vector{whole(made.no, 496, 451)});
        CHECK(with_texture(sprites, 4).empty());
        CHECK(shown(sprites, "Eat It?", 413));
        CHECK(shown(sprites, "Now?", 432));
    }
    SUBCASE("any other message has OK at both places") {
        const auto sprites = sprites_of({.text = "Too Hot"});
        CHECK(sprites.front() == whole(made.box, 234, 395));
        CHECK(with_texture(sprites, 4) == std::vector{whole(made.ok, 271, 451), whole(made.ok, 496, 451)});
        CHECK(with_texture(sprites, 2).empty());
        CHECK(with_texture(sprites, 3).empty());
        CHECK(shown(sprites, "Too Hot", 417));
    }
    SUBCASE("its lines move up to make room for a third") {
        const auto two = sprites_of({.text = "Too Hot~Wait"});
        CHECK(shown(two, "Too Hot", 417));
        CHECK(shown(two, "Wait", 427));
        const auto three = sprites_of({.text = "Too Hot~Wait~Blow"});
        CHECK(shown(three, "Too Hot", 409));
        CHECK(shown(three, "Wait", 419));
        CHECK(shown(three, "Blow", 439));
    }
    SUBCASE("a new line past the last one is a character of it") {
        CHECK(shown(sprites_of({.text = "A~B~C", .asks = true}), "B~C", 432));
        CHECK(shown(sprites_of({.text = "A~B~C~D"}), "C~D", 439));
    }
    SUBCASE("words have a capital, but not after two characters that are no letters") {
        CHECK(shown(sprites_of({.text = "it's not OK~in: a.b"}), "It's Not OK", 417));
        CHECK(shown(sprites_of({.text = "it's not OK~in: a.b"}), "In: a.B", 427));
        CHECK(shows(sprites_of({.text = "cr\u00e9er"}), made.text_font, "Cr\u00e9er", 400 - 20, 417));
    }
}

TEST_CASE("the message box is as large as the height of the screen makes it") {
    // 1066 pixels of the layout, whose half is 533, at 1.8 pixels of the screen each.
    const auto sprites = sprites_of({.text = "Too Hot"}, 1920, 1080);
    const auto check = [](const ui::Rect& place, float x, float y, float width, float height) {
        CHECK(place.x == doctest::Approx(x * 1.8F));
        CHECK(place.y == doctest::Approx(y * 1.8F));
        CHECK(place.width == doctest::Approx(width * 1.8F));
        CHECK(place.height == doctest::Approx(height * 1.8F));
    };
    check(sprites.front().target, 367, 395, 320, 155);
    const auto buttons = with_texture(sprites, 4);
    REQUIRE(buttons.size() == 2);
    check(buttons[0].target, 404, 451, 35, 35);
    check(buttons[1].target, 629, 451, 35, 35);
    const auto glyphs = with_texture(sprites, 5);
    REQUIRE(!glyphs.empty());
    check(glyphs.front().target, 533 - 28, 417, 4, 8);
}

TEST_CASE("a press on a button of the message box answers it") {
    const auto made = made_box();
    const Message question{.text = "Eat It?", .asks = true};
    const auto pressed = [&](float x, float y) { return made.pressed(question, x, y, 800, 600); };
    CHECK(pressed(271, 451) == Answer::Yes);
    CHECK(pressed(305, 485) == Answer::Yes);
    CHECK(pressed(270, 451) == std::nullopt);
    CHECK(pressed(271, 450) == std::nullopt);
    CHECK(pressed(306, 485) == std::nullopt);
    CHECK(pressed(305, 486) == std::nullopt);
    CHECK(pressed(496, 451) == Answer::No);
    CHECK(pressed(530, 485) == Answer::No);
    CHECK(pressed(495, 451) == std::nullopt);
    CHECK(pressed(531, 485) == std::nullopt);
    CHECK(pressed(400, 420) == std::nullopt);

    CHECK(made.pressed({.text = "Too Hot"}, 271, 451, 800, 600) == Answer::Yes);
    CHECK(made.pressed({.text = "Too Hot"}, 530, 485, 800, 600) == Answer::Yes);
    CHECK(made.pressed({.text = "Too Hot"}, 400, 460, 800, 600) == std::nullopt);

    CHECK(made.pressed(question, 629.5F * 1.8F, 451.5F * 1.8F, 1920, 1080) == Answer::No);
    CHECK(made.pressed(question, 628.5F * 1.8F, 451.5F * 1.8F, 1920, 1080) == std::nullopt);
}
