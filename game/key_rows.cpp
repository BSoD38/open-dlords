#include "key_rows.h"

#include "engine/data/character.h"

#include <algorithm>
#include <array>
#include <cstddef>

using namespace odl;

namespace {

struct ShortName {
    SDL_Scancode key;
    std::string_view name;
};

// 1.5C `00601e88`, Steam `007528b0`.
constexpr std::array short_names{
    ShortName{SDL_SCANCODE_TAB, "TAB"},          ShortName{SDL_SCANCODE_LSHIFT, "LSHIFT"},
    ShortName{SDL_SCANCODE_RSHIFT, "RSHIFT"},    ShortName{SDL_SCANCODE_RETURN, "RETURN"},
    ShortName{SDL_SCANCODE_KP_ENTER, "ENTER"},   ShortName{SDL_SCANCODE_SPACE, "SPACE"},
    ShortName{SDL_SCANCODE_PAGEUP, "PGUP"},      ShortName{SDL_SCANCODE_PAGEDOWN, "PGDN"},
    ShortName{SDL_SCANCODE_END, "END"},          ShortName{SDL_SCANCODE_HOME, "HOME"},
    ShortName{SDL_SCANCODE_LEFT, "LEFT"},        ShortName{SDL_SCANCODE_UP, "UP"},
    ShortName{SDL_SCANCODE_RIGHT, "RIGHT"},      ShortName{SDL_SCANCODE_DOWN, "DOWN"},
    ShortName{SDL_SCANCODE_INSERT, "INS"},       ShortName{SDL_SCANCODE_DELETE, "DEL"},
    ShortName{SDL_SCANCODE_KP_0, "PAD_0"},       ShortName{SDL_SCANCODE_KP_1, "PAD_1"},
    ShortName{SDL_SCANCODE_KP_2, "PAD_2"},       ShortName{SDL_SCANCODE_KP_3, "PAD_3"},
    ShortName{SDL_SCANCODE_KP_4, "PAD_4"},       ShortName{SDL_SCANCODE_KP_5, "PAD_5"},
    ShortName{SDL_SCANCODE_KP_6, "PAD_6"},       ShortName{SDL_SCANCODE_KP_7, "PAD_7"},
    ShortName{SDL_SCANCODE_KP_8, "PAD_8"},       ShortName{SDL_SCANCODE_KP_9, "PAD_9"},
    ShortName{SDL_SCANCODE_KP_MINUS, "PAD_SUB"}, ShortName{SDL_SCANCODE_KP_PLUS, "PAD_ADD"},
    ShortName{SDL_SCANCODE_KP_MULTIPLY, "PAD_MUL"}, ShortName{SDL_SCANCODE_KP_PERIOD, "PAD_DEC"},
    ShortName{SDL_SCANCODE_KP_DIVIDE, "PAD_DIV"}, ShortName{SDL_SCANCODE_RCTRL, "RCTRL"},
    ShortName{SDL_SCANCODE_LCTRL, "LCTRL"},      ShortName{SDL_SCANCODE_GRAVE, "~"},
    ShortName{SDL_SCANCODE_ESCAPE, "ESC"},       ShortName{SDL_SCANCODE_COMMA, "COMMA"},
    ShortName{SDL_SCANCODE_PERIOD, "PERIOD"},    ShortName{SDL_SCANCODE_SEMICOLON, "COLON"},
    ShortName{SDL_SCANCODE_LALT, "L-ALT"},       ShortName{SDL_SCANCODE_RALT, "R-ALT"},
    ShortName{SDL_SCANCODE_APOSTROPHE, "QUOTE"}, ShortName{SDL_SCANCODE_CAPSLOCK, "CAPS"},
};

const ShortName* find_short_name(SDL_Scancode key) {
    const auto found = std::ranges::find(short_names, key, &ShortName::key);
    return found != short_names.end() ? &*found : nullptr;
}

// 1.5C `00602558`.
std::vector<KeyCommand> collectors_commands() {
    std::vector<KeyCommand> commands;
    for (const auto* action :
         {"forward", "back", "right", "left", "turn_right", "turn_left", "look_up", "look_down", "jump", "attack",
          "block", "use", "inventory", "character", "quest_log", "swap_weapon", "ready_spell",
          "", // REVIVE
          "", // CHAT
          "menu", "help",
          "", // AUTOMAP TOGGLE
          "mouse_page", "camera", "camera_nearer", "camera_farther",
          "", // CENTER VIEW
          "mouse_y_lock",
          "", // VIEW DISTANCE IN
          ""}) {
        commands.push_back({.label = 4200 + static_cast<std::uint32_t>(commands.size()), .action = action});
    }
    commands.push_back({.own_label = "CAST AGAIN", .action = "cast"});
    commands.push_back({.own_label = "QUICK SAVE", .action = "quick_save"});
    return commands;
}

// Steam `00752e50`.
std::vector<KeyCommand> steam_commands() {
    std::vector<KeyCommand> commands{
        {.label = 4200, .action = "forward"},
        {.label = 4201, .action = "back"},
        {.label = 4202, .action = "right"},
        {.label = 4203, .action = "left"},
        {.label = 4206, .action = "look_up"},
        {.label = 4207, .action = "look_down"},
        {.label = 4208, .action = "jump"},
        {.label = 4216}, // POINT&CLICK MODE TOGGLE
        {.label = 4209, .action = "attack"},
        {.label = 4210}, // SHIELD BLOCK MODE
        {.label = 4211}, // RUNLOCK TOGGLE
        {.label = 4212, .action = "use"},
        {.label = 4213, .action = "cycle_target"},
        {.label = 4215}, // REVIVE
        {.label = 4217, .action = "character"},
        {.label = 4214, .action = "spellbook"},
        {.label = 4218, .action = "classes_and_skills"},
        {.label = 4219, .action = "quest_log"},
        {.label = 4223}, // AUTOMAP ON/OFF
        {.label = 4220, .action = "menu"},
        {.label = 4221, .action = "inventory"},
        {.label = 4226}, // CHAT
        {.label = 4222, .action = "swap_weapon"},
        {.label = 4232}, // CENTER VIEW
        {.label = 4224}, // MAP ZOOM IN
        {.label = 4225}, // MAP ZOOM OUT
        {.label = 4227, .action = "camera_nearer"},
        {.label = 4228, .action = "camera_farther"},
        {.label = 4229}, // VIEW DISTANCE IN
        {.label = 4230}, // VIEW DISTANCE OUT
        {.own_label = "CAST AGAIN", .action = "cast"},
        {.own_label = "QUICK SAVE", .action = "quick_save"},
        {.own_label = "QUICK LOAD", .action = "quick_load"},
        // The game has these two labels and does not use them.
        {.label = 4204, .action = "turn_right"},
        {.label = 4205, .action = "turn_left"},
        {.own_label = "BLOCK", .action = "block"},
        {.own_label = "CAMERA CONTROL", .action = "camera"},
    };
    for (std::size_t slot = 0; slot < data::Character::quick_slot_count; ++slot) {
        commands.push_back({.own_label = "QUICK SLOT " + std::to_string(slot + 1),
                            .action = data::Settings::quick_slot_action(slot)});
    }
    return commands;
}

} // namespace

std::vector<KeyCommand> key_commands(bool steam_version) {
    return steam_version ? steam_commands() : collectors_commands();
}

decltype(data::Settings::keys) default_keys(bool steam_version) {
    auto keys = data::Settings().keys;
    keys[steam_version ? "use" : "inventory"] = {"E"};
    return keys;
}

std::string short_key_name(std::string_view key) {
    std::string name(key);
    const auto* short_name = find_short_name(SDL_GetScancodeFromName(name.c_str()));
    return short_name != nullptr ? std::string(short_name->name) : name;
}

bool can_be_bound(SDL_Scancode key, bool steam_version) {
    if (key == SDL_SCANCODE_CAPSLOCK) {
        return steam_version;
    }
    const auto is_from = [&](SDL_Scancode first, SDL_Scancode last) { return key >= first && key <= last; };
    return find_short_name(key) != nullptr || is_from(SDL_SCANCODE_A, SDL_SCANCODE_0) ||
           is_from(SDL_SCANCODE_MINUS, SDL_SCANCODE_BACKSLASH) || key == SDL_SCANCODE_SLASH ||
           is_from(SDL_SCANCODE_F1, SDL_SCANCODE_F12);
}
