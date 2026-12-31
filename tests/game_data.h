#pragma once

// What the tests of the user's own installs share. Those tests do nothing when the variables are unset.

#include "installs.h"

#include "engine/data/model_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/scene_tables.h"
#include "engine/importer/import.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/simulation/scene_events.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

inline std::string lower(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

inline bool is_steam_edition(const std::filesystem::path& install) {
    return lower(odl::importer::find_game_executable(install).filename().string()) == "dlsteamedition.exe";
}

inline std::vector<std::filesystem::path> files_matching(const std::filesystem::path& root, const std::string& pattern) {
    const std::regex regex(pattern, std::regex::icase);
    std::vector<std::filesystem::path> matches;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && std::regex_match(entry.path().filename().string(), regex)) {
            matches.push_back(entry.path());
        }
    }
    return matches;
}

inline std::filesystem::path game_file(const std::filesystem::path& root, const std::string& pattern) {
    const auto matches = files_matching(root, pattern);
    REQUIRE_MESSAGE(!matches.empty(), root.string() << " has no file matching " << pattern);
    return matches.front();
}

inline odl::formats::RecordTable load_table(const std::filesystem::path& root, const std::string& pattern,
                                            std::size_t record_size) {
    return odl::formats::RecordTable::parse(odl::formats::read_file(game_file(root, pattern)), record_size);
}

inline std::vector<std::byte> read_companion(const std::filesystem::path& bsp, const std::string& extension) {
    const auto path = odl::formats::find_file_ignoring_case(bsp.parent_path(), bsp.stem().string() + "." + extension);
    REQUIRE_MESSAGE(path.has_value(), bsp.string() << " has no ." << extension << " file");
    return odl::formats::read_file(*path);
}

using SceneSlot = odl::simulation::SceneTables;

inline SceneSlot load_scene_slot(const std::filesystem::path& directory, int slot) {
    const auto load = [&](const char* kind) {
        const auto number = std::to_string(slot);
        const auto name = std::string("D6") + kind + (slot < 10 ? "0" : "") + number + ".DAT";
        const auto path = odl::formats::find_file_ignoring_case(directory, name);
        REQUIRE_MESSAGE(path.has_value(), directory.string() << " has no " << name);
        return odl::formats::read_file(*path);
    };
    return {odl::formats::SceneBounds::parse(load("BOUN")), odl::formats::SceneSpecials::parse(load("SPEC")),
            odl::formats::SceneSwitches::parse(load("SWIT")), odl::formats::SceneTraps::parse(load("TRAP")),
            odl::formats::SceneTriggers::parse(load("TRIG"))};
}

// Reads the Granny files of a game folder by the file names as the game's tables spell them.
inline odl::model::AnimationSet::SceneSource scenes_of(const std::filesystem::path& folder) {
    return [folder](std::string_view name) -> std::optional<odl::formats::Gr2Scene> {
        const auto file = odl::formats::find_file_ignoring_case(folder, odl::data::ModelTable::opened_file(name));
        return file ? std::optional(odl::formats::Gr2Scene::parse(odl::formats::read_file(*file))) : std::nullopt;
    };
}

// The model of a Granny file without its textures, which take as long to decompress as all the rest.
inline odl::model::Drawable untextured_drawable(const std::filesystem::path& file) {
    auto scene = odl::formats::Gr2Scene::parse(odl::formats::read_file(file));
    scene.textures.clear();
    return odl::model::Drawable::build(scene, {}, nullptr);
}

// Model `number` of the table as a new prop shows it, without textures.
inline odl::model::Drawable prop_drawable(const std::filesystem::path& folder, const odl::data::ModelTable& models,
                                          std::size_t number) {
    const auto file =
        odl::formats::find_file_ignoring_case(folder, odl::data::ModelTable::opened_file(models.models[number].file));
    REQUIRE(file);
    auto drawable = untextured_drawable(*file);
    odl::model::bind_starting_animation(drawable, models.models[number], scenes_of(folder));
    return drawable;
}
