#include "engine/data/settings.h"

#include "engine/data/character.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/image.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"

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
                                                damage_stops_healing, goblin_mage_footsteps, attacks_break_props)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Display, fullscreen, width, height)

namespace {

using Json = nlohmann::ordered_json;

struct DefaultKeys {
    std::string action;
    std::vector<std::string> keys;
};

std::vector<DefaultKeys> make_default_keys() {
    std::vector<DefaultKeys> keys{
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
        {"ready_spell", {"F"}},
        {"cycle_target", {"Tab"}},
        {"camera", {"Left Ctrl", "Right Ctrl"}},
        {"camera_nearer", {"Delete"}},
        {"camera_farther", {"End"}},
        {"quest_log", {"L"}},
        {"inventory", {"I"}},
        {"spellbook", {"B"}},
        {"character", {"C"}},
        {"classes_and_skills", {"V"}},
        {"mouse_page", {"V"}},
        {"help", {"/"}},
        {"mouse_y_lock", {"Z"}},
        {"menu", {"Escape"}},
        {"quick_save", {"Insert"}},
        {"quick_load", {"Home"}},
    };
    // 1.5C `004376d0`, Steam `00443c30`.
    constexpr std::array<const char*, Character::quick_slot_count> of_the_slots{
        "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",  "9",  "0",   "-",   "=",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
    for (std::size_t slot = 0; slot < of_the_slots.size(); ++slot) {
        keys.push_back({Settings::quick_slot_action(slot), {of_the_slots[slot]}});
    }
    return keys;
}

const std::vector<DefaultKeys>& default_keys() {
    static const auto keys = make_default_keys();
    return keys;
}

constexpr std::array<std::string_view, game_version_count> version_names{"collectors", "steam"};
constexpr std::array<std::string_view, rule_group_count> rule_group_names{"movement", "encounters", "locks", "loot",
                                                                          "conversation", "music"};
constexpr std::array<std::string_view, 4> skin_names{"plain", "collectors", "steam", "custom"};
constexpr std::array<std::string_view, ui_role_count> role_names{
    "vitals",        "notices",     "overhead_texts", "conversation", "loot",   "main_menu",
    "new_character", "saved_games", "quests",         "inventory",    "spells", "character",
    "breath",        "lock",        "compass",        "message_box", "options"};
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
        std::vector<std::string_view> all;
        for (const auto& [action, its_keys] : default_keys()) {
            all.emplace_back(action);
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

std::vector<std::string> Settings::bind(std::string_view action, std::size_t place, const std::string& key) {
    // Each version has only one of these two.
    const auto can_share = [&](std::string_view other) {
        return (action == "mouse_page" && other == "classes_and_skills") ||
               (action == "classes_and_skills" && other == "mouse_page");
    };
    const auto is_the_key = [&](const std::string& each) { return formats::same_ignoring_case(each, key); };
    std::vector<std::string> losers;
    for (auto& [other, its_keys] : keys) {
        if (other != action && !can_share(other) && std::erase_if(its_keys, is_the_key) > 0) {
            losers.push_back(other);
        }
    }
    auto& own = keys[std::string(action)];
    own.resize(std::max(own.size(), place + 1));
    own[place].clear();
    std::erase_if(own, is_the_key);
    *std::ranges::find(own, std::string()) = key;
    std::erase(own, std::string());
    return losers;
}

Settings Settings::parse(std::span<const std::byte> json) {
    try {
        const auto file = Json::parse(std::string_view(reinterpret_cast<const char*>(json.data()), json.size()));
        Settings settings;
        const auto games = file.value("games", Json::object());
        if (games.contains("main")) {
            settings.games.main =
                named<GameVersion>(version_names, games.at("main").get<std::string>(), "version of the game");
        }
        for (std::size_t version = 0; version < game_version_count; ++version) {
            settings.games.folders[version] =
                formats::path_of(games.value(std::string(version_names[version]), std::string()));
        }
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
        bool names_a_quick_slot = false;
        for (const auto& [action, its_keys] : keys_of_the_file.items()) {
            const auto known = settings.keys.find(action);
            if (known == settings.keys.end()) {
                throw formats::FormatError("settings: no action is called " + action);
            }
            known->second = its_keys.get<std::vector<std::string>>();
            names_a_quick_slot = names_a_quick_slot || action.starts_with("quick_slot_");
        }
        // A file that names no quick slot may have F5 and F9 as the defaults of these two, which the slots have now.
        if (!names_a_quick_slot) {
            const Settings defaults;
            for (const auto& [action, old_key] : {std::pair{"quick_save", "F5"}, std::pair{"quick_load", "F9"}}) {
                auto& its_keys = settings.keys.find(action)->second;
                if (its_keys == std::vector<std::string>{old_key}) {
                    its_keys = defaults.keys.find(action)->second;
                }
            }
        }
        return settings;
    } catch (const Json::exception& error) {
        throw formats::FormatError(std::string("settings: ") + error.what());
    }
}

std::string Settings::serialize() const {
    Json file;
    file["games"]["main"] = name_of(games.main);
    for (std::size_t version = 0; version < game_version_count; ++version) {
        file["games"][std::string(version_names[version])] = formats::text_of(games.folders[version]);
    }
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
