#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The status bar of the Collector's Edition, at the top left of the screen: the portrait, the name, the hit points,
// the experience and the poison of a member (1.5C `00438ba0`).
struct StatusBar {
    // Each bar is an animation: one of these frames after the other.
    static constexpr std::size_t hit_point_frames = 41;
    static constexpr std::size_t experience_frames = 17;
    // The files of the art, from the folder of the game. The background, the drop of poison and the portraits have
    // the pixels of pure green for what shows nothing, and the frames have none.
    static constexpr const char* background_file = "interface/PCStatusBarV2_02_OFF.bmp";
    static constexpr const char* poison_file = "interface/StatusIcons/PoisonDrop.bmp";
    // The slot of the bitmap font of the name.
    static constexpr std::size_t name_font_slot = 13;
    static std::string hit_point_frame_file(std::size_t frame);
    static std::string experience_frame_file(std::size_t frame);
    static std::string portrait_file(std::size_t body_type);

    struct Member {
        // Each byte is a character code of the game.
        std::string_view name{};
        int hit_points = 0;
        int most_hit_points = 0;
        int experience = 0;
        // The total experience of the level that the member has, and of the next level.
        int experience_of_level = 0;
        int experience_of_next_level = 0;
        bool poisoned = false;
        std::size_t body_type = 0;
    };

    Texture background;
    std::array<Texture, hit_point_frames> hit_points{};
    std::array<Texture, experience_frames> experience{};
    Texture poison;
    Font name_font;
    // By body type.
    std::map<std::size_t, Texture> portraits;

    // Adds its sprites for a screen that is `screen_height` pixels high. `seconds` is the time that the animations
    // run by.
    void add(std::vector<Sprite>& sprites, const Member& member, double seconds, float screen_height) const;
};

} // namespace odl::ui
