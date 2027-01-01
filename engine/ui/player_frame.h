#pragma once

#include "engine/formats/image.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The frame of the player character in the Steam version, at the top left of the screen: its name, its portrait, its
// level, its class, its hit points, its mana, its experience, whether it is poisoned or afraid (steam `00503a90`), and
// how much of its breath it has spent (steam `00503890`).
struct PlayerFrame {
    // From the folder of the game. Both have an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp";
    static constexpr const char* class_icons_file = "interface_DL2012/ClassSkill_DL2012_GUI_V08_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t name_font_number = 31;
    static constexpr std::size_t level_font_number = 20;
    // `name` as the frame has it: every word with a capital for its first letter and small letters after it
    // (steam `004a2210`), both in UTF-8. The letters are those of the character codes of the game.
    static std::string shown_name(std::string_view name);
    // The class whose icon the frame has, of the classes of a player in the order taken: a class number from 1, or 0 or
    // less for none.
    static int shown_class(std::span<const std::int8_t> classes);
    // The icon of class `number`, from 1, in the texture of `class_icons_file`.
    static Rect class_icon(std::size_t number);
    // What the frame shows of `portrait_image`, the square image of 128 pixels that the game takes of a player: the
    // part behind its ring, from `first_row` down, through the round mask that is in `frame_art`, the image of
    // `texture_file`. Its colours are multiplied by its alpha. Throws std::invalid_argument for an image that is too
    // small.
    static constexpr std::uint32_t first_portrait_row = 46;
    static formats::Image shown_portrait(const formats::Image& portrait_image, const formats::Image& frame_art,
                                         std::uint32_t first_row = first_portrait_row);

    struct Player {
        // Each byte is a character code of the game.
        std::string_view name{};
        int level = 0;
        // In the order taken, 0 for none.
        std::span<const std::int8_t> classes{};
        int hit_points = 0;
        int max_hit_points = 0;
        int mana = 0;
        int max_mana = 0;
        int experience = 0;
        // The total experience of the level that the player has, and of the next level.
        int experience_of_level = 0;
        int experience_of_next_level = 0;
        bool poisoned = false;
        bool afraid = false;
        // What it has left of its breath. The frame shows nothing of a full breath, or of one whose most is 0.
        int breath = 0;
        int max_breath = 0;
    };

    Texture texture;
    // As `shown_portrait` gives it. Nothing is drawn of one that has no size.
    Texture portrait;
    Texture class_icons;
    // One opaque white texel, for the rectangles of one colour.
    Texture white;
    Font name_font;
    Font level_font;

    // Adds its sprites for a screen of this size in pixels.
    void add(std::vector<Sprite>& sprites, const Player& player, float screen_width, float screen_height) const;
};

} // namespace odl::ui
