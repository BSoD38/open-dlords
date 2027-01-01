#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The window of the Steam version with what a dead creature left (steam `004fe4f0`):
// docs/systems/ui/loot-and-spells.md#the-loot-window.
struct SteamLootWindow {
    static constexpr std::size_t rows_on_a_page = 4;
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/LootBag_DL2012_GUI_V03_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 31;
    static constexpr std::size_t name_font_number = 32;
    static constexpr std::size_t value_font_number = 37;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t gold_string = 5120;
    static constexpr std::uint32_t take_all_string = 5266;

    struct Item {
        std::optional<Region> icon;
        // In UTF-8.
        std::string name;
        // Empty for gold.
        std::optional<std::uint32_t> value;
    };
    struct State {
        // Of the creature, in UTF-8.
        std::string name;
        // Of all pages. The row of an item that is taken stays, and is empty.
        std::vector<std::optional<Item>> rows;
        // Below `page_count`.
        std::size_t page = 0;
    };
    struct Spot {
        // `Window` is a place that does nothing.
        enum class Kind : std::uint8_t { Window, Cross, PageBack, PageOn, TakeAll, Item };

        Kind kind;
        // Of an item: an index into `State::rows`.
        std::size_t row = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    // That of `SteamBags`, with the square around what the pointer is over.
    Texture highlight;
    Font title_font;
    // Also for the lit caption.
    Font name_font;
    Font value_font;
    // In UTF-8.
    std::string gold_word;
    std::string take_all_word;

    static std::size_t page_count(std::size_t rows);
    // The place of the icon in row `row` of a page, in pixels of Steam's layout.
    static Rect item_place(std::size_t row);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what the pointer is over, as
    // `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, float screen_width,
             float screen_height) const;
    // What a press at `x`, `y` is on, in pixels of that screen. Nothing beside the window.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
