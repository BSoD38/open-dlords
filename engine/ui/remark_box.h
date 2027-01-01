#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <string_view>
#include <vector>

// What a character says in passing, in a box at the top middle of the screen:
// docs/systems/ui/conversation.md#the-box-of-a-remark. The texts are in UTF-8, and what does not fit into five lines is
// left out.
namespace odl::ui {

// The box of the Collector's Edition (1.5C `0044cae0`, `004e7000`).
struct RemarkBox {
    // The slot of the bitmap font.
    static constexpr std::size_t text_font_slot = 11;

    Font text_font;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `name` is that of the speaker.
    void add(std::vector<Sprite>& sprites, const ItemFrame& frame, std::string_view name, std::string_view text,
             float screen_width, float screen_height) const;
};

// The box of the Steam version, which does not say who speaks (steam `0045fda0`, `0045fb90`).
struct SteamRemarkBox {
    // The number of the atlas font.
    static constexpr std::size_t text_font_number = 35;

    Font text_font;

    void add(std::vector<Sprite>& sprites, const SteamItemFrame& frame, std::string_view text, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
