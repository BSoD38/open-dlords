#include "engine/data/settings.h"

#include "engine/formats/byte_reader.h"

#include <nlohmann/json.hpp>

#include <array>

namespace odl::formats {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    GameOptions, monster_difficulty, random_encounters, target_cone, compass, toon_shader, mouse_x_sensitivity,
    mouse_y_sensitivity, mouse_x_inverted, mouse_y_inverted, mouse_y_locked, camera_smoothing, width, height,
    refresh_rate, gamma, shadows, view_distance, tree_and_grass_detail, master_volume, music_volume, speech_volume,
    sound_volume, ambient_volume, point_and_click, shield_block, auto_swap_weapon)

} // namespace odl::formats

namespace odl::data {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Fixes, run_diagonally)

namespace {

using Json = nlohmann::ordered_json;

struct DefaultKeys {
    std::string_view action;
    std::vector<std::string> keys;
};

const std::array<DefaultKeys, 20>& default_keys() {
    static const std::array<DefaultKeys, 20> keys{{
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
        {"camera", {"Left Ctrl", "Right Ctrl"}},
        {"camera_nearer", {"Delete"}},
        {"camera_farther", {"End"}},
        {"menu", {"Escape"}},
        {"quick_save", {"F5"}},
        {"quick_load", {"F9"}},
    }};
    return keys;
}

} // namespace

std::span<const std::string_view> Settings::actions() {
    static const auto names = [] {
        std::array<std::string_view, 20> all;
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
        settings.fixes = file.value("fixes", settings.fixes);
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
    file["fixes"] = fixes;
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
