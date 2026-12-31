#pragma once

#include <cstdint>
#include <optional>
#include <utility>

// The pointer of the mouse, which a page gets once for each event of it. `pressed`, `released` and `wheel` are what that
// event did.
struct Pointer {
    enum class Button : std::uint8_t { Left, Right };

    // In pixels of the screen. Outside it until the mouse has moved.
    float x = -1.0F;
    float y = -1.0F;
    // Whether the left button is down. When the window loses the focus this ends without `released`: whatever is
    // dragged stays where it is.
    bool held = false;
    std::optional<Button> pressed{};
    std::optional<Button> released{};
    // In whole steps, above 0 away from the player.
    int wheel = 0;

    void press(Button button) {
        pressed = button;
        held = held || button == Button::Left;
    }
    void release(Button button) {
        if (button == Button::Right || std::exchange(held, false)) {
            released = button;
        }
    }
    // The pointer between two events.
    Pointer at_rest() const { return {.x = x, .y = y, .held = held}; }
};
