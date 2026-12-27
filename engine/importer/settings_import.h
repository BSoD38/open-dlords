#pragma once

#include "engine/data/settings.h"
#include "engine/formats/configuration.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace odl::importer {

// The action of the engine that a command of the game's console stands for, if it has one. The
// two releases name their commands differently, and some names mean another thing in each.
std::optional<std::string_view> action_of(std::string_view command, bool steam);
// SDL's name of the key with that DirectInput code. The buttons of the mouse have none.
std::optional<std::string_view> sdl_key_name(std::uint8_t key);

// The engine's settings with the keys that the script binds to commands it has an action for. An
// action that the script gives no key keeps the engine's.
void take_keys(data::Settings& settings, const formats::KeyScript& script, bool steam);

// The settings as the game's own files give them: gameopt.dat or config.dat for the options,
// default.kbd for the keys. A file that is not there changes nothing.
data::Settings import_settings(const std::filesystem::path& game_dir, bool steam);

} // namespace odl::importer
