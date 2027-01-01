#pragma once

#include "engine/ui/message_box.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The box of the Steam version with a question, YES and NO, or with a message and OK (steam `00507c70`):
// docs/systems/ui/message-box.md#the-box-of-steam-here.
struct SteamMessageBox {
    // Its text has one line here.
    using Message = MessageBox::Message;
    using Answer = MessageBox::Answer;

    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/PopUp_DL2012_GUI_V01_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t text_font_number = 33;
    static constexpr std::size_t word_font_number = 31;
    static constexpr std::size_t lit_word_font_number = 32;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t yes_string = 5144;
    static constexpr std::uint32_t no_string = 5142;
    static constexpr std::uint32_t ok_string = 5143;

    Texture texture;
    Font text_font;
    Font word_font;
    Font lit_word_font;
    // In UTF-8.
    std::string yes_word;
    std::string no_word;
    std::string ok_word;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what a press at the place of
    // the pointer would answer.
    void add(std::vector<Sprite>& sprites, const Message& message, std::optional<Answer> lit, float screen_width,
             float screen_height) const;

    // What a press at `x`, `y` answers, in pixels of that screen.
    static std::optional<Answer> pressed(const Message& message, float x, float y, float screen_width,
                                         float screen_height);
};

} // namespace odl::ui
