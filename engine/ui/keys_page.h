#pragma once

#include "engine/ui/option.h"
#include "engine/ui/options_screen.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The page of the keys of the Collector's Edition, with the box that asks for a key (1.5C `00435e10`):
// docs/systems/ui/options.md#the-page-of-the-keys.
struct KeysPage {
    static constexpr std::size_t rows_in_a_column = 16;
    static constexpr std::size_t row_count = 2 * rows_in_a_column;
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* fields_file = "savegfx/conf_keybox.bmp";
    static constexpr const char* box_file = "savegfx/keydlg.bmp";
    // The slots of the bitmap fonts of the box. The page has those of `OptionsScreen`.
    static constexpr std::size_t command_font_slot = 11;
    static constexpr std::size_t request_font_slot = 13;
    // The numbers in D6STRING.DAT.
    static constexpr std::array<std::uint32_t, 3> request_strings{4015, 4016, 4017};

    struct State {
        // The left column, and then the right one. Rows after `row_count` do not show.
        std::vector<KeyRow> rows{};
        // The box asks for this key. The caller empties it once it has taken a key or the player has aborted.
        std::optional<KeyField> waiting{};
        // Takes the place of the last line below the buttons unless it is empty. In UTF-8.
        std::string note{};
        // The numbers of the sounds to start now. The caller empties it.
        std::vector<std::int32_t> sounds{};
    };

    // The fields of a row, for both of its keys.
    Texture fields;
    Texture box;
    Font command_font;
    Font request_font;
    // In UTF-8.
    std::array<std::string, 3> request;

    // Does what a click at `x`, `y` asks for, in pixels of a screen of `screen_width` by `screen_height`. What one of
    // the three buttons asks for is up to the caller. Nothing answers while the box is open.
    static std::optional<OptionsScreen::Button> press(State& state, float x, float y, float screen_width,
                                                      float screen_height);
    void add(std::vector<Sprite>& sprites, const State& state, const OptionsScreen& shared, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
