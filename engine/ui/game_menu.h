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

// The menu that the Collector's Edition lays over the game, with ten slots for saved games (1.5C `004e9390`):
// docs/systems/ui/menus.md#the-menu-of-the-collectors-edition.
struct GameMenu {
    static constexpr std::size_t slot_count = 10;
    static constexpr std::size_t button_count = 3;
    // The slots of the bitmap fonts.
    static constexpr std::size_t word_font_slot = 5;
    static constexpr std::size_t text_font_slot = 1;

    struct Press {
        enum class On : std::uint8_t { Save, Resume, Quit, Slot };
        On on = On::Save;
        // Of the slot.
        std::size_t slot = 0;

        bool operator==(const Press&) const = default;
    };

    // By `Press::On`. From the folder of the game. The pixels of pure green show nothing.
    static constexpr std::array<const char*, button_count> button_files{"savegfx/sr_save.bmp", "savegfx/sr_resume.bmp",
                                                                        "savegfx/sr_quit.bmp"};
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::array<std::uint32_t, button_count> word_strings{4057, 4056, 4055};

    struct SavedGame {
        // In UTF-8.
        std::string name{};
        std::string date{};
        // Of any size. Black without one.
        Texture picture{};
    };
    struct State {
        // The first five are at the left. Empty for a slot without a saved game.
        std::array<std::optional<SavedGame>, slot_count> slots{};
        std::size_t chosen = 0;
    };

    std::array<Texture, button_count> buttons;
    // One opaque white texel.
    Texture white;
    Font word_font;
    Font text_font;
    // In UTF-8.
    std::array<std::string, button_count> words;

    // What a press at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Press> pressed(float x, float y, float screen_width, float screen_height) const;
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui
