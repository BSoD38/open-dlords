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

// The page of a Moon Bridge of the Collector's Edition, in the middle of the screen (1.5C `004ea740`, drawn by
// `004ea3a0`): docs/systems/ui/moon-bridge.md.
struct MoonBridgePage {
    static constexpr std::size_t rune_count = 9;
    static constexpr std::size_t bridge_runes = 3;
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* frame_file = "interface/MoonRunes/moongate00.bmp";
    static constexpr const char* lit_cross_file = "interface/RedXGlow.bmp";
    static std::string dark_rune_file(std::size_t rune);
    static std::string lit_rune_file(std::size_t rune);
    // The slot of the bitmap font.
    static constexpr std::size_t text_font_slot = 13;
    // The numbers of the texts in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 5066;
    static constexpr std::uint32_t dial_string = 5067;

    struct Bridge {
        // In UTF-8.
        std::string name;
        // In the order of the bridge. A rune from `rune_count` on is left out.
        std::array<std::uint8_t, bridge_runes> runes{};
    };
    struct State {
        // The bridge that the player has used, and the learned bridge that the arrows have turned to.
        Bridge here;
        Bridge listed;
        // By rune: whether the dial shows the rune, and whether the player has chosen it.
        std::array<bool, rune_count> known{};
        std::array<bool, rune_count> picked{};
        // The wait before the travel: nothing answers, and the cross is not lit.
        bool is_departing = false;
    };

    Texture frame;
    Texture lit_cross;
    std::array<Texture, rune_count> dark_runes{};
    std::array<Texture, rune_count> lit_runes{};
    Font text_font;
    // In UTF-8.
    std::string title;
    std::string dial_caption;

    // `Previous` and `Next` are the arrows of the list, `Close` is the cross.
    enum class Action : std::uint8_t { Previous, Next, Pick, Close };
    struct Press {
        Action action;
        // Of `Pick`.
        std::uint8_t rune = 0;

        bool operator==(const Press&) const = default;
    };
    // What a press at `x`, `y` asks for, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Press> pressed(const State& state, float x, float y, float screen_width,
                                 float screen_height) const;
    // Adds its sprites. The pointer is at `x`, `y`.
    void add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
