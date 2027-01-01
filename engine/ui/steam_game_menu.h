#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The menu of the Steam version with the list of saved games, and the screen that loads one (steam `00505f30`,
// `0050b8a0`): docs/systems/ui/menus.md#the-menu-of-steam.
struct SteamGameMenu {
    static constexpr std::size_t rows_shown = 5;
    // From the folder of the game. The first two have an alpha channel. The third is behind the screen that loads.
    static constexpr const char* texture_file = "interface_DL2012/DL2012_LoadSave_1280x1024_RM_V02.bmp";
    static constexpr const char* button_file = "interface_DL2012/DL2012_MainMenu_Button_RM_V06.bmp";
    static constexpr const char* backdrop_file = "interface_DL2012/DL2015_MainMenu_1280x1024_05.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 41;
    static constexpr std::size_t name_font_number = 33;
    static constexpr std::size_t text_font_number = 34;
    static constexpr std::size_t party_font_number = 36;
    static constexpr std::size_t word_font_number = 31;
    static constexpr std::size_t lit_word_font_number = 32;

    enum Word : std::size_t { SaveGame, LoadGame, Resume, QuitGame, MainMenu };
    static constexpr std::size_t word_count = 5;
    // The numbers in D6STRING.DAT, by `Word`.
    static constexpr std::array<std::uint32_t, word_count> word_strings{3030, 3031, 3032, 3034, 3037};
    // In play, and on the screen that loads.
    static constexpr std::array<std::uint32_t, 2> title_strings{3028, 3029};
    static constexpr std::array<std::uint32_t, 2> hint_strings{5267, 5268};

    struct Press {
        // `Close` is RESUME or MAIN MENU. `Up` and `Down` are the arrows and the way of the thumb beside them.
        enum class On : std::uint8_t { Save, Load, Close, Quit, Tag, Up, Down, Thumb, Row };
        On on = On::Save;
        // Of all rows, from 0.
        std::size_t row = 0;

        bool operator==(const Press&) const = default;
    };

    // All texts are in UTF-8.
    struct Row {
        std::string name{};
        // The day and the hour.
        std::string time{};
        // The hero and the level.
        std::string hero{};
    };
    struct Preview {
        std::string name{};
        std::string time{};
        std::string place{};
        std::vector<std::string> party{};
        // Of any size.
        std::optional<Texture> picture{};
    };
    struct State {
        // False for the screen that loads a saved game.
        bool in_play = true;
        std::vector<Row> rows{};
        // The uppermost row that shows.
        std::size_t first = 0;
        std::optional<std::size_t> chosen{};
        // Of the row that `previewed` gives, or without one of the game that would be saved.
        std::optional<Preview> preview{};
        // How far down its way the thumb is while the player holds it, in pixels of the layout.
        std::optional<float> held_thumb{};

        // Moves the list by `count` rows, up for a negative number, and no further than its ends. Call it with 0 after
        // the list has become shorter.
        void scroll(int count);
        // To be called once a frame while the player holds the thumb, with the place of the pointer on the screen.
        void hold_thumb(float y, float screen_height);
    };

    Texture texture;
    Texture button_texture;
    Texture backdrop;
    Font title_font;
    Font name_font;
    Font text_font;
    Font party_font;
    Font word_font;
    Font lit_word_font;
    std::array<std::string, 2> titles;
    std::array<std::string, 2> hints;
    std::array<std::string, word_count> words;

    // The row whose preview shows: that under the pointer, or else the chosen one. `lit` is as for `add`.
    static std::optional<std::size_t> previewed(const State& state, const std::optional<Press>& lit);
    // What a press at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`. Nothing while the
    // player holds the thumb.
    static std::optional<Press> pressed(const State& state, float x, float y, float screen_width, float screen_height);
    // `lit` is what the pointer is over, as `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Press>& lit, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
