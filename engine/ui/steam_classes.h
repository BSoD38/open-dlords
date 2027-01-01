#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The window of the classes and the skills of the Steam version, at the left of the screen (steam `00501a00`):
// docs/systems/ui/pages-steam.md.
struct SteamClasses {
    static constexpr std::size_t class_places = 5;
    static constexpr std::size_t group_count = 5;
    // From the folder of the game. Both have an alpha channel. The first has the icons of the classes and of the skills
    // beside the window.
    static constexpr const char* texture_file = PlayerFrame::class_icons_file;
    static constexpr const char* heraldry_file = "interface_DL2012/HERALDRY_DL2012_GUI_V01.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t name_font_number = 32;
    static constexpr std::size_t label_font_number = 37;
    static constexpr std::size_t title_font_number = 31;
    static constexpr std::size_t points_font_number = 34;
    static constexpr std::size_t level_font_number = 20;

    // The last seven have places for their values.
    enum Word : std::size_t {
        Heraldry,
        SkillPoints,
        Level,
        Progress,
        SkillTitle,
        ImprovesTo,
        IncreasesTo,
        QuestTitle,
        ClassTitle,
    };
    static constexpr std::size_t word_count = 9;
    // The numbers of the words in D6STRING.DAT, and that of the first of each list.
    static constexpr std::array<std::uint32_t, word_count> word_strings{5011, 5206, 5036, 5261, 5262,
                                                                        5276, 5277, 5283, 5286};
    static constexpr std::uint32_t first_class_string = 1400;
    static constexpr std::uint32_t first_skill_string = 1800;
    static constexpr std::uint32_t first_heraldry_string = 2400;
    // Three strings each, of which the last two can be empty.
    static constexpr std::uint32_t first_heraldry_description = 7800;
    static constexpr std::uint32_t first_group_string = 8150;
    // Four strings each and one that is not used, of which some are empty.
    static constexpr std::uint32_t first_skill_description = 8501;

    // What the window shows of the player.
    struct State {
        struct Skill {
            std::size_t number = 0;
            // From the top, or `group_count` for a skill that stands under a class.
            std::size_t group = 0;
            // The place of that class.
            std::size_t class_place = 0;
            int level = 0;
            // The skill experience since that level, and what the next level takes.
            int experience = 0;
            int experience_for_next_level = 0;
        };

        // The lines at the head.
        std::array<std::string, 2> heading;
        // 0 for none, below 0 while the quest for one is open.
        std::array<std::int8_t, class_places> classes{};
        int points = 0;
        // In the order in which the game lists them.
        std::vector<Skill> skills;
        // One bit for each.
        std::uint64_t heraldries = 0;
    };

    // Something in the window that the pointer can be on.
    struct Spot {
        enum class Kind : std::uint8_t { Cross, Class, Skill, Heraldry };
        Kind kind;
        // The number of the class, the skill or the heraldry.
        std::size_t number = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    // The same, with the icon of each class made grey.
    Texture grey;
    Texture heraldry_icons;
    Font name_font;
    Font label_font;
    Font title_font;
    Font points_font;
    Font level_font;
    // In UTF-8. The names are by class, by skill and by heraldry number.
    std::array<std::string, word_count> words;
    std::array<std::string, group_count> groups;
    std::vector<std::string> classes;
    std::vector<std::string> skills;
    std::vector<std::string> heraldries;
    // The lines about each skill and each heraldry, without its name.
    std::vector<std::vector<std::string>> about_skills;
    std::vector<std::vector<std::string>> about_heraldries;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. The cross is lit when `lit` names it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, float screen_width,
             float screen_height) const;

    // Adds what the window says of the class, the skill or the heraldry `spot`, in `frame`.
    void describe(std::vector<Sprite>& sprites, const State& state, const Spot& spot, const SteamItemFrame& frame,
                  float screen_width, float screen_height) const;

    // The icon of a heraldry, in texels of `heraldry_file`.
    static Rect heraldry_icon(std::size_t number);

    // What is at `x`, `y`, in pixels of that screen.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
