#pragma once

#include "engine/ui/conversation.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::ui {

// The window of Steam for a conversation (steam `0044c520`), and its panel with what was said (steam `0045f8d0`):
// docs/systems/ui/conversation.md#the-window-of-steam.
struct SteamConversation {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/TalkLexicon_DL2012_GUI_V02_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 31;
    static constexpr std::size_t text_font_number = 35;

    Texture texture;
    // One opaque white texel, for the black behind what was said.
    Texture white;
    Font title_font;
    Font text_font;

    // Adds the sprites of the window for a screen of `screen_width` by `screen_height` pixels. `lit` is what is under
    // the pointer.
    void add(std::vector<Sprite>& sprites, const Conversation& shown, const std::optional<TalkSpot>& lit,
             float screen_width, float screen_height) const;
    // The panel is lower while the window of the equipment is open.
    void add_said(std::vector<Sprite>& sprites, const Conversation& shown, bool with_the_equipment, float screen_width,
                  float screen_height) const;
    // What is at `x`, `y`, in pixels of that screen. The thumb of the scroll bar is none of it.
    static std::optional<TalkSpot> under(const Conversation& shown, float x, float y, float screen_width,
                                         float screen_height);
};

} // namespace odl::ui
