#include <doctest/doctest.h>

#include "game/ui_pointer.h"

#include <optional>

using Button = Pointer::Button;

TEST_CASE("a press and its release within one frame are two events of the pointer, each seen once") {
    Pointer pointer{.x = 10.0F, .y = 20.0F};
    pointer.press(Button::Left);
    CHECK(pointer.pressed == Button::Left);
    CHECK(!pointer.released);
    CHECK(pointer.held);
    pointer = pointer.at_rest();
    CHECK(!pointer.pressed);
    CHECK(pointer.held);
    pointer.release(Button::Left);
    CHECK(!pointer.pressed);
    CHECK(pointer.released == Button::Left);
    CHECK(!pointer.held);
    pointer = pointer.at_rest();
    CHECK(!pointer.released);
    CHECK(pointer.x == 10.0F);
    CHECK(pointer.y == 20.0F);
}

TEST_CASE("the left button stays held while the pointer moves, turns its wheel and presses the right button") {
    Pointer pointer;
    pointer.press(Button::Left);
    pointer = pointer.at_rest();
    pointer.x = 30.0F;
    CHECK(pointer.held);
    CHECK(!pointer.pressed);
    pointer = pointer.at_rest();
    pointer.wheel = -2;
    CHECK(pointer.at_rest().wheel == 0);
    pointer = pointer.at_rest();
    pointer.press(Button::Right);
    pointer = pointer.at_rest();
    pointer.release(Button::Right);
    CHECK(pointer.released == Button::Right);
    CHECK(pointer.held);
    CHECK(pointer.x == 30.0F);
}

TEST_CASE("the right button is never held, and a left button that is not held is not released") {
    Pointer pointer;
    pointer.press(Button::Right);
    CHECK(pointer.pressed == Button::Right);
    CHECK(!pointer.held);
    pointer = pointer.at_rest();
    pointer.release(Button::Left);
    CHECK(!pointer.released);
}
