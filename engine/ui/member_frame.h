#pragma once

#include "engine/ui/sprite.h"

#include <vector>

namespace odl::ui {

// The frame of the member that the player controls in the Steam version, at the top left of the screen: its hit
// points and its mana (steam `00503a90`).
struct MemberFrame {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp";

    struct Member {
        int hit_points = 0;
        int most_hit_points = 0;
        int mana = 0;
        int most_mana = 0;
    };

    Texture texture;

    // Adds its sprites for a screen of this size in pixels.
    void add(std::vector<Sprite>& sprites, const Member& member, float screen_width, float screen_height) const;
};

} // namespace odl::ui
