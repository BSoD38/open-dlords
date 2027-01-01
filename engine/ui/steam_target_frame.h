#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace odl::ui {

// The second frame of the Steam version, to the right of that of the player: whom the player has as its target or
// speaks to, with its portrait, its name, its level, its hit points, its mana, and whether it is poisoned or afraid
// (steam `00503a90`). Its art is `PlayerFrame::texture_file`.
struct SteamTargetFrame {
    static constexpr std::size_t name_font_number = 31;
    // The level says by its font how strong the creature is. The first is for an NPC that is not hostile, whatever its
    // level. The others are for a level below, near and above that of the player.
    static constexpr std::array<std::size_t, 4> level_font_numbers{20, 25, 50, 43};
    // For `PlayerFrame::shown_portrait`.
    static constexpr std::uint32_t first_portrait_row = 36;

    struct Creature {
        // In UTF-8.
        std::string_view name{};
        int level = 0;
        int level_of_the_player = 0;
        bool is_npc = false;
        // Of an NPC. Any other creature is.
        bool is_hostile = false;
        int hit_points = 0;
        int max_hit_points = 0;
        int mana = 0;
        int max_mana = 0;
        bool poisoned = false;
        bool afraid = false;
        // Whether `portrait` is of this creature.
        bool has_portrait = false;
    };

    Texture texture;
    // As `PlayerFrame::shown_portrait` gives it.
    Texture portrait;
    Font name_font;
    std::array<Font, level_font_numbers.size()> level_fonts;

    // Adds its sprites for a screen of this size in pixels.
    void add(std::vector<Sprite>& sprites, const Creature& creature, float screen_width, float screen_height) const;
};

// The name that the Steam version writes over the head of whom that frame is of (steam `0056a880`).
struct SteamTargetName {
    static constexpr std::size_t font_number = 41;
    // How far over the top of the head it is, in world units.
    static constexpr float above_the_head = 384.0F;

    struct Place {
        // On the screen, in pixels.
        float x = 0;
        float y = 0;
        // From the camera, in world units.
        float distance = 0;
    };

    Font font;

    // Adds its sprites for a screen of this size in pixels. `name` is in UTF-8.
    void add(std::vector<Sprite>& sprites, std::string_view name, bool is_hostile, const Place& place,
             float screen_width, float screen_height) const;
};

} // namespace odl::ui
