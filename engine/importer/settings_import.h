#pragma once

#include "engine/data/settings.h"
#include "engine/formats/configuration.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace odl::importer {

// The engine action that matches a command of the game's console, if any. The two releases name their
// commands differently, and some names have a different meaning in each.
std::optional<std::string_view> action_of(std::string_view command, bool steam);
// The SDL name of the key with a DirectInput code. Mouse buttons have none.
std::optional<std::string_view> sdl_key_name(std::uint8_t key);

// Sets the key bindings in `settings` to the keys that the script binds to commands with an engine action.
// An action that the script gives no key keeps its current keys.
void take_keys(data::Settings& settings, const formats::KeyScript& script, bool steam);

// Reads the settings from the game's own files: gameopt.dat or config.dat for the options, default.kbd for
// the keys. A missing file changes nothing.
data::Settings import_settings(const std::filesystem::path& game_dir, bool steam);

// Reads the player's settings from `file`. A missing file is first moved there from `import_dir`, or else made of the
// game's own files.
data::Settings settings_in(const std::filesystem::path& file, const std::filesystem::path& import_dir,
                           const std::filesystem::path& game_dir, bool steam);

} // namespace odl::importer
