#include "engine/importer/settings_import.h"

#include "engine/formats/io.h"

#include <algorithm>
#include <array>
#include <set>
#include <span>
#include <string>

namespace odl::importer {

namespace {

struct Command {
    std::string_view action;
    std::string_view collectors;
    std::string_view steam;
};

// The Collector's Edition reused some command names for other functions: the labels of its keyboard screen
// tell what each does. docs/formats/configuration.md has both tables.
constexpr std::array commands{
    Command{"forward", "+forward", "+forward"},
    Command{"back", "+back", "+back"},
    Command{"left", "+moveleft", "+moveleft"},
    Command{"right", "+moveright", "+moveright"},
    Command{"turn_left", "+lookleft", "+lookleft"},
    Command{"turn_right", "+lookright", "+lookright"},
    Command{"look_up", "+lookup", "+lookup"},
    Command{"look_down", "+lookdown", "+lookdown"},
    Command{"jump", "jump", "jump"},
    // In the Steam release `+blockbutton` toggles a point and click mode, and only the mouse blocks.
    Command{"block", "+blockbutton", ""},
    Command{"attack", "+actionbutton", "+actionbutton"},
    Command{"use", "run_toggle", "object_action"},
    Command{"swap_weapon", "attack_mode", "swap_weapon"},
    Command{"ready_spell", "split_party", ""},
    Command{"cycle_target", "", "target_cycle"},
    Command{"camera", "+safemode_override", ""},
    Command{"camera_nearer", "+cam_swingleft", "+cam_zoomin"},
    Command{"camera_farther", "+cam_swingright", "+cam_zoomout"},
    Command{"quest_log", "cam_swinglock", "quest_log"},
    Command{"inventory", "realtime_turnbase", "mouse_menu"},
    Command{"spellbook", "", "magic_display"},
    Command{"character", "group_party", "equip_page"},
    Command{"classes_and_skills", "", "pcstat_page"},
    Command{"mouse_page", "cam_toggle", ""},
    Command{"help", "devstats", ""},
    Command{"mouse_y_lock", "cam_move", ""},
    Command{"menu", "quit_game", "game_menu"},
};

struct Key {
    std::uint8_t code;
    std::string_view name;
};

constexpr std::array keys{
    Key{0x01, "Escape"},    Key{0x02, "1"},          Key{0x03, "2"},         Key{0x04, "3"},
    Key{0x05, "4"},         Key{0x06, "5"},          Key{0x07, "6"},         Key{0x08, "7"},
    Key{0x09, "8"},         Key{0x0a, "9"},          Key{0x0b, "0"},         Key{0x0c, "-"},
    Key{0x0d, "="},         Key{0x0e, "Backspace"},  Key{0x0f, "Tab"},       Key{0x10, "Q"},
    Key{0x11, "W"},         Key{0x12, "E"},          Key{0x13, "R"},         Key{0x14, "T"},
    Key{0x15, "Y"},         Key{0x16, "U"},          Key{0x17, "I"},         Key{0x18, "O"},
    Key{0x19, "P"},         Key{0x1a, "["},          Key{0x1b, "]"},         Key{0x1c, "Return"},
    Key{0x1d, "Left Ctrl"}, Key{0x1e, "A"},          Key{0x1f, "S"},         Key{0x20, "D"},
    Key{0x21, "F"},         Key{0x22, "G"},          Key{0x23, "H"},         Key{0x24, "J"},
    Key{0x25, "K"},         Key{0x26, "L"},          Key{0x27, ";"},         Key{0x28, "'"},
    Key{0x29, "`"},         Key{0x2a, "Left Shift"}, Key{0x2b, "\\"},        Key{0x2c, "Z"},
    Key{0x2d, "X"},         Key{0x2e, "C"},          Key{0x2f, "V"},         Key{0x30, "B"},
    Key{0x31, "N"},         Key{0x32, "M"},          Key{0x33, ","},         Key{0x34, "."},
    Key{0x35, "/"},         Key{0x36, "Right Shift"}, Key{0x37, "Keypad *"}, Key{0x38, "Left Alt"},
    Key{0x39, "Space"},     Key{0x3a, "CapsLock"},   Key{0x3b, "F1"},        Key{0x3c, "F2"},
    Key{0x3d, "F3"},        Key{0x3e, "F4"},         Key{0x3f, "F5"},        Key{0x40, "F6"},
    Key{0x41, "F7"},        Key{0x42, "F8"},         Key{0x43, "F9"},        Key{0x44, "F10"},
    Key{0x47, "Keypad 7"},  Key{0x48, "Keypad 8"},   Key{0x49, "Keypad 9"},  Key{0x4a, "Keypad -"},
    Key{0x4b, "Keypad 4"},  Key{0x4c, "Keypad 5"},   Key{0x4d, "Keypad 6"},  Key{0x4e, "Keypad +"},
    Key{0x4f, "Keypad 1"},  Key{0x50, "Keypad 2"},   Key{0x51, "Keypad 3"},  Key{0x52, "Keypad 0"},
    Key{0x53, "Keypad ."},  Key{0x57, "F11"},        Key{0x58, "F12"},       Key{0x9c, "Keypad Enter"},
    Key{0x9d, "Right Ctrl"}, Key{0xb5, "Keypad /"},  Key{0xb8, "Right Alt"}, Key{0xc7, "Home"},
    Key{0xc8, "Up"},        Key{0xc9, "PageUp"},     Key{0xcb, "Left"},      Key{0xcd, "Right"},
    Key{0xcf, "End"},       Key{0xd0, "Down"},       Key{0xd1, "PageDown"},  Key{0xd2, "Insert"},
    Key{0xd3, "Delete"},
};

} // namespace

std::optional<std::string_view> action_of(std::string_view command, bool steam) {
    const auto found = std::find_if(commands.begin(), commands.end(), [&](const Command& known) {
        return command == (steam ? known.steam : known.collectors);
    });
    return found != commands.end() ? std::optional(found->action) : std::nullopt;
}

std::optional<std::string_view> sdl_key_name(std::uint8_t key) {
    const auto found = std::find_if(keys.begin(), keys.end(), [key](const Key& known) { return known.code == key; });
    return found != keys.end() ? std::optional(found->name) : std::nullopt;
}

void take_keys(data::Settings& settings, const formats::KeyScript& script, bool steam) {
    std::set<std::string_view> taken;
    for (const auto& binding : script.bindings) {
        const auto action = action_of(binding.command, steam);
        const auto key = sdl_key_name(binding.key);
        if (!action || !key) {
            continue;
        }
        auto& its_keys = settings.keys[std::string(*action)];
        if (taken.insert(*action).second) {
            its_keys.clear();
        }
        its_keys.emplace_back(*key);
    }
}

data::Settings import_settings(const std::filesystem::path& game_dir, bool steam) {
    data::Settings settings;
    if (steam) {
        settings.options.target_cone = true;
        settings.options.mouse_y_sensitivity = 50;
        settings.options.music_volume = 50;
    }
    if (const auto options = formats::find_file_ignoring_case(game_dir, steam ? "config.dat" : "gameopt.dat")) {
        settings.options = formats::GameOptions::parse(formats::read_file(*options));
    }
    if (const auto keys_file = formats::find_file_ignoring_case(game_dir, "default.kbd")) {
        take_keys(settings, formats::KeyScript::parse(formats::read_file(*keys_file)), steam);
    }
    return settings;
}

data::Settings settings_in(const std::filesystem::path& file, const std::filesystem::path& game_dir, bool steam) {
    if (!std::filesystem::exists(file)) {
        const auto misplaced = file.parent_path() / "imported" / file.filename();
        if (std::filesystem::exists(misplaced)) {
            formats::replace_file(file, formats::read_file(misplaced));
            std::filesystem::remove(misplaced);
        } else {
            const auto text = import_settings(game_dir, steam).serialize();
            formats::replace_file(file, std::as_bytes(std::span(text)));
        }
    }
    return data::Settings::parse(formats::read_file(file));
}

} // namespace odl::importer
