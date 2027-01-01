#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::formats {

// gameopt.dat of the Collector's Edition and config.dat of the Steam release: what the player set on the options
// screen. A slider goes from 0 to 100. docs/formats/configuration.md says what the game does with each setting. A
// setting that a release does not store keeps its default value.
struct GameOptions {
    static constexpr std::size_t collectors_size = 84;
    static constexpr std::size_t steam_size = 100;

    // 0 easy, 1 normal, 2 hard, and 3 for the Steam release's hardest.
    std::uint32_t monster_difficulty = 1;
    // 0 fewer, 1 normal, 2 more.
    std::uint32_t random_encounters = 1;
    bool target_cone = false;
    bool compass = true;
    bool toon_shader = false;
    std::uint32_t mouse_x_sensitivity = 50;
    std::uint32_t mouse_y_sensitivity = 25;
    bool mouse_x_inverted = false;
    bool mouse_y_inverted = false;
    bool mouse_y_locked = false;
    std::uint32_t camera_smoothing = 50;
    std::uint32_t width = 800;
    std::uint32_t height = 600;
    std::uint32_t refresh_rate = 60;
    std::uint32_t gamma = 25;
    bool shadows = true;
    std::uint32_t view_distance = 50;
    std::uint32_t tree_and_grass_detail = 100;
    std::uint32_t master_volume = 100;
    std::uint32_t music_volume = 75;
    std::uint32_t speech_volume = 100;
    std::uint32_t sound_volume = 100;
    std::uint32_t ambient_volume = 100;
    bool point_and_click = false;
    bool shield_block = true;
    bool auto_swap_weapon = false;

    // What the version ships with, without the size of the screen.
    static GameOptions shipped_with(bool is_steam_version);
    // The file size identifies the release.
    static GameOptions parse(std::span<const std::byte> file);
    bool operator==(const GameOptions&) const = default;
};

// The DirectInput code of a key, from its name in the game's console: a letter, a digit or a K_ name. Several names
// can refer to one key.
std::optional<std::uint8_t> key_code(std::string_view name);
// MOUSE1 to MOUSE3 are bound like keys.
constexpr std::uint8_t first_mouse_button_code = 0xf0;

// A .kbd file, run as the game's console runs it with `exec`.
struct KeyScript {
    struct Binding {
        std::uint8_t key = 0;
        std::string key_name;
        std::string command;
        bool operator==(const Binding&) const = default;
    };
    // The bindings left after running its `bind`, `unbind` and `unbindall` lines, one command per key.
    std::vector<Binding> bindings;
    // The files named by its `exec` lines, with the .kbd extension that the game gives them.
    std::vector<std::string> executes;
    // Its other lines, split into words.
    std::vector<std::vector<std::string>> others;

    static KeyScript parse(std::span<const std::byte> file);
};

} // namespace odl::formats
