#include "game_files.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/io.h"
#include "engine/formats/npc_script.h"
#include "engine/level/actor.h"

#include <exception>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace odl;

bool is_steam_release(const fs::path& game_dir) {
    return formats::find_file_ignoring_case(game_dir, "DLSteamEdition.exe").has_value();
}

std::optional<fs::path> find_in(const fs::path& game_dir, std::string_view folder, std::string_view name) {
    const auto found = formats::find_file_ignoring_case(game_dir, folder);
    return found ? formats::find_file_ignoring_case(*found, name) : std::nullopt;
}

std::vector<std::byte> read_in(const fs::path& game_dir, std::string_view folder, std::string_view name) {
    const auto path = find_in(game_dir, folder, name);
    if (!path) {
        throw std::runtime_error("no " + std::string(folder) + "/" + std::string(name) + " in " +
                                 formats::text_of(game_dir));
    }
    return formats::read_file(*path);
}

std::vector<formats::Image> frames_of(std::span<const std::byte> file) {
    const auto texture = formats::AlTexture::parse(file);
    std::vector<formats::Image> frames;
    for (std::size_t frame = 0; frame < texture.frames.size(); ++frame) {
        frames.push_back(texture.frame_as_image(frame));
    }
    return frames;
}

std::optional<SceneLogic> scene_logic(const fs::path& game_dir, std::size_t segment) {
    const auto read = [&](const std::string& name) {
        const auto path = formats::find_file_ignoring_case(game_dir, name);
        if (!path) {
            throw std::runtime_error("no " + name + " in " + formats::text_of(game_dir));
        }
        return formats::read_file(*path);
    };
    const auto table = [&](const std::string& kind) {
        const auto number = std::to_string(segment);
        return read("D6" + kind + (segment < 10 ? "0" : "") + number + ".DAT");
    };
    try {
        return SceneLogic{{formats::SceneBounds::parse(table("BOUN")), formats::SceneSpecials::parse(table("SPEC")),
                           formats::SceneSwitches::parse(table("SWIT")), formats::SceneTraps::parse(table("TRAP")),
                           formats::SceneTriggers::parse(table("TRIG"))},
                          formats::EventScripts::parse(read("EVENTS.DCL"), read("EVENTS.COD"))};
    } catch (const std::exception& error) {
        std::cerr << "dlview: nothing happens in segment " << segment << ", " << error.what() << '\n';
        return std::nullopt;
    }
}

std::optional<level::CharacterScript> script_of(const level::Creature& creature, const formats::MonsterRecord& kind,
                                                const std::optional<formats::NpcPak>& scripts) {
    if (!level::acts(creature) || kind.npc == 0 || !scripts) {
        return std::nullopt;
    }
    try {
        return level::CharacterScript(formats::disassemble_npc_script(scripts->bytecode(kind.npc)),
                                      static_cast<std::int32_t>(creature.instance), kind.npc);
    } catch (const std::exception& error) {
        std::cerr << "dlview: the script of monster " << creature.kind << ": " << error.what() << '\n';
        return std::nullopt;
    }
}

std::optional<level::WaterTextures> water_textures(const fs::path& game_dir, const std::string& reflection) {
    try {
        const auto image = [&](std::string_view name) { return read_in(game_dir, "waterart", name); };
        return level::WaterTextures{
            formats::read_bmp_with_alpha(image(reflection.empty() ? "skywrapE.bmp" : reflection)),
            level::WaveBumpMap::from_heights(formats::read_indexed_bmp(image("WaterbumpB01.bmp")))};
    } catch (const std::exception& error) {
        std::cerr << "dlview: no water, " << error.what() << '\n';
        return std::nullopt;
    }
}
