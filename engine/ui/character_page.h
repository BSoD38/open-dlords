#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace odl::ui {

// The page of the character of the Collector's Edition: the attributes and the numbers at the left of the screen, the
// classes and the skills at the right (1.5C `004eb9f0`): docs/systems/ui/pages-collectors.md.
struct CharacterPage {
    static constexpr std::size_t attribute_count = 6;
    static constexpr std::size_t class_places = 5;
    static constexpr std::size_t group_count = 6;
    static constexpr std::size_t race_count = 8;
    static constexpr std::size_t attribute_glow_frames = 8;
    static constexpr std::size_t skill_glow_frames = 11;
    // The files of the art, from the folder of the game. The plus sign has every pixel, the sparks an alpha channel,
    // and the others have the pixels of pure green for what shows nothing.
    static constexpr const char* left_file = "interface/statpage_05.bmp";
    static constexpr const char* right_file = "interface/class_skillspage_05.bmp";
    static constexpr const char* plus_file = "interface/STAT_ADD.bmp";
    static constexpr const char* lit_cross_file = "interface/REDXCLASS.BMP";
    static constexpr const char* sparks_file = "efxgfx/twinkle.al8";
    static std::string attribute_glow_file(std::size_t frame);
    static std::string skill_glow_file(std::size_t frame);
    // The slots of the bitmap fonts.
    static constexpr std::size_t label_font_slot = 5;
    static constexpr std::size_t value_font_slot = 13;

    enum Word : std::size_t {
        Heraldry,
        Specializations,
        Level,
        Experience,
        Points,
        NextLevel,
        PersonalStats,
    };
    static constexpr std::size_t word_count = 7;
    // The numbers of the words in D6STRING.DAT, and that of the first of each list of names.
    static constexpr std::array<std::uint32_t, word_count> word_strings{5011, 5012, 5106, 5107, 5108, 5109, 5154};
    static constexpr std::uint32_t first_attribute_string = 1100;
    static constexpr std::uint32_t first_race_string = 1300;
    static constexpr std::uint32_t first_sex_string = 1500;
    static constexpr std::uint32_t first_heraldry_string = 2400;
    // Three strings each, of which some are empty.
    static constexpr std::uint32_t first_heraldry_description = 7800;
    static constexpr std::uint32_t first_number_string = 8100;
    static constexpr std::uint32_t first_group_string = 8150;
    // Four strings each.
    static constexpr std::uint32_t first_attribute_description = 8200;
    static constexpr std::uint32_t first_resistance_string = 9900;

    // The numbers under the heraldries, from the top.
    enum Number : std::size_t { Life, Strike, Damage, Speed, Parry, Influence };
    static constexpr std::size_t number_count = 6;
    static constexpr std::size_t resistance_count = 6;

    struct Pair {
        int first = 0;
        int second = 0;
    };
    // An icon in colour and in grey.
    struct Icon {
        Region coloured;
        Region grey;
    };
    // What the page shows of the player.
    struct State {
        struct Attribute {
            int in_use = 0;
            // Without what the gear adds.
            int own = 0;
            int price = 0;
            bool can_raise = false;
        };
        // One that the page shows. `group` counts from the top.
        struct Skill {
            std::size_t number = 0;
            // In `data::CharacterRules::skill_order`.
            std::size_t place = 0;
            std::size_t group = 0;
            int level = 0;
            // What the next level costs, 0 when the page does not say.
            int price = 0;
            bool can_raise = false;
            // A class of the player learns it for less.
            bool favoured = false;
        };

        std::size_t race = 0;
        bool is_female = false;
        std::array<Attribute, attribute_count> attributes{};
        // By `Number`: the hit points and the most, and of the others the number without the gear and with it.
        std::array<Pair, number_count> numbers{};
        // In percent, without the gear and with it.
        std::array<Pair, resistance_count> resistances{};
        // One bit for each.
        std::uint64_t heraldries = 0;
        int level = 0;
        int experience = 0;
        int points = 0;
        int experience_to_next_level = 0;
        // 0 for none, below 0 while the quest for one is open.
        std::array<std::int8_t, class_places> classes{};
        // In the order in which the game lists them.
        std::vector<Skill> skills;
    };

    Texture left;
    Texture right;
    Texture plus;
    Texture lit_cross;
    std::array<Texture, attribute_glow_frames> attribute_glow{};
    std::array<Texture, skill_glow_frames> skill_glow{};
    // Made by `premultiply_to_add`.
    std::array<Texture, 2> sparks{};
    // That of class 1 is the first, that of skill 0, and that of heraldry 0.
    std::vector<Icon> class_icons;
    std::vector<Icon> skill_icons;
    std::vector<Region> heraldry_icons;
    // Around a skill that is favoured and cannot be raised now.
    Region gold_frame;
    Font label_font;
    Font value_font;
    // In UTF-8.
    std::array<std::string, word_count> words;
    std::array<std::string, race_count> races;
    std::array<std::string, 2> sexes;
    std::array<std::string, attribute_count> attributes;
    std::array<std::string, number_count> numbers;
    std::array<std::string, group_count> groups;
    std::array<std::string, resistance_count> resistances;
    // The lines about what is under the pointer, the first of them its title: by attribute, by class number, by skill
    // and by heraldry.
    std::vector<std::vector<std::string>> about_attributes;
    std::vector<std::vector<std::string>> about_classes;
    std::vector<std::vector<std::string>> about_skills;
    std::vector<std::vector<std::string>> about_heraldries;

    // Something on the page that the pointer can be on. `Corner` is the upper left corner of the screen, which tells of
    // the resistances.
    struct Spot {
        enum class Kind : std::uint8_t { Attribute, Heraldry, Class, Skill, Cross, Corner };
        Kind kind;
        // The number of the attribute, the heraldry, the class or the skill.
        std::size_t number = 0;

        bool operator==(const Spot&) const = default;
    };
    // What is at `x`, `y`, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Spot> under(const State& state, float x, float y, float screen_width, float screen_height) const;
    // What a press of the left mouse button there asks for: an attribute or a skill to raise, or the cross.
    std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height) const;

    // Adds its sprites, and in `description` what it says of what is under the pointer at `x`, `y`.
    void add(std::vector<Sprite>& sprites, const State& state, const ItemFrame& description, float x, float y,
             float screen_width, float screen_height) const;
    // The three parts of `add`: the two halves, what the page says of `spot` in `description`, and the sparks.
    void add_halves(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
    void describe(std::vector<Sprite>& sprites, const Spot& spot, const State& state, const ItemFrame& description,
                  float screen_width, float screen_height) const;
    void add_sparks(std::vector<Sprite>& sprites, float screen_height) const;

    // Throws sparks from an attribute or a skill that was raised, in place of those that fly (1.5C `0052a570`).
    void throw_sparks(const Spot& raised, const State& state, float screen_width, float screen_height);
    // The same from all along a row, whose middle is at `x`, `y` in pixels of the layout.
    void throw_sparks_from_a_row(float x, float y);
    // Moves the glow and the sparks on by `seconds`.
    void advance(float seconds);
    // Counts the bitmaps of the glow that have been shown.
    std::size_t glow_frame() const;

private:
    // In pixels of the layout and in seconds.
    struct Spark {
        float x = 0;
        float y = 0;
        float across = 0;
        float down = 0;
        float fall = 0;
        float gravity = 0;
        float alpha = 1;
        // How long each texture of `sparks` still shows, one after the other.
        std::array<float, 2> left{};
    };
    void start_the_burst();
    void throw_one_spark();

    float glow_clock_ = 0;
    std::vector<Spark> flying_;
    bool from_a_row_ = false;
    float source_x_ = 0;
    float source_y_ = 0;
    // How long more sparks still come, and how long ago the last one came.
    float throws_for_ = 0;
    float since_the_last_ = 0;
    std::minstd_rand random_;
};

} // namespace odl::ui
