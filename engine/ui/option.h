#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace odl::ui {

// What the pages of the options of both versions change: docs/systems/ui/options.md#every-option. Each page has some of
// them.
enum class Option : std::uint8_t {
    MonsterDifficulty,
    RandomEncounters,
    TargetCone,
    Compass,
    ScreenResolution,
    Gamma,
    Shadows,
    ViewDistance,
    GrassDetail,
    ToonShader,
    MouseXSensitivity,
    MouseYSensitivity,
    MouseXInvert,
    MouseYInvert,
    MouseYLock,
    CameraSmoothing,
    PointAndClick,
    ShieldBlock,
    AutoSwap,
    MasterVolume,
    EffectsVolume,
    MusicVolume,
    SpeechVolume,
    AmbientVolume,
};

using OptionSet = std::set<Option>;
// From 0 to 100 for a slider. For a choice, the index of its value in `OptionChoices`.
using OptionValues = std::map<Option, int>;
// The words for the values of each choice, in UTF-8.
using OptionChoices = std::map<Option, std::vector<std::string>>;

// A command on the pages of the keys. All texts are in UTF-8.
struct KeyRow {
    std::string label;
    // The names of its keys. Empty for none.
    std::array<std::string, 2> keys;
};

// The place of one key on the pages of the keys.
struct KeyField {
    std::size_t row = 0;
    std::size_t key = 0;

    bool operator==(const KeyField&) const = default;
};

} // namespace odl::ui
