#pragma once

#include "engine/ui/lock_screen.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The screen of a lock or a trap of the Steam version, a panel at the right of the middle of the screen (steam
// `0044cf50`): docs/systems/ui/lock-screen.md.
struct SteamLockScreen {
    using Attempt = LockScreen::Attempt;
    using Action = LockScreen::Action;
    using Press = LockScreen::Press;
    // From the folder of the game. Both have an alpha channel. The first has the panel and its pieces, the second
    // the square around what the pointer is over.
    static constexpr const char* texture_file = "interface_DL2012/DisarmTrap_DL2012_GUI_V05_RM.bmp";
    static constexpr const char* highlight_file = "interface_DL2012/CastTime_DL2012_GUI_V2.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 41;
    static constexpr std::size_t label_font_number = 33;
    static constexpr std::size_t value_font_number = 34;
    static constexpr std::size_t caption_font_number = 31;
    static constexpr std::size_t countdown_font_number = 35;
    // The numbers of the items that the places of `Attempt::lockpicks` are for.
    static constexpr std::array<std::int32_t, Attempt::lockpick_places> lockpick_items{198, 615, 230};

    enum Word : std::size_t {
        PickLock,
        DisarmTrap,
        Jammed,
        Locked,
        Picklock,
        Disarm,
        Bash,
        Leave,
        HintAbove,
        HintBeside,
        Trap,
        Level,
        Difficulty,
        BashPercent,
        Easy,
        Moderate,
        Hard,
        VeryHard,
        TrapDevices,
        Lockpicks,
        StartIn,
        DisarmNow,
        Go,
        Lock,
    };
    static constexpr std::size_t word_count = 24;
    // The number that each word has in D6STRING.DAT.
    static constexpr std::array<std::uint32_t, word_count> word_strings{
        5075, 5076, 5077, 5078, 5079, 5080, 5081, 5083, 5084, 5085, 5111, 5112,
        5113, 5228, 5229, 5230, 5231, 5232, 5233, 5234, 5235, 5236, 5237, 5238};

    Texture texture;
    Texture highlight;
    // One opaque white texel, for the rectangles of one colour.
    Texture white;
    Font title_font;
    Font label_font;
    Font value_font;
    Font caption_font;
    Font countdown_font;
    // In UTF-8, by `Word` and by effect. The strings of the effects are those of `LockScreen`.
    std::array<std::string, word_count> words;
    std::array<std::string, LockScreen::effect_count> effects;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what the pointer is over,
    // as `pressed` says it.
    void add(std::vector<Sprite>& sprites, const Attempt& attempt, const std::optional<Press>& lit,
             float screen_width, float screen_height) const;

    // What a press at `x`, `y` is on, in pixels of that screen: a button that answers, the cross, the frame of a
    // symbol still to find while the pointer runs, or a lockpick that the player carries until the pointer runs.
    // Nothing elsewhere.
    std::optional<Press> pressed(const Attempt& attempt, float x, float y, float screen_width,
                                 float screen_height) const;
};

} // namespace odl::ui
