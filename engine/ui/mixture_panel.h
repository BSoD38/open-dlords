#pragma once

#include "engine/ui/amount_slider.h"
#include "engine/ui/pack_icon.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The panel beside the tab NETHER of the pack, where the player mixes reagents (1.5C `004dcc30`):
// docs/systems/ui/pages-collectors.md#the-mixture.
struct MixturePanel {
    static constexpr std::size_t max_reagents = 8;
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* panel_file = "interface/alchemist2.bmp";
    static constexpr const char* button_file = "interface/nethermixbutton.bmp";
    // The slots of the bitmap fonts.
    static constexpr std::size_t label_font_slot = 5;
    static constexpr std::size_t value_font_slot = 13;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 5014;
    static constexpr std::uint32_t clear_string = 5015;
    static constexpr std::uint32_t mix_string = 5016;
    static constexpr std::uint32_t quantity_string = 5105;
    // The tops of the icons, in pixels of the layout.
    static constexpr float result_y = 389.0F;
    static float reagent_y(std::size_t index);

    struct State {
        std::span<const PackIcon> reagents{};
        // What the reagents make, if anything.
        std::optional<PackIcon> result{};
        std::string result_name{};
        AmountSlider slider{};
    };

    Texture panel;
    Texture button;
    Texture white;
    AmountSlider::Art slider;
    Font label_font;
    Font value_font;
    // In UTF-8.
    std::string title;
    std::string quantity_word;
    std::string clear_word;
    std::string mix_word;

    struct Spot {
        enum class Kind : std::uint8_t { Reagent, Result, Left, Skull, Right, Clear, Mix };
        Kind kind;
        // The index into `State::reagents`.
        std::size_t index = 0;

        bool operator==(const Spot&) const = default;
    };
    // What answers the pointer at `x`, `y`, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Spot> under(const State& state, float x, float y, float screen_width, float screen_height) const;
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui
