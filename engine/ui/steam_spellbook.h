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

// The spellbook of the Steam version (steam `005008c0`): docs/systems/ui/loot-and-spells.md#the-spellbook.
struct SteamSpellbook {
    // The tabs of the four schools, then these two.
    static constexpr std::size_t school_count = 4;
    static constexpr std::size_t general_tab = 4;
    static constexpr std::size_t reagents_tab = 5;
    static constexpr std::size_t tab_count = 6;
    // A page of a school has two levels, each in a column.
    static constexpr std::size_t page_count = 5;
    static constexpr std::size_t column_count = 2;
    static constexpr std::size_t rows_in_a_column = 5;
    static constexpr std::size_t spell_count = column_count * rows_in_a_column;
    static constexpr std::size_t reagent_count = 29;
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/Spellbook_DL2012_GUI_V04_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t name_font_number = 32;
    static constexpr std::size_t player_level_font_number = 37;
    static constexpr std::size_t title_font_number = 41;
    static constexpr std::size_t level_font_number = 42;
    static constexpr std::size_t spell_font_number = 39;
    static constexpr std::size_t unknown_spell_font_number = 40;
    static constexpr std::size_t count_font_number = 20;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t first_title_string = 7215;
    static constexpr std::uint32_t level_string = 5205;

    struct Spell {
        // Grey for a spell that the player does not know.
        std::optional<Region> icon;
        // In UTF-8.
        std::string name;
        bool is_known = false;
    };
    struct Reagent {
        std::optional<Region> icon;
        int count = 0;
    };
    struct State {
        // The name of the player, and the line under it, in UTF-8.
        std::array<std::string, 2> heading;
        std::size_t tab = 0;
        // Of a school.
        std::size_t page = 0;
        // Column by column, for every tab but that of the reagents.
        std::array<std::optional<Spell>, spell_count> spells;
        // For the tab of the reagents alone.
        std::array<Reagent, reagent_count> reagents;
    };
    struct Spot {
        enum class Kind : std::uint8_t { Cross, PageBack, PageOn, Tab, Spell, Reagent };

        Kind kind;
        // Of the tab, or an index into `State::spells` or `State::reagents`.
        std::size_t number = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    // That of `SteamBags`, with the square around the reagent under the pointer.
    Texture highlight;
    Font name_font;
    Font player_level_font;
    Font title_font;
    Font level_font;
    Font spell_font;
    Font unknown_spell_font;
    Font count_font;
    // By tab, in UTF-8.
    std::array<std::string, tab_count> titles;
    // With a place for the level.
    std::string level_words;

    // The place of the frame of a reagent, in pixels of Steam's layout.
    static Rect reagent_place(std::size_t reagent);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what the pointer is over, as
    // `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, float screen_width,
             float screen_height) const;
    // What a press at `x`, `y` is on, in pixels of that screen. Of the spells only those that the player knows answer.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
