#pragma once

#include "engine/ui/option.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_message_box.h"
#include "engine/ui/steam_options_frame.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The page with the keys of the Steam version (steam `004424f0`, `004427a0`):
// docs/systems/ui/options.md#the-keys-of-steam-as-drawn. The game draws its scroll bar and never uses it.
struct SteamKeysPage {
    using Button = SteamOptionsFrame::Button;

    static constexpr std::size_t rows_shown = 23;
    // From the folder of the game. Both have an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/DL2012_Keyboard_1280x1024_RM_V02.bmp";
    static constexpr const char* box_file = SteamMessageBox::texture_file;
    // The numbers in D6STRING.DAT: Action and Key, and the lines of the box below the command.
    static constexpr std::array<std::uint32_t, 2> heading_strings{4066, 4067};
    static constexpr std::array<std::uint32_t, 3> box_strings{4015, 4016, 4017};

    struct Spot {
        // `Bar` is the way of the thumb, between `Up` and `Down`.
        enum class Kind : std::uint8_t { Field, Up, Down, Bar, Button };

        Kind kind;
        // Of `Field`. Its row is of all rows.
        KeyField field{};
        // Of `Button`.
        Button button{};

        bool operator==(const Spot&) const = default;
    };

    struct State {
        std::vector<KeyRow> rows{};
        // The uppermost row that shows.
        std::size_t first = 0;
        // The box asks for this key, and nothing else answers. Taking the key and closing the box are up to the caller.
        std::optional<KeyField> waiting{};
        // A line under the title, in UTF-8.
        std::string note{};
        // How far down its way the thumb is while the player holds it, in pixels of the layout.
        std::optional<float> held_thumb{};
        // The numbers of the sounds to start now. The caller empties it.
        std::vector<std::int32_t> sounds{};

        // Moves the list by `count` rows, up for a negative number, and no further than its ends. Call it with 0 after
        // the list has become shorter.
        void scroll(int count);
        // Does what a press on `spot` with the pointer at `y` asks for. The buttons are up to the caller.
        void press(const Spot& spot, float y, float screen_height);
        // To be called while the button of the mouse is held, and once it is not.
        void drag(float y, float screen_height);
        void release();
    };

    Texture texture;
    Texture box;
    // In UTF-8.
    std::array<std::string, 2> headings;
    std::array<std::string, 3> box_lines;

    // What the pointer at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`. Nothing while the
    // box is open or the player holds the thumb.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
    // `lit` is what the pointer is on, as `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
             const SteamOptionsFrame& frame, float screen_width, float screen_height) const;
};

} // namespace odl::ui
