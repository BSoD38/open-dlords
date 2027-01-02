#include "engine/formats/configuration.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

namespace odl::formats {

namespace {

struct NamedKey {
    std::string_view name;
    std::uint8_t code;
};

constexpr std::array named_keys{
    NamedKey{"MOUSE1", 0xf0},      NamedKey{"MOUSE2", 0xf1},      NamedKey{"MOUSE3", 0xf2},
    NamedKey{"K_BACKSPACE", 0x0e}, NamedKey{"K_TAB", 0x0f},       NamedKey{"K_LSHIFT", 0x2a},
    NamedKey{"K_RSHIFT", 0x36},    NamedKey{"K_RETURN", 0x1c},    NamedKey{"K_SPACE", 0x39},
    NamedKey{"K_PGUP", 0xc9},      NamedKey{"K_PGDN", 0xd1},      NamedKey{"K_END", 0xcf},
    NamedKey{"K_HOME", 0xc7},      NamedKey{"K_LEFT", 0xcb},      NamedKey{"K_UP", 0xc8},
    NamedKey{"K_RIGHT", 0xcd},     NamedKey{"K_DOWN", 0xd0},      NamedKey{"K_INS", 0xd2},
    NamedKey{"K_DEL", 0xd3},       NamedKey{"K_NUMPAD0", 0x52},   NamedKey{"K_NUMPAD1", 0x4f},
    NamedKey{"K_NUMPAD2", 0x50},   NamedKey{"K_NUMPAD3", 0x51},   NamedKey{"K_NUMPAD4", 0x4b},
    NamedKey{"K_NUMPAD5", 0x4c},   NamedKey{"K_NUMPAD6", 0x4d},   NamedKey{"K_NUMPAD7", 0x47},
    NamedKey{"K_NUMPAD8", 0x48},   NamedKey{"K_NUMPAD9", 0x49},   NamedKey{"K_SUBTRACT", 0x4a},
    NamedKey{"K_ADD", 0x4e},       NamedKey{"K_MULTIPLY", 0x37},  NamedKey{"K_DECIMAL", 0x53},
    NamedKey{"K_DIVIDE", 0xb5},    NamedKey{"K_F1", 0x3b},        NamedKey{"K_F2", 0x3c},
    NamedKey{"K_F3", 0x3d},        NamedKey{"K_F4", 0x3e},        NamedKey{"K_F5", 0x3f},
    NamedKey{"K_F6", 0x40},        NamedKey{"K_F7", 0x41},        NamedKey{"K_F8", 0x42},
    NamedKey{"K_F9", 0x43},        NamedKey{"K_F10", 0x44},       NamedKey{"K_F11", 0x57},
    NamedKey{"K_F12", 0x58},       NamedKey{"K_RCONTROL", 0x9d},  NamedKey{"K_LCONTROL", 0x1d},
    NamedKey{"K_ENTER", 0x9c},     NamedKey{"?", 0x35},           NamedKey{"K_QUESTION", 0x35},
    NamedKey{"K_SLASH", 0x35},     NamedKey{"K_BACKSLASH", 0x2b}, NamedKey{"K_CAPSLOCK", 0x3a},
    NamedKey{"K_TILDE", 0x29},     NamedKey{"K_ESCAPE", 0x01},    NamedKey{"K_COMMA", 0x33},
    NamedKey{"K_PERIOD", 0x34},    NamedKey{"K_LBRACKET", 0x1a},  NamedKey{"K_RBRACKET", 0x1b},
    NamedKey{"K_APOSTROPHE", 0x28}, NamedKey{"K_SEMICOLON", 0x27}, NamedKey{"K_LALT", 0x38},
    NamedKey{"K_RALT", 0xb8},
};

constexpr std::array<std::uint8_t, 26> letter_codes{0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17,
                                                    0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13,
                                                    0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
// The unshifted and shifted characters of each top-row key, starting at key code 2.
constexpr std::string_view top_row = "1!2@3#4$5%6^7&8*9(0)-_=+";

// Resolutions by the index that the Collector's Edition stores. Its options screen offers neither index 1 nor 4.
constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 8> collectors_screens{
    {{800, 600}, {640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1280, 1024}, {1600, 1200}, {2048, 1536}}};

std::vector<std::string> words_of(std::string_view line) {
    constexpr std::string_view between = " \t\"";
    std::vector<std::string> words;
    for (std::size_t at = line.find_first_not_of(between); at != std::string_view::npos;) {
        const auto end = std::min(line.find_first_of(between, at), line.size());
        words.emplace_back(line.substr(at, end - at));
        at = line.find_first_not_of(between, end);
    }
    return words;
}

std::string replace_extension(std::string name) {
    const auto dot = name.rfind('.');
    const auto slash = name.rfind('/');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
        name.erase(dot);
    }
    return name + ".kbd";
}

} // namespace

GameOptions GameOptions::shipped_with(bool is_steam_version) {
    GameOptions options;
    if (is_steam_version) {
        options.target_cone = true;
        options.mouse_y_sensitivity = 50;
        options.music_volume = 50;
    }
    return options;
}

GameOptions GameOptions::parse(std::span<const std::byte> file) {
    if (file.size() != collectors_size && file.size() != steam_size) {
        throw FormatError("options: neither the 84 bytes of gameopt.dat nor the 100 of config.dat");
    }
    ByteReader reader(file);
    const auto number = [&] { return reader.read<std::uint32_t>(); };
    const auto flag = [&] { return number() != 0; };
    const bool steam = file.size() == steam_size;

    GameOptions options;
    options.monster_difficulty = number();
    options.random_encounters = number();
    options.target_cone = flag();
    (steam ? options.toon_shader : options.compass) = flag();
    options.mouse_x_sensitivity = number();
    options.mouse_y_sensitivity = number();
    options.mouse_x_inverted = flag();
    options.mouse_y_inverted = flag();
    options.mouse_y_locked = flag();
    options.camera_smoothing = number();
    if (steam) {
        options.width = number();
        options.height = number();
        options.refresh_rate = number();
        options.point_and_click = flag();
        options.shield_block = flag();
        options.gamma = number();
        options.shadows = flag();
        options.auto_swap_weapon = flag();
    } else {
        const auto screen = number();
        std::tie(options.width, options.height) = collectors_screens[screen < collectors_screens.size() ? screen : 0];
        options.gamma = number();
        options.shadows = flag();
        number();
    }
    options.view_distance = number();
    options.tree_and_grass_detail = number();
    options.master_volume = number();
    options.music_volume = number();
    options.speech_volume = number();
    options.sound_volume = number();
    options.ambient_volume = number();
    return options;
}

std::optional<std::uint8_t> key_code(std::string_view name) {
    if (name.size() == 1) {
        const char c = name[0];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            return letter_codes[static_cast<std::size_t>((c | 0x20) - 'a')];
        }
        if (const auto at = top_row.find(c); at != std::string_view::npos) {
            return static_cast<std::uint8_t>(2 + at / 2);
        }
    }
    const auto key = std::find_if(named_keys.begin(), named_keys.end(), [&](const NamedKey& k) { return k.name == name; });
    return key != named_keys.end() ? std::optional(key->code) : std::nullopt;
}

KeyScript KeyScript::parse(std::span<const std::byte> file) {
    std::string_view text(reinterpret_cast<const char*>(file.data()), file.size());
    KeyScript script;
    const auto bound = [&](std::uint8_t key) {
        return std::find_if(script.bindings.begin(), script.bindings.end(),
                            [key](const Binding& binding) { return binding.key == key; });
    };
    while (!text.empty()) {
        const auto line_end = std::min(text.find('\n'), text.size());
        const auto line = text.substr(0, std::min(text.find('#'), line_end));
        text.remove_prefix(std::min(line_end + 1, text.size()));

        auto words = words_of(line.substr(0, line.find('\r')));
        if (words.empty()) {
            continue;
        }
        const auto key = words.size() > 1 ? key_code(words[1]) : std::nullopt;
        if (words[0] == "bind") {
            if (key && words.size() > 2) {
                std::string command = words[2];
                for (std::size_t i = 3; i < words.size(); ++i) {
                    command += ' ' + words[i];
                }
                if (const auto old = bound(*key); old != script.bindings.end()) {
                    old->command = std::move(command);
                } else {
                    script.bindings.push_back({*key, words[1], std::move(command)});
                }
            }
        } else if (words[0] == "unbind") {
            if (key && bound(*key) != script.bindings.end()) {
                script.bindings.erase(bound(*key));
            }
        } else if (words[0] == "unbindall") {
            script.bindings.clear();
        } else if (words[0] == "exec") {
            if (words.size() > 1) {
                script.executes.push_back(replace_extension(words[1]));
            }
        } else {
            script.others.push_back(std::move(words));
        }
    }
    return script;
}

} // namespace odl::formats
