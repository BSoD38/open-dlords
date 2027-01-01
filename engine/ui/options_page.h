#pragma once

#include "engine/ui/amount_slider.h"
#include "engine/ui/option.h"
#include "engine/ui/options_screen.h"
#include "engine/ui/sprite.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The page of the settings of the Collector's Edition, with 9 choices and 11 sliders (1.5C `00435cb0`):
// docs/systems/ui/options.md#the-screen-of-the-collectors-edition.
struct OptionsPage {
    // From the folder of the game. The rails are opaque, and on the others the pixels of pure green show nothing.
    static constexpr const char* wide_box_file = "savegfx/conf_opboxL.bmp";
    static constexpr const char* narrow_box_file = "savegfx/conf_opboxS.bmp";
    static constexpr const char* wide_rail_file = "savegfx/conf_sliderL.bmp";
    static constexpr const char* narrow_rail_file = "savegfx/conf_sliderS.bmp";
    static constexpr const char* thumb_file = AmountSlider::skull_file;

    // The numbers in D6STRING.DAT of the label of an option and of the words of its values. A slider has no words.
    struct Strings {
        Option option;
        std::uint32_t label;
        std::uint32_t first_value;
        std::uint32_t value_count;
    };
    static constexpr std::array<Strings, 20> strings{{{Option::MonsterDifficulty, 4018, 4002, 3},
                                                      {Option::RandomEncounters, 4019, 4005, 3},
                                                      {Option::TargetCone, 4062, 4008, 2},
                                                      {Option::Compass, 4063, 4008, 2},
                                                      {Option::MouseXInvert, 4022, 4008, 2},
                                                      {Option::MouseYInvert, 4023, 4008, 2},
                                                      {Option::MouseYLock, 4024, 4008, 2},
                                                      {Option::ScreenResolution, 4025, 4010, 5},
                                                      {Option::Shadows, 4027, 4008, 2},
                                                      {Option::MouseXSensitivity, 4020, 0, 0},
                                                      {Option::MouseYSensitivity, 4021, 0, 0},
                                                      {Option::CameraSmoothing, 4064, 0, 0},
                                                      {Option::Gamma, 4026, 0, 0},
                                                      {Option::ViewDistance, 4028, 0, 0},
                                                      {Option::GrassDetail, 4040, 0, 0},
                                                      {Option::MasterVolume, 4029, 0, 0},
                                                      {Option::EffectsVolume, 4030, 0, 0},
                                                      {Option::MusicVolume, 4031, 0, 0},
                                                      {Option::SpeechVolume, 4032, 0, 0},
                                                      {Option::AmbientVolume, 4033, 0, 0}}};

    struct State {
        struct Drag {
            Option option;
            // From the pointer to the left edge of the thumb, in pixels of the layout.
            float grip = 0;
            bool has_changed = false;
        };

        // Of every option in `strings`.
        OptionValues values{};
        // These are grey and answer nothing.
        OptionSet unavailable{};
        std::optional<Drag> dragged{};
        // The option whose value the player has just changed, and the slider whose thumb the player has just let go at
        // another value. The caller empties both.
        std::optional<Option> changed{};
        std::optional<Option> let_go{};
        // The numbers of the sounds to start now. The caller empties it.
        std::vector<std::int32_t> sounds{};

        // The player no longer holds the button of the mouse.
        void release();
    };

    Texture wide_box;
    Texture narrow_box;
    Texture wide_rail;
    Texture narrow_rail;
    Texture thumb;
    // In UTF-8, of every option in `strings`.
    std::map<Option, std::string> labels;
    OptionChoices choices;

    // Does what a click at `x`, `y` asks for, in pixels of a screen of `screen_width` by `screen_height`. What one of
    // the three buttons asks for is up to the caller.
    std::optional<OptionsScreen::Button> press(State& state, float x, float y, float screen_width,
                                               float screen_height) const;
    // Moves the thumb that the player holds with the pointer.
    static void drag(State& state, float x, float screen_width, float screen_height);
    void add(std::vector<Sprite>& sprites, const State& state, const OptionsScreen& shared, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
