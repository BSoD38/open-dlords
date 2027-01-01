#pragma once

#include "engine/ui/option.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_options_frame.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The page with the settings of the Steam version (steam `00440ed0`, `00440690`):
// docs/systems/ui/options.md#the-screen-of-steam.
struct SteamOptionsPage {
    using Button = SteamOptionsFrame::Button;
    struct OptionString {
        Option option;
        std::uint32_t number;
    };

    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/DL2012_Config_1280x1024_RM_V03.bmp";
    // The numbers in D6STRING.DAT: GRAPHICS, GAME and SOUND, and the options of the page.
    static constexpr std::array<std::uint32_t, 3> heading_strings{4010, 4011, 4012};
    static constexpr std::array<OptionString, 22> label_strings{{{Option::MonsterDifficulty, 4018},
                                                                 {Option::RandomEncounters, 4019},
                                                                 {Option::PointAndClick, 4063},
                                                                 {Option::ShieldBlock, 4065},
                                                                 {Option::TargetCone, 4062},
                                                                 {Option::AutoSwap, 4069},
                                                                 {Option::MouseXInvert, 4022},
                                                                 {Option::MouseYInvert, 4023},
                                                                 {Option::ScreenResolution, 4025},
                                                                 {Option::Shadows, 4027},
                                                                 {Option::ToonShader, 4024},
                                                                 {Option::MouseXSensitivity, 4020},
                                                                 {Option::MouseYSensitivity, 4021},
                                                                 {Option::CameraSmoothing, 4064},
                                                                 {Option::Gamma, 4026},
                                                                 {Option::ViewDistance, 4028},
                                                                 {Option::GrassDetail, 4040},
                                                                 {Option::MasterVolume, 4029},
                                                                 {Option::EffectsVolume, 4030},
                                                                 {Option::MusicVolume, 4031},
                                                                 {Option::SpeechVolume, 4032},
                                                                 {Option::AmbientVolume, 4033}}};
    // Of the values of a choice, from value 0 on. Empty for the resolution, which has no words in the file.
    static std::span<const std::uint32_t> value_strings(Option choice);

    struct Spot {
        enum class Kind : std::uint8_t { Left, Right, Thumb, Button };

        Kind kind;
        // Of `Left`, `Right` and `Thumb`.
        Option option{};
        // Of `Button`.
        Button button{};

        bool operator==(const Spot&) const = default;
    };

    struct State {
        struct Drag {
            Option option;
            // How far the pointer is from the left edge of the thumb, in pixels of the layout.
            float grip = 0;
            bool has_changed = false;
        };

        // The value of every option of the page, and the words of every choice.
        OptionValues values{};
        OptionChoices choices{};
        // These are grey and answer nothing.
        OptionSet unavailable{};
        std::optional<Drag> dragged{};
        // The option that has just changed, and the one whose thumb the player has just let go at another value. The
        // caller empties both.
        std::optional<Option> changed{};
        std::optional<Option> let_go{};
        // The numbers of the sounds to start now. The caller empties it.
        std::vector<std::int32_t> sounds{};

        // Does what a press on `spot` with the pointer at `x` asks for. The buttons are up to the caller.
        void press(const Spot& spot, float x, float screen_width, float screen_height);
        // To be called while the button of the mouse is held, and once it is not.
        void drag(float x, float screen_width, float screen_height);
        void release();
    };

    Texture texture;
    // In UTF-8.
    std::array<std::string, 3> headings;
    std::map<Option, std::string> labels;

    // What the pointer at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`. Nothing while the
    // player drags a thumb.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
    // `lit` is what the pointer is on, as `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
             const SteamOptionsFrame& frame, float screen_width, float screen_height) const;
};

} // namespace odl::ui
