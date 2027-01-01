#pragma once

#include "engine/ui/amount_slider.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The page of the Collector's Edition with the settings of the mouse (1.5C `004e9d70`):
// docs/systems/ui/options.md#the-page-of-the-mouse.
struct MousePage {
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* page_file = "interface/MousePage_v2.bmp";
    static constexpr const char* lit_cross_file = "interface/RedXGlow.bmp";
    // The slots of the bitmap fonts: for every text, and for the line under the pointer.
    static constexpr std::size_t text_font_slot = 13;
    static constexpr std::size_t lit_font_slot = 11;
    // X, which turns the player, and Y, which looks up and down.
    static constexpr std::size_t axis_count = 2;
    // The numbers of the texts in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 5059;
    static constexpr std::array<std::uint32_t, axis_count> sensitivity_strings{5060, 5061};
    static constexpr std::uint32_t lock_string = 5062;
    static constexpr std::uint32_t inversion_string = 5063;
    static constexpr std::uint32_t on_string = 5064;
    static constexpr std::uint32_t off_string = 5065;

    struct Spot {
        enum class Kind : std::uint8_t { Lock, Inversion, Left, Skull, Right, Cross };

        Kind kind;
        // The axis of `Left`, `Skull` and `Right`.
        std::size_t axis = 0;

        bool operator==(const Spot&) const = default;
    };

    struct State {
        // From 0 to 100, by axis.
        std::array<int, axis_count> sensitivity{};
        bool y_locked = false;
        bool y_inverted = false;
        // The seconds that the arrows stay lit after a press, by axis.
        std::array<float, axis_count> left_lit{};
        std::array<float, axis_count> right_lit{};
        // The axis whose skull the player drags.
        std::optional<std::size_t> dragged{};

        // Does what a press on `spot` asks for. The cross is up to the caller.
        void press(const Spot& spot);
        void advance(float seconds);
    };

    Texture page;
    Texture lit_cross;
    Texture white;
    AmountSlider::Art slider;
    Font text_font;
    Font lit_font;
    // In UTF-8. All but the title, `on` and `off` have a place for their value.
    std::string title;
    std::array<std::string, axis_count> sensitivity_texts;
    std::string lock_text;
    std::string inversion_text;
    std::string on;
    std::string off;

    // What answers the pointer at `x`, `y`, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Spot> under(const State& state, float x, float y, float screen_width, float screen_height) const;
    // Moves the skull that the player drags to the pointer.
    void drag(State& state, float x, float screen_width, float screen_height) const;
    // Adds its sprites. The pointer is at `x`, `y`.
    void add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
             float screen_height) const;

private:
    std::string line_of(const Spot& spot, const State& state) const;
};

} // namespace odl::ui
