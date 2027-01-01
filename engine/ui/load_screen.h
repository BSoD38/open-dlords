#pragma once

#include "engine/ui/save_slots.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The screen of the Collector's Edition that loads a game (1.5C `0052ccc0`, drawn by `0052c420`), with pages of ten
// saved games: docs/systems/ui/menus.md#the-load-screen-here.
struct LoadScreen {
    static constexpr std::size_t button_count = 2;
    static constexpr std::size_t line_count = 3;
    // From the folder of the game. The backdrop is opaque and has the frames of the slots. On the buttons the pixels of
    // pure green show nothing.
    static constexpr const char* backdrop_file = "savegfx/dl_load.bmp";
    static constexpr std::array<const char*, button_count> button_files{"savegfx/sr_load.bmp", "savegfx/sr_quit.bmp"};
    // The slots of the bitmap fonts.
    static constexpr std::size_t title_font_slot = 7;
    static constexpr std::size_t label_font_slot = 6;
    static constexpr std::size_t word_font_slot = 5;
    // The numbers in D6STRING.DAT.
    static constexpr std::array<std::uint32_t, button_count> word_strings{4053, 4054};
    static constexpr std::array<std::uint32_t, line_count> line_strings{4046, 4047, 4048};
    // The sound of every button and slot, by its number in MONSOUND.DAT.
    static constexpr std::int32_t click_sound = 26;

    struct Press {
        enum class On : std::uint8_t { Load, MainMenu, Slot };
        On on = On::Load;
        // Of the slot.
        std::size_t slot = 0;

        bool operator==(const Press&) const = default;
    };

    struct State {
        // Those of the page.
        SaveSlots games{};
        std::size_t page = 0;
        std::size_t page_count = 1;

        // Goes `pages` further, and no further than the first and the last one. Returns whether that is another page.
        bool turn(int pages);
    };

    Texture backdrop;
    // One opaque white texel.
    Texture white;
    std::array<Texture, button_count> buttons;
    Font title_font;
    Font label_font;
    Font word_font;
    Font text_font;
    // In UTF-8.
    std::array<std::string, button_count> words;
    std::array<std::string, line_count> lines;

    // How many pages `games` saved games take. One for none.
    static std::size_t pages_of(std::size_t games);
    // What a press at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`.
    static std::optional<Press> pressed(float x, float y, float screen_width, float screen_height);
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui
