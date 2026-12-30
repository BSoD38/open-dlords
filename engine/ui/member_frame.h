#pragma once

#include "engine/ui/sprite.h"

#include <vector>

namespace odl::ui {

// The frame of the member that the player controls in the Steam version, at the top left of the screen: its hit
// points, its mana, its experience, and whether it is poisoned or afraid (steam `00503a90`).
struct MemberFrame {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp";

    struct Member {
        int hit_points = 0;
        int most_hit_points = 0;
        int mana = 0;
        int most_mana = 0;
        int experience = 0;
        // The total experience of the level that the member has, and of the next level.
        int experience_of_level = 0;
        int experience_of_next_level = 0;
        bool poisoned = false;
        bool afraid = false;
    };

    Texture texture;

    // Adds its sprites for a screen of this size in pixels.
    void add(std::vector<Sprite>& sprites, const Member& member, float screen_width, float screen_height) const;
};

} // namespace odl::ui
