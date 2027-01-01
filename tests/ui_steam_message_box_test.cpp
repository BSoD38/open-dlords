#include <doctest/doctest.h>

#include "engine/ui/steam_message_box.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamMessageBox;
using Answer = SteamMessageBox::Answer;
using Message = SteamMessageBox::Message;

namespace {

constexpr std::uint32_t art = 1;

// Invented words.
SteamMessageBox made_box() {
    return {.texture = {art, 768.0F, 512.0F},
            .text_font = font_of(2, 9.0F),
            .word_font = font_of(3, 7.0F),
            .lit_word_font = font_of(4, 8.0F),
            .yes_word = "AYE",
            .no_word = "NAY",
            .ok_word = "FINE"};
}

std::vector<Sprite> sprites_of(const Message& message, std::optional<Answer> lit = std::nullopt, float width = 1280.0F,
                               float height = 1024.0F) {
    std::vector<Sprite> sprites;
    made_box().add(sprites, message, lit, width, height);
    return sprites;
}

Sprite piece(const Rect& source, const Rect& target) { return {art, source, target, Filter::Linear}; }

constexpr Rect box{0, 0, 572, 242};
constexpr Rect button{17, 259, 144, 52};
constexpr Rect lit_button{17, 324, 144, 52};
const Message question{.text = "Eat It?", .asks = true};
const Message statement{.text = "Too Hot"};

} // namespace

TEST_CASE("Steam's message box has a question with YES at the left and NO at the right, or a message with OK") {
    const auto made = made_box();
    const auto box_piece = piece(box, {354, 651, 572, 242});
    const Rect left{419, 787, 144, 52};
    const Rect right{717, 787, 144, 52};

    SUBCASE("a question") {
        const auto sprites = sprites_of(question);
        CHECK(with_texture(sprites, art) == std::vector{box_piece, piece(button, right), piece(button, left)});
        // Half of 63, and of 21: a half of a pixel is cut off.
        CHECK(shows(sprites, made.text_font, "Eat It?", 640 - 31, 726));
        CHECK(shows(sprites, made.word_font, "AYE", 491 - 10, 811));
        CHECK(shows(sprites, made.word_font, "NAY", 789 - 10, 811));
    }
    SUBCASE("the button under the pointer is lit, with its word in another font") {
        const auto yes = sprites_of(question, Answer::Yes);
        CHECK(with_texture(yes, art) == std::vector{box_piece, piece(button, right), piece(lit_button, left)});
        CHECK(shows(yes, made.lit_word_font, "AYE", 491 - 12, 811));
        CHECK(shows(yes, made.word_font, "NAY", 789 - 10, 811));
        const auto no = sprites_of(question, Answer::No);
        CHECK(with_texture(no, art) == std::vector{box_piece, piece(lit_button, right), piece(button, left)});
        CHECK(shows(no, made.word_font, "AYE", 491 - 10, 811));
        CHECK(shows(no, made.lit_word_font, "NAY", 789 - 12, 811));
    }
    SUBCASE("a message has OK alone, at the place of NO") {
        const auto sprites = sprites_of(statement);
        CHECK(with_texture(sprites, art) == std::vector{box_piece, piece(button, right)});
        CHECK(shows(sprites, made.text_font, "Too Hot", 640 - 31, 726));
        CHECK(shows(sprites, made.word_font, "FINE", 789 - 14, 811));
        const auto lit = sprites_of(statement, Answer::Yes);
        CHECK(with_texture(lit, art) == std::vector{box_piece, piece(lit_button, right)});
        CHECK(shows(lit, made.lit_word_font, "FINE", 789 - 16, 811));
    }
}

TEST_CASE("Steam's message box stays in the middle of a wide screen") {
    // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area of 4:3 starts 240 pixels in.
    const auto sprites = sprites_of(question, std::nullopt, 1920.0F, 1080.0F);
    CHECK(with_texture(sprites, art) ==
          std::vector{piece(box, {638, 687, 644, 255}), piece(button, {1047, 830, 162, 55}),
                      piece(button, {711, 830, 162, 55})});
    std::vector<Sprite> text;
    ui::add_text(text, made_box().text_font, "Eat It?", (640 - 31) * 1.125F + 240, 726 * 1.0546875F, {1, 1, 1, 1},
                 {1.125F, 1.0546875F});
    CHECK(with_texture(sprites, 2) == text);
}

TEST_CASE("a press on a button of Steam's message box answers it") {
    const auto pressed = [](const Message& message, float x, float y) {
        return SteamMessageBox::pressed(message, x, y, 1280, 1024);
    };
    CHECK(pressed(question, 419, 787) == Answer::Yes);
    CHECK(pressed(question, 562, 838) == Answer::Yes);
    CHECK(pressed(question, 418, 787) == std::nullopt);
    CHECK(pressed(question, 419, 786) == std::nullopt);
    CHECK(pressed(question, 563, 838) == std::nullopt);
    CHECK(pressed(question, 562, 839) == std::nullopt);
    CHECK(pressed(question, 717, 787) == Answer::No);
    CHECK(pressed(question, 860, 838) == Answer::No);
    CHECK(pressed(question, 716, 787) == std::nullopt);
    CHECK(pressed(question, 861, 838) == std::nullopt);
    CHECK(pressed(question, 640, 726) == std::nullopt);

    CHECK(pressed(statement, 717, 787) == Answer::Yes);
    CHECK(pressed(statement, 860, 838) == Answer::Yes);
    CHECK(pressed(statement, 419, 787) == std::nullopt);

    const auto pressed_wide = [](float x, float y) { return SteamMessageBox::pressed(question, x, y, 1920, 1080); };
    CHECK(pressed_wide(712, 831) == Answer::Yes);
    CHECK(pressed_wide(710, 831) == std::nullopt);
    CHECK(pressed_wide(1207, 884) == Answer::No);
    CHECK(pressed_wide(1210, 884) == std::nullopt);
}
