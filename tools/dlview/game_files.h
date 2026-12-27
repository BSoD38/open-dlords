#pragma once

#include "engine/formats/data_tables.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/image.h"
#include "engine/formats/npc_pak.h"
#include "engine/level/character_script.h"
#include "engine/level/creatures.h"
#include "engine/level/scene_events.h"
#include "engine/level/water.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Which release an install is of, by the name of its executable.
bool is_steam_release(const std::filesystem::path& game_dir);

// A file in a folder of the install, both named without regard to case.
std::optional<std::filesystem::path> find_in(const std::filesystem::path& game_dir, std::string_view folder,
                                             std::string_view name);
// Throws where the install has no such file.
std::vector<std::byte> read_in(const std::filesystem::path& game_dir, std::string_view folder, std::string_view name);

// The frames of an .al4 or .al8 file.
std::vector<odl::formats::Image> frames_of(std::span<const std::byte> file);

// The scene logic of a segment, and the scripts that it calls.
struct SceneLogic {
    odl::level::SceneTables tables;
    odl::formats::EventScripts scripts;
};
// None, with a word on why, when a file of it cannot be read.
std::optional<SceneLogic> scene_logic(const std::filesystem::path& game_dir, std::size_t segment);

// The script of a creature that acts. None, with a word on why, when it cannot be read, and none
// for a creature or a game without one.
std::optional<odl::level::CharacterScript> script_of(const odl::level::Creature& creature,
                                                     const odl::formats::MonsterRecord& kind,
                                                     const std::optional<odl::formats::NpcPak>& scripts);

// Water that reflects the environment map of that name, or the one the game starts with where
// the name is empty. None, with a word on why, when a texture cannot be read.
std::optional<odl::level::WaterTextures> water_textures(const std::filesystem::path& game_dir,
                                                        const std::string& reflection);
