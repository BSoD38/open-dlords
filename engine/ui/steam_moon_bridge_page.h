#pragma once

#include "engine/ui/moon_bridge_page.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The page of a Moon Bridge of the Steam version, a panel in the middle of the screen (steam `0050c740`, drawn by
// `00506c90`): docs/systems/ui/moon-bridge-steam.md.
struct SteamMoonBridgePage {
    using Bridge = MoonBridgePage::Bridge;
    static constexpr std::size_t rune_count = MoonBridgePage::rune_count;
    static constexpr std::size_t bridge_runes = MoonBridgePage::bridge_runes;
    static constexpr std::size_t button_count = 3;
    // From the folder of the game. Both have an alpha channel. The first has the panel and its pieces, the second
    // the square around a rune of the dial that is picked or under the pointer.
    static constexpr const char* texture_file = "interface_DL2012/MoonBridge_DL2012_GUI_V05_RM.bmp";
    static constexpr const char* highlight_file = "interface_DL2012/CastTime_DL2012_GUI_V2.bmp";
    // The numbers of the atlas fonts. ACTIVATE has the refused one until three runes are picked.
    static constexpr std::size_t title_font_number = 41;
    static constexpr std::size_t name_font_number = 35;
    static constexpr std::size_t word_font_number = 33;
    static constexpr std::size_t lit_word_font_number = 34;
    static constexpr std::size_t refused_word_font_number = 49;
    // The numbers of the texts in D6STRING.DAT. ACTIVATE, CLEAR and LEAVE follow each other.
    static constexpr std::uint32_t title_string = MoonBridgePage::title_string;
    static constexpr std::uint32_t first_button_string = 5263;

    struct State {
        // The learned bridge that the arrows have turned to.
        Bridge listed;
        // By rune: whether the dial shows the rune.
        std::array<bool, rune_count> known{};
        // The runes that the player has picked, in the order of the picks, `bridge_runes` at the most. A rune from
        // `rune_count` on is left out.
        std::span<const std::uint8_t> picked;
        // The wait before the travel: nothing answers, and nothing is lit.
        bool is_departing = false;
    };

    Texture texture;
    Texture highlight;
    Font title_font;
    Font name_font;
    Font word_font;
    Font lit_word_font;
    Font refused_word_font;
    // In UTF-8.
    std::string title;
    std::array<std::string, button_count> button_words;

    // `Previous` and `Next` are the arrows of the list, `Close` is the cross.
    enum class Action : std::uint8_t { Previous, Next, Pick, Activate, Clear, Leave, Close };
    struct Press {
        Action action;
        // Of `Pick`.
        std::uint8_t rune = 0;

        bool operator==(const Press&) const = default;
    };
    // What a press at `x`, `y` asks for, in pixels of a screen of `screen_width` by `screen_height`. ACTIVATE answers
    // with three runes picked. A rune answers until it is picked, even when three others are.
    static std::optional<Press> pressed(const State& state, float x, float y, float screen_width,
                                        float screen_height);
    // Adds its sprites. The pointer is at `x`, `y`, and what would answer a press there is lit.
    void add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
