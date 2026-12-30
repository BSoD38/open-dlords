#pragma once

#include "engine/ui/sprite.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace odl::ui {

// The status bar of the Collector's Edition, at the top left of the screen: the hit points of a member (1.5C
// `00438ba0`). docs/systems/ui.md says what the game draws on it that is not here yet.
struct StatusBar {
    // The bar of the hit points is an animation: one of these frames after the other.
    static constexpr std::size_t hit_point_frames = 41;
    // The files of the art, from the folder of the game. The background has the pixels of pure green for what
    // shows nothing, and the frames have none.
    static constexpr const char* background_file = "interface/PCStatusBarV2_02_OFF.bmp";
    static std::string hit_point_frame_file(std::size_t frame);

    Texture background;
    std::array<Texture, hit_point_frames> hit_points{};

    // Adds its sprites for a screen that is `screen_height` pixels high. `seconds` is the time that the animation
    // runs by.
    void add(std::vector<Sprite>& sprites, int points, int most_points, double seconds, float screen_height) const;
};

} // namespace odl::ui
