#pragma once

#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace odl::ui {

// A name while the player types it in the naming box of either version (1.5C `004db680`, steam `004f4700`).
struct TypedName {
    // `Clear` is the key of that name: 5 on the number pad without Num Lock.
    enum class Key : std::uint8_t { Backspace, Clear, Enter, Escape };
    enum class Answer : std::uint8_t { Done, GivenUp };
    // How long the cursor shows, and how long it does not.
    static constexpr float cursor_seconds = 0.2F;

    // In UTF-8. What the box opens with is the name that there is.
    std::string name{};
    bool shows_cursor = false;
    float seconds_to_turn = cursor_seconds;

    // To be called once a frame, with the seconds since the last call.
    void advance(float seconds);
    // Answers when the key closes the box.
    std::optional<Answer> press(Key key);
    // Adds each character of `text`, in UTF-8, that `font` has and that leaves the name no longer than
    // `max_characters` and no wider than `max_width` at a scale of 1.
    void type(const Font& font, std::string_view text, std::size_t max_characters, float max_width);
};

} // namespace odl::ui
