#pragma once

#include "engine/data/settings.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// What the pages of the keys of both versions list and take: docs/systems/ui/options.md#the-keys.

struct KeyCommand {
    // The number of its label in D6STRING.DAT. 0 for an action that has no command in the game, and then `own_label`
    // is the label.
    std::uint32_t label = 0;
    std::string own_label{};
    // One of `Settings::actions`. Empty for a command that does nothing in this engine.
    std::string action{};
};

// In the order of the page: the commands of the game, and then the actions that it has no command for. The Collector's
// Edition has room for only some of those.
std::vector<KeyCommand> key_commands(bool steam_version);

// The keys that the game comes with, for `Settings::keys`.
decltype(odl::data::Settings::keys) default_keys(bool steam_version);

// The name that a page shows for a key of `Settings::keys`, short enough for its field.
std::string short_key_name(std::string_view key);

// Whether the page takes the key for a command. Backspace is not among them, as it closes the box that asks.
bool can_be_bound(SDL_Scancode key, bool steam_version);
