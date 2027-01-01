#pragma once

#include "engine/ui/amount_slider.h"
#include "engine/ui/pack_icon.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The box of the Collector's Edition that asks how many of an item the player drops, and that identifies and mends it
// (1.5C `004e47b0`): docs/systems/ui/pages-collectors.md#the-quantity-box.
struct QuantityBox {
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* box_file = "interface/tradeqty.bmp";
    static constexpr const char* button_file = "interface/nethermixbutton.bmp";
    static constexpr const char* lit_cross_file = "interface/RedXGlow.bmp";
    // The slots of the bitmap fonts.
    static constexpr std::size_t label_font_slot = 5;
    static constexpr std::size_t value_font_slot = 13;
    static constexpr std::size_t number_font_slot = 10;

    // What the first label and the upper button are for.
    enum class Offer : std::uint8_t { Cancel, Identify, Repair };
    static constexpr std::size_t offer_count = 3;
    // The numbers of the words in D6STRING.DAT, by `Offer`.
    static constexpr std::array<std::uint32_t, offer_count> label_strings{5137, 5168, 5169};
    static constexpr std::array<std::uint32_t, offer_count> button_strings{5052, 5055, 5056};
    static constexpr std::uint32_t value_string = 5051;
    static constexpr std::uint32_t drop_string = 5057;
    // The top of the item's icon, in pixels of the layout.
    static constexpr float icon_y = 236.0F;

    struct State {
        Offer offer = Offer::Cancel;
        std::string name{};
        PackIcon icon{};
        // The chance to identify the item, or how much of it is whole once it is mended.
        int percent = 0;
        int price = 0;
        AmountSlider slider{};
    };

    Texture box;
    Texture button;
    Texture lit_cross;
    Texture white;
    AmountSlider::Art slider;
    Font label_font;
    Font value_font;
    Font number_font;
    // In UTF-8.
    std::array<std::string, offer_count> labels;
    std::array<std::string, offer_count> buttons;
    std::string value_word;
    std::string drop_word;

    enum class Spot : std::uint8_t { Cross, Left, Skull, Right, Offer, Drop, Icon };
    // What answers the pointer at `x`, `y`, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Spot> under(const State& state, float x, float y, float screen_width, float screen_height) const;
    // Adds its sprites. The pointer is at `x`, `y`.
    void add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
