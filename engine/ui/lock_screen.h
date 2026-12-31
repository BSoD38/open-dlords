#pragma once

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

// The screen of a lock or a trap of the Collector's Edition, over the scene at the bottom of the screen (1.5C
// `0043f0b0`): docs/systems/ui.md.
struct LockScreen {
    static constexpr std::size_t symbol_count = 9;
    static constexpr std::size_t effect_count = 14;
    static constexpr std::size_t ring_places = 7;
    // The files of the art, from the folder of the game. A symbol has every pixel, and the others have the pixels
    // of pure green for what shows nothing.
    static constexpr const char* frame_file = "interface/DisarmTrapV3.bmp";
    static constexpr const char* button_file = "interface/disarm_blank.bmp";
    static constexpr const char* grey_frame_file = "interface/disarm_grey.bmp";
    static constexpr const char* gold_frame_file = "interface/disarm_gold.bmp";
    // The 3, the 2, the 1 and the GO!.
    static constexpr std::array<const char*, 4> countdown_files{"interface/disarm_3.bmp", "interface/disarm_2.bmp",
                                                                "interface/disarm_1.bmp", "interface/disarm_go.bmp"};
    static std::string plain_symbol_file(std::size_t symbol);
    static std::string coloured_symbol_file(std::size_t symbol);
    // The slots of the bitmap fonts.
    static constexpr std::size_t label_font_slot = 5;
    static constexpr std::size_t value_font_slot = 13;
    static constexpr std::size_t hint_font_slot = 11;

    enum Word : std::size_t {
        PickLock,
        DisarmTrap,
        Jammed,
        Locked,
        Picklock,
        Disarm,
        Bash,
        Inventory,
        Leave,
        HintAbove,
        HintBeside,
        Trap,
        Level,
        Odds,
    };
    static constexpr std::size_t word_count = 14;
    // The number that each word has in D6STRING.DAT.
    static constexpr std::array<std::uint32_t, word_count> word_strings{5075, 5076, 5077, 5078, 5079, 5080, 5081,
                                                                        5082, 5083, 5084, 5085, 5111, 5112, 5113};
    // The string of the name of effect 0. Those of the other effects follow it.
    static constexpr std::uint32_t first_effect_string = 9800;

    struct ToFind {
        std::uint8_t symbol = 0;
        bool found = false;
    };
    // What the screen shows of an attempt: see `rules::LockAttempt`.
    struct Attempt {
        // 0 for a lock, otherwise the effect of the trap.
        int effect = 0;
        int level = 0;
        bool jammed = false;
        // In percent: the chance of the attempt, and how well the player sees the ring before the pointer runs.
        int chance = 0;
        int inspect_chance = 0;
        std::array<std::uint8_t, ring_places> ring{};
        std::span<const ToFind> to_find{};
        // The seconds until the pointer runs, 0 when the countdown is not under way.
        float countdown = 0;
        bool running = false;
        // The player tries by itself.
        bool automatic = false;
        // Where the pointer is, in places of the ring from its start.
        float position = 0;
        // The icon of the item that the player chose to help, if any.
        std::optional<Region> chosen_item{};
    };

    Texture frame;
    Texture button;
    Texture grey_frame;
    Texture gold_frame;
    std::array<Texture, 4> countdown{};
    // The blue-grey symbols and the coloured ones.
    std::array<Texture, symbol_count> plain_symbols{};
    std::array<Texture, symbol_count> coloured_symbols{};
    // One opaque white texel, for the rectangles of one colour.
    Texture white;
    Font label_font;
    Font value_font;
    Font hint_font;
    // In UTF-8, by `Word` and by effect.
    std::array<std::string, word_count> words;
    std::array<std::string, effect_count> effects;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, const Attempt& attempt, float screen_width, float screen_height) const;

    // What the player asks for with a press of the mouse button. The first four are the buttons, from the top.
    enum class Action : std::uint8_t { Start, Bash, Inventory, Leave, Pick };
    struct Press {
        Action action;
        // For `Pick`: the index into `Attempt::to_find`.
        std::size_t to_find = 0;
    };
    // What a press at `x`, `y` is on, in pixels of that screen: a button that is drawn, or the frame of a symbol
    // still to find while the pointer runs and the player plays. Nothing elsewhere.
    std::optional<Press> pressed(const Attempt& attempt, float x, float y, float screen_width,
                                 float screen_height) const;
};

} // namespace odl::ui
