#include "engine/data/settings.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/image.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>

namespace odl::formats {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    GameOptions, monster_difficulty, random_encounters, target_cone, compass, toon_shader, mouse_x_sensitivity,
    mouse_y_sensitivity, mouse_x_inverted, mouse_y_inverted, mouse_y_locked, camera_smoothing, width, height,
    refresh_rate, gamma, shadows, view_distance, tree_and_grass_detail, master_volume, music_volume, speech_volume,
    sound_volume, ambient_volume, point_and_click, shield_block, auto_swap_weapon)

} // namespace odl::formats

namespace odl::data {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Fixes, run_diagonally, tilt_under_water, orbit_camera, stiff_camera,
                                                damage_stops_healing)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Display, fullscreen, width, height)

namespace {

using Json = nlohmann::ordered_json;

struct DefaultKeys {
    std::string_view action;
    std::vector<std::string> keys;
};

const std::array<DefaultKeys, 21>& default_keys() {
    static const std::array<DefaultKeys, 21> keys{{
        {"forward", {"W", "Up"}},
        {"back", {"S", "Down"}},
        {"left", {"A", "Left"}},
        {"right", {"D", "Right"}},
        {"turn_left", {"Keypad 4"}},
        {"turn_right", {"Keypad 6"}},
        {"look_up", {"PageUp"}},
        {"look_down", {"PageDown"}},
        {"jump", {"Space", "Keypad 0"}},
        {"attack", {"Keypad 1"}},
        {"block", {"Keypad 3"}},
        {"use", {"Left Shift", "Right Shift"}},
        {"swap_weapon", {"Q"}},
        {"cast", {"R"}},
        {"cycle_target", {"Tab"}},
        {"camera", {"Left Ctrl", "Right Ctrl"}},
        {"camera_nearer", {"Delete"}},
        {"camera_farther", {"End"}},
        {"menu", {"Escape"}},
        {"quick_save", {"Insert"}},
        {"quick_load", {"Home"}},
    }};
    return keys;
}

constexpr std::array<std::string_view, 2> version_names{"collectors", "steam"};
constexpr std::array<std::string_view, rule_group_count> rule_group_names{"movement", "encounters", "locks", "loot"};
constexpr std::array<std::string_view, 4> skin_names{"plain", "collectors", "steam", "custom"};
constexpr std::array<std::string_view, ui_role_count> role_names{
    "vitals",      "notices", "overhead_texts", "conversation", "loot",      "new_character",
    "saved_games", "quests",  "inventory",      "spells",       "character", "breath",
    "lock",        "compass"};
static_assert(!role_names.back().empty(), "a role of the UI has no name");

template <typename Enum, std::size_t Count>
Enum named(const std::array<std::string_view, Count>& names, const std::string& name, std::string_view what) {
    const auto found = std::ranges::find(names, name);
    if (found == names.end()) {
        throw formats::FormatError("settings: no " + std::string(what) + " is called " + name);
    }
    return static_cast<Enum>(found - names.begin());
}

} // namespace

std::string_view name_of(GameVersion version) { return version_names[static_cast<std::size_t>(version)]; }
std::string_view name_of(RuleGroup group) { return rule_group_names[static_cast<std::size_t>(group)]; }
std::string_view name_of(UiSkin skin) { return skin_names[static_cast<std::size_t>(skin)]; }
std::string_view name_of(UiRole role) { return role_names[static_cast<std::size_t>(role)]; }

std::span<const std::string_view> Settings::actions() {
    static const auto names = [] {
        std::array<std::string_view, 21> all;
        for (std::size_t i = 0; i < all.size(); ++i) {
            all[i] = default_keys()[i].action;
        }
        return all;
    }();
    return names;
}

Settings::Settings() {
    for (const auto& [action, its_keys] : default_keys()) {
        keys.emplace(action, its_keys);
    }
}

Settings Settings::parse(std::span<const std::byte> json) {
    try {
        const auto file = Json::parse(std::string_view(reinterpret_cast<const char*>(json.data()), json.size()));
        Settings settings;
        settings.options = file.value("options", settings.options);
        settings.display = file.value("display", settings.display);
        const auto [narrowest, widest] = std::minmax({settings.display.width, settings.display.height});
        if (narrowest == 0 || widest > formats::Image::max_dimension) {
            throw formats::FormatError("settings: a display size that cannot be drawn");
        }
        settings.fixes = file.value("fixes", settings.fixes);
        const auto rules = file.value("rules", Json::object());
        if (!rules.is_object()) {
            throw formats::FormatError("settings: the rules are not listed by group");
        }
        for (const auto& [group, version] : rules.items()) {
            settings.rules[named<RuleGroup>(rule_group_names, group, "group of rules")] =
                named<GameVersion>(version_names, version.get<std::string>(), "version of the game");
        }
        const auto ui = file.value("ui", Json::object());
        if (ui.contains("skin")) {
            settings.ui.skin = named<UiSkin>(skin_names, ui.at("skin").get<std::string>(), "skin");
        }
        const auto parts = ui.value("parts", Json::object());
        for (const auto& [role, skin] : parts.items()) {
            settings.ui.parts[named<UiRole>(role_names, role, "part of the UI")] =
                named<UiSkin>(skin_names, skin.get<std::string>(), "skin");
        }
        const auto keys_of_the_file = file.value("keys", Json::object());
        if (!keys_of_the_file.is_object()) {
            throw formats::FormatError("settings: the keys are not listed by action");
        }
        for (const auto& [action, its_keys] : keys_of_the_file.items()) {
            const auto known = settings.keys.find(action);
            if (known == settings.keys.end()) {
                throw formats::FormatError("settings: no action is called " + action);
            }
            known->second = its_keys.get<std::vector<std::string>>();
        }
        return settings;
    } catch (const Json::exception& error) {
        throw formats::FormatError(std::string("settings: ") + error.what());
    }
}

std::string Settings::serialize() const {
    Json file;
    file["options"] = options;
    file["display"] = display;
    file["fixes"] = fixes;
    file["rules"] = Json::object();
    for (const auto& [group, version] : rules) {
        file["rules"][std::string(name_of(group))] = name_of(version);
    }
    if (ui.skin) {
        file["ui"]["skin"] = name_of(*ui.skin);
    }
    file["ui"]["parts"] = Json::object();
    for (const auto& [role, skin] : ui.parts) {
        file["ui"]["parts"][std::string(name_of(role))] = name_of(skin);
    }
    for (const auto action : actions()) {
        const auto bound = keys.find(action);
        file["keys"][std::string(action)] = bound != keys.end() ? bound->second : std::vector<std::string>{};
    }
    return file.dump(2) + '\n';
}

std::string options_json(const formats::GameOptions& options) {
    return Json(options).dump(2) + '\n';
}

} // namespace odl::data
