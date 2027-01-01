#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace odl::ui {

// The cast bar of the Steam version, low in the middle of the screen while the player casts (steam `004f8230`).
struct SteamCastBar {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/CastTime_DL2012_GUI_V2.bmp";
    // The number of the atlas font.
    static constexpr std::size_t name_font_number = 18;

    Texture texture;
    Font name_font;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `spell` is the name of the spell in
    // UTF-8, and `done` the part of the cast that is over, 0 to 1.
    void add(std::vector<Sprite>& sprites, std::string_view spell, float done, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
