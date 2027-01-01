#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The box of the Collector's Edition with a message and OK (1.5C `0049eed0`), or with a question, YES and NO
// (1.5C `0049f2d0`): docs/systems/ui/message-box.md#the-box-of-the-collectors-edition-here.
struct MessageBox {
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* box_file = "interface/msgreq00.bmp";
    static constexpr const char* yes_file = "interface/msgbuttyes.bmp";
    static constexpr const char* no_file = "interface/msgbuttno.bmp";
    static constexpr const char* ok_file = "interface/msgbuttok.bmp";
    // The slot of the bitmap font.
    static constexpr std::size_t text_font_slot = 13;
    // From the answer until it closes.
    static constexpr float closing_seconds = 0.5F;

    struct Message {
        // In UTF-8. A `~` starts a new line: a question has two at most, any other message three.
        std::string text{};
        // Whether it has YES and NO. Without, it has OK alone, which answers Yes.
        bool asks = false;
    };
    enum class Answer : std::uint8_t { Yes, No };

    Texture box;
    Texture yes;
    Texture no;
    Texture ok;
    Font text_font;

    // What a press at `x`, `y` answers, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Answer> pressed(const Message& message, float x, float y, float screen_width,
                                  float screen_height) const;
    void add(std::vector<Sprite>& sprites, const Message& message, float screen_width, float screen_height) const;
};

} // namespace odl::ui
