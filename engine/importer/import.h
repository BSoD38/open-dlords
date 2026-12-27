#pragma once

#include <filesystem>
#include <span>
#include <string_view>

namespace odl::importer {

std::filesystem::path find_game_executable(const std::filesystem::path& game_dir);

// Writes the data the game keeps inside its executable into `output_dir`, in the engine's
// own formats. Nothing else in the engine reads the executable. Where `output_dir` has no
// settings yet, it writes those too, made of the game's options and keys.
void import_game(const std::filesystem::path& game_dir, const std::filesystem::path& output_dir);

// The names of the files that import_game() writes.
std::span<const std::string_view> imported_files();

// False only when `output_dir` holds an import of this executable in the current formats.
bool import_needed(const std::filesystem::path& game_dir, const std::filesystem::path& output_dir);

} // namespace odl::importer
