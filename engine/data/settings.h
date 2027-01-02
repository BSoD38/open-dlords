#pragma once

#include "engine/formats/configuration.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// Optional fixes of the original game's behaviour, each switched on its own: docs/original-faults.md.
// `Ui::show_settings` of the game program has a checkbox for each.
struct Fixes {
    // Forward and a sideways key together run at 45 degrees with the body turned that way, as in the
    // Steam release. Sidestepping and going back are as the Collector's Edition has them.
    bool run_diagonally = false;
    // Under water the body leans to where the player looks also while it hovers and fights. Both versions tilt only a
    // player that swims forward.
    bool tilt_under_water = false;
    // The camera orbits a player who stands still. One who moves or acts turns to face away from the camera.
    bool orbit_camera = false;
    // The camera follows the mouse and the player without easing.
    bool stiff_camera = false;
    // Steam version only: any damage but poison stops the natural healing of the player for 5 seconds, as an attack
    // does. The original heals on through drowning, burning and bleeding.
    bool damage_stops_healing = false;
    // The goblin mage makes footsteps. The original has sounds for it and no room for them in its table.
    bool goblin_mage_footsteps = false;
    // A melee hit of the player that meets no creature breaks the crate or barrel in front. In the original, an attack
    // breaks a prop only if the use key would use that prop.
    bool attacks_break_props = false;

    bool operator==(const Fixes&) const = default;
};

// How the game is shown. `GameOptions` has the resolution of the original, which the engine does not use.
struct Display {
    bool fullscreen = false;
    // The size of the window, or the display mode when fullscreen.
    std::uint32_t width = 1280;
    std::uint32_t height = 720;

    bool operator==(const Display&) const = default;
};

enum class GameVersion : std::uint8_t { Collectors, Steam };
inline constexpr std::size_t game_version_count = 2;

// The games that start when the command line names no folder. The player chooses them on the start screen.
struct Games {
    // The version that is played. The other one is for the rules and the looks that need it.
    GameVersion main = GameVersion::Collectors;
    // By `GameVersion`. Empty for a version that the player does not have.
    std::array<std::filesystem::path, game_version_count> folders;

    const std::filesystem::path& main_folder() const { return folders[static_cast<std::size_t>(main)]; }
    const std::filesystem::path& other_folder() const { return folders[1 - static_cast<std::size_t>(main)]; }

    bool operator==(const Games&) const = default;
};

// A part of the rules that can be of either version, whichever is played: docs/systems/rulesets.md.
enum class RuleGroup : std::uint8_t { Movement, Survival, Healing, Encounters, Locks, Loot, Conversation, Music };
inline constexpr std::size_t rule_group_count = 8;

// The version whose rules the player asks for. A group that is left out goes by the rules of the version in play.
using RuleChoice = std::map<RuleGroup, GameVersion>;

// Whose look a part of the UI has. `Plain` is a stand-in window of Dear ImGui, and `Custom` a look of this engine's
// own, which neither version of the game has.
enum class UiSkin : std::uint8_t { Plain, Collectors, Steam, Custom };

// What a part of the UI is for: docs/systems/ui/README.md.
enum class UiRole : std::uint8_t {
    Vitals,
    Notices,
    OverheadTexts,
    Conversation,
    Loot,
    MainMenu,
    NewCharacter,
    SavedGames,
    Quests,
    Inventory,
    Spells,
    Character,
    Breath,
    Lock,
    MoonBridge,
    Compass,
    MessageBox,
    Options,
};
inline constexpr std::size_t ui_role_count = 18;

// The names that the settings file has for them.
std::string_view name_of(GameVersion version);
std::string_view name_of(RuleGroup group);
std::string_view name_of(UiSkin skin);
std::string_view name_of(UiRole role);

// The skins that the player asks for.
struct UiChoice {
    // For every role that `parts` leaves out. Without one, the skin of the version in play.
    std::optional<UiSkin> skin;
    std::map<UiRole, UiSkin> parts;

    bool operator==(const UiChoice&) const = default;
};

// The engine's own settings, kept as JSON among the player's files. If the file is missing, the game program creates it
// from the game's options and keys; after that the player edits it. docs/formats/configuration.md has its layout.
struct Settings {
    // The actions that a key can be bound to.
    static std::span<const std::string_view> actions();
    // That of the key of a slot of `Character::quick_slots`, counted from 0.
    static std::string quick_slot_action(std::size_t slot) { return "quick_slot_" + std::to_string(slot + 1); }

    Games games;
    formats::GameOptions options;
    Display display;
    Fixes fixes;
    RuleChoice rules;
    UiChoice ui;
    // The keys bound to each action, as SDL scancode names (physical key positions).
    std::map<std::string, std::vector<std::string>, std::less<>> keys;

    // Uses the keys of the Collector's Edition.
    Settings();

    // Gives `action` a key, by its SDL scancode name, in place of the one at `place`: 0 for its first key, 1 for its
    // second. Takes the key from every other action and returns those that lost it. `mouse_page` and
    // `classes_and_skills` can have the same key.
    std::vector<std::string> bind(std::string_view action, std::size_t place, const std::string& key);

    // Values that the text leaves out keep their defaults.
    static Settings parse(std::span<const std::byte> json);
    std::string serialize() const;

    bool operator==(const Settings&) const = default;
};

// Used to show the options of the original's options file.
std::string options_json(const formats::GameOptions& options);

} // namespace odl::data
