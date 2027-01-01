#pragma once

#include "engine/ui/conversation.h"
#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The window of the Collector's Edition for a conversation (1.5C `0043e300`, `0043de70`), and its panel with what was
// said (1.5C `0044c940`): docs/systems/ui/conversation.md#the-window-of-the-collectors-edition.
struct ConversationPage {
    // From the folder of the game. The pixels of pure green show nothing, but for those of the bar.
    static constexpr const char* page_file = "interface/TalkPage_v3.bmp";
    static constexpr const char* bar_file = "interface/scrollBar_V3.bmp";
    static constexpr const char* up_file = "interface/talkUP.bmp";
    static constexpr const char* skull_file = "interface/talkSKULL.bmp";
    static constexpr const char* down_file = "interface/talkDOWN.bmp";
    static constexpr const char* lit_cross_file = "interface/RedXGlow.bmp";
    // The slots of the bitmap fonts.
    static constexpr std::size_t plain_font_slot = ItemFrame::text_font_slot;
    static constexpr std::size_t lit_font_slot = 11;
    static constexpr std::size_t offered_font_slot = 10;
    static constexpr std::size_t asked_font_slot = 8;
    // The numbers of the words in D6STRING.DAT. The first has places for its marks.
    static constexpr std::uint32_t more_above_string = 5071;
    static constexpr std::uint32_t new_below_string = 5072;
    static constexpr std::uint32_t more_below_string = 5073;

    Texture page;
    Texture bar;
    Texture up;
    Texture skull;
    Texture down;
    Texture lit_cross;
    Font plain_font;
    Font lit_font;
    Font offered_font;
    Font asked_font;
    // In UTF-8, with a mark on each side.
    std::string more_above;
    std::string new_below;
    std::string more_below;

    // Adds the sprites of the window for a screen of `screen_width` by `screen_height` pixels. `lit` is what is under
    // the pointer.
    void add(std::vector<Sprite>& sprites, const Conversation& shown, const ItemFrame& frame,
             const std::optional<TalkSpot>& lit, float screen_width, float screen_height) const;
    void add_said(std::vector<Sprite>& sprites, const Conversation& shown, const ItemFrame& frame, float screen_width,
                  float screen_height) const;
    // What is at `x`, `y`, in pixels of that screen.
    std::optional<TalkSpot> under(const Conversation& shown, float x, float y, float screen_width,
                                  float screen_height) const;
    // How far below the upper end of the track of the thumb `y` is, in pixels of the layout.
    static float along_the_track(float y, float screen_height);
};

} // namespace odl::ui
