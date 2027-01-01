#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_bag.h"
#include "engine/ui/steam_classes.h"
#include "engine/ui/steam_game_menu.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The screen of the Steam version where the player makes a new character (steam `004f6620`, drawn by `004f52c0`):
// docs/systems/ui/new-character.md#the-screen-of-steam.
struct SteamNewCharacter {
    static constexpr std::size_t class_count = 4;
    static constexpr std::size_t attribute_count = 6;
    // From the folder of the game. All but the backdrops have an alpha channel. The second backdrop is for a screen
    // that is wider than the layout.
    static constexpr const char* texture_file = "interface_DL2012/CreatePage_DL2012_GUI_V05_RM.bmp";
    static constexpr const char* class_icons_file = PlayerFrame::class_icons_file;
    static constexpr const char* highlight_file = SteamBags::highlight_file;
    static constexpr const char* heraldry_file = SteamClasses::heraldry_file;
    static constexpr const char* button_file = SteamGameMenu::button_file;
    static constexpr std::array<const char*, 2> backdrop_files{"interface_DL2012/DL2012_CREATE_BACKDROP_V0.bmp",
                                                               "interface_DL2012/DL2012_CREATE_BACKDROP_V0_W.bmp"};

    enum TextStyle : std::size_t { Title, Name, Label, Value, RaisedValue, SmallTitle, Word, LitWord };
    static constexpr std::size_t style_count = 8;
    // The numbers of the atlas fonts, by `TextStyle`.
    static constexpr std::array<std::size_t, style_count> font_numbers{31, 32, 33, 34, 36, 37, 47, 38};

    enum Text : std::size_t {
        NewHeroTitle,
        NewHeroHint,
        ClassWord,
        BonusPoints,
        Heraldry,
        NewHero,
        Done,
        Exit,
        Play,
        LeftHanded,
        RightHanded,
    };
    static constexpr std::size_t text_count = 11;
    // The numbers in D6STRING.DAT, by `Text`, and those of the first of each list.
    static constexpr std::array<std::uint32_t, text_count> text_strings{5213, 5214, 5212, 5211, 5011, 5269,
                                                                        5270, 5271, 5272, 5171, 5172};
    static constexpr std::uint32_t name_title_string = 5215;
    static constexpr std::uint32_t first_attribute_string = 1100;
    static constexpr std::uint32_t first_race_string = 1300;
    static constexpr std::uint32_t first_class_string = 1400;
    static constexpr std::uint32_t first_sex_string = 1500;
    // The number of the first string about each. An empty string ends it.
    static constexpr std::uint32_t first_attribute_description = 8200;
    static constexpr std::uint32_t first_race_description = 7500;
    static constexpr std::array<std::uint32_t, class_count> class_descriptions{8300, 8307, 8314, 8322};

    // The rows at the foot of the panel.
    enum Look : std::size_t { Hand, Skin, HairStyle, HairColour };
    static constexpr std::size_t look_count = 4;
    static constexpr std::uint32_t first_look_string = 5123;
    // Before the letter of the choice, from the skin on.
    static constexpr std::uint32_t first_look_value_string = 5208;

    struct Figure {
        std::uint8_t race = 0;
        bool is_female = false;
    };
    // In the order of their heads.
    static constexpr std::size_t figure_count = 9;
    static constexpr std::array<Figure, figure_count> figures{
        {{0, false}, {0, true}, {1, false}, {1, true}, {2, false}, {4, false}, {3, false}, {6, false}, {5, false}}};

    struct State {
        enum class Step : std::uint8_t { Hero, Making, Naming };

        Step step = Step::Making;
        // The lines at the head of a finished hero.
        std::array<std::string, 2> heading{};
        // From 1.
        std::size_t first_class = 1;
        std::size_t figure = 0;
        // With the points that are put in.
        std::array<int, attribute_count> attributes{};
        std::array<int, attribute_count> put_in{};
        int points = 0;
        // Of a finished hero those that it has.
        std::vector<std::uint8_t> heraldries{};
        std::uint8_t heraldry = 0;
        // By `Look`, from 0. The hand is 1 for the right one.
        std::array<std::size_t, look_count> looks{};
        bool has_hair = true;
    };

    // Something that answers a press, or has a text about it.
    struct Spot {
        enum class Kind : std::uint8_t {
            NewHero,
            Done,
            Exit,
            Play,
            Class,
            ArrowDown,
            ArrowUp,
            Heraldry,
            Head,
            Previous,
            Next,
        };
        Kind kind = Kind::NewHero;
        // Of the class from 1, of the attribute, of the heraldry, of the figure, or of the `Look`.
        std::size_t number = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    Texture class_icons;
    Texture highlight;
    Texture heraldry_icons;
    Texture button;
    // Of a renderer that draws before the hero.
    std::array<Texture, 2> backdrops;
    std::array<Font, style_count> fonts;
    // All texts are in UTF-8.
    std::array<std::string, text_count> texts;
    std::array<std::string, attribute_count> attributes;
    // By race number.
    std::array<std::string, 7> races;
    std::array<std::string, 2> sexes;
    std::array<std::string, class_count> classes;
    std::array<std::string, look_count> looks;
    std::array<std::string, look_count - 1> look_values;
    // The lines about each, of which the first is its name.
    std::array<std::vector<std::string>, attribute_count> about_attributes;
    std::array<std::vector<std::string>, 7> about_races;
    std::array<std::vector<std::string>, class_count> about_classes;
    std::vector<std::vector<std::string>> about_heraldries;

    // What lies under the hero, all over a screen of `screen_width` by `screen_height` pixels.
    Sprite backdrop(float screen_width, float screen_height) const;
    // Adds the sprites that lie over the hero. What answers a press is lit when `lit` names it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, float screen_width,
             float screen_height) const;
    // Adds the text about `spot` in `frame`, if there is one.
    void describe(std::vector<Sprite>& sprites, const Spot& spot, const SteamItemFrame& frame, float screen_width,
                  float screen_height) const;
    // What is at `x`, `y`, in pixels of that screen.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
