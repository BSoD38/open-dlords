#pragma once

#include "engine/ui/message_box.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The box of the Collector's Edition where the player types the name of a saved game (1.5C `004db680`):
// docs/systems/ui.md#the-naming-box.
struct NameBox {
    static constexpr const char* box_file = MessageBox::box_file;
    // The slot of the bitmap font.
    static constexpr std::size_t font_slot = 13;
    // The number of the title in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 3009;
    static constexpr std::size_t max_characters = 28;
    // Of the name, in pixels of the layout.
    static constexpr float max_width = 140.0F;
    // How long the cursor shows, and how long it does not.
    static constexpr float cursor_seconds = 0.2F;

    // `Clear` is the key of that name: 5 on the number pad without Num Lock.
    enum class Key : std::uint8_t { Backspace, Clear, Enter, Escape };
    enum class Answer : std::uint8_t { Done, GivenUp };

    struct State {
        // In UTF-8. What the box opens with is the name that the saved game has.
        std::string name{};
        bool shows_cursor = false;
        float seconds_to_turn = cursor_seconds;

        // To be called once a frame, with the seconds since the last call.
        void advance(float seconds);
        // Answers when the key closes the box.
        std::optional<Answer> press(Key key);
    };

    Texture box;
    Font font;
    // In UTF-8.
    std::string title;

    // Adds each character of `text`, in UTF-8, that the font has and that there is room for.
    void type(State& state, std::string_view text) const;
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui
