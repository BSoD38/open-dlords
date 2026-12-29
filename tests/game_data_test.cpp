#include "engine/assets/effect_textures.h"
#include "engine/assets/frequent_models.h"
#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/overworld.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/tables.h"
#include "engine/assets/textures.h"
#include "engine/data/action_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/effect_table.h"
#include "engine/data/encounter_table.h"
#include "engine/data/character_rules.h"
#include "engine/data/scene_rules.h"
#include "engine/data/spell_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/settings.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/effects/effect_system.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/code_file.h"
#include "engine/formats/configuration.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/font.h"
#include "engine/formats/gr2.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/mip_levels.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/npc_script.h"
#include "engine/formats/image.h"
#include "engine/formats/rgb565.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/string_table.h"
#include "engine/formats/terrain_files.h"
#include "engine/formats/text_pak.h"
#include "engine/importer/import.h"
#include "engine/importer/settings_import.h"
#include "engine/rules/creature_moves.h"
#include "engine/rules/fight.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/actor.h"
#include "engine/simulation/character_script.h"
#include "engine/simulation/creature_animation.h"
#include "engine/level/creatures.h"
#include "engine/level/doors.h"
#include "engine/level/floor.h"
#include "engine/level/fog.h"
#include "engine/level/gear.h"
#include "engine/level/items.h"
#include "engine/level/level_mesh.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"
#include "engine/simulation/prop_animation.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/party_movement.h"
#include "engine/level/props.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/simulation.h"
#include "engine/simulation/walking.h"
#include "engine/level/water.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/model/world_transform.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/scenery.h"

#include "installs.h"
#include "temporary_directory.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

std::string lower(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

bool is_steam_edition(const fs::path& install) {
    return lower(odl::importer::find_game_executable(install).filename().string()) == "dlsteamedition.exe";
}

std::vector<fs::path> files_matching(const fs::path& root, const std::string& pattern) {
    const std::regex regex(pattern, std::regex::icase);
    std::vector<fs::path> matches;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && std::regex_match(entry.path().filename().string(), regex)) {
            matches.push_back(entry.path());
        }
    }
    return matches;
}

template <typename Check>
void for_each_game_file(const std::string& pattern, std::size_t minimum_per_install, Check check) {
    for (const auto& root : install_dirs()) {
        const auto files = files_matching(root, pattern);
        CHECK_MESSAGE(files.size() >= minimum_per_install, root.string() << " has too few files matching " << pattern);
        for (const auto& path : files) {
            CAPTURE(path.string());
            const auto data = read_file(path);
            check(data);
        }
    }
}

fs::path game_file(const fs::path& root, const std::string& pattern) {
    const auto matches = files_matching(root, pattern);
    REQUIRE_MESSAGE(!matches.empty(), root.string() << " has no file matching " << pattern);
    return matches.front();
}

RecordTable load_table(const fs::path& root, const std::string& pattern, std::size_t record_size) {
    return RecordTable::parse(read_file(game_file(root, pattern)), record_size);
}

std::vector<std::byte> read_companion(const fs::path& bsp, const std::string& extension) {
    const auto path = find_file_ignoring_case(bsp.parent_path(), bsp.stem().string() + "." + extension);
    REQUIRE_MESSAGE(path.has_value(), bsp.string() << " has no ." << extension << " file");
    return read_file(*path);
}

bool faces_use_existing_textures(const LevelBsp& bsp, const LevelTextures& textures) {
    constexpr std::uint32_t flags_in_use = 0x1000 | 0x8000 | 0x20000;
    bool valid = true;
    for (const auto& info : bsp.texture_infos) {
        valid &= info.flags == 0;
        if (info.has_texture()) {
            valid &= info.texture_index() < textures.textures.size() && (info.texture_flags() & ~flags_in_use) == 0;
        } else {
            valid &= info.texture == -1;
        }
    }
    return valid;
}

// The lightmap rectangle the level compiler lays over a face: a grid of 64 units on two
// coordinate axes, one sample wider than the face on every side.
LevelLightmaps::FaceLightmap compiled_lightmap(const LevelBsp& bsp, const LevelBsp::Face& face) {
    const auto axes = lightmap_axes(bsp.planes[face.plane]);
    const auto corners = bsp.face_vertices(face);
    const auto span_along = [&](int axis) {
        float low = INFINITY;
        float high = -INFINITY;
        for (const auto& corner : corners) {
            const float value = axis == 0 ? corner.x : axis == 1 ? corner.y : corner.z;
            low = std::min(low, value);
            high = std::max(high, value);
        }
        const auto first = static_cast<std::int32_t>(std::floor(low / 64)) * 64 - 64;
        const auto last = static_cast<std::int32_t>(std::ceil(high / 64)) * 64 + 64;
        return std::pair{first, (last - first) / 64 + 1};
    };
    LevelLightmaps::FaceLightmap lightmap;
    std::tie(lightmap.s_min, lightmap.width) = span_along(axes.s);
    std::tie(lightmap.t_min, lightmap.height) = span_along(axes.t);
    return lightmap;
}

struct LightmapTally {
    std::size_t lit = 0;
    std::size_t as_compiled = 0;
};

LightmapTally tally_lightmaps(const LevelBsp& bsp, const LevelLightmaps& lightmaps) {
    LightmapTally tally;
    for (std::size_t i = 0; i < bsp.faces.size(); ++i) {
        const auto& stored = lightmaps.faces[i];
        if (!stored.lit()) {
            continue;
        }
        ++tally.lit;
        const auto expected = compiled_lightmap(bsp, bsp.faces[i]);
        tally.as_compiled += stored.s_min == expected.s_min && stored.t_min == expected.t_min && stored.width == expected.width &&
                             stored.height == expected.height;
    }
    return tally;
}

struct LightTally {
    std::size_t lit = 0;
    std::size_t found_in_the_lightmap = 0;
    std::size_t with_a_sample_to_spare = 0;
};

// Looks for the samples of every wall in the mesh's lightmap, at the lightmap coordinates of its
// vertices. The mesh has the walls of each model by texture, in the order of the level's faces.
LightTally tally_light(const LevelBsp& bsp, const LevelLightmaps& lightmaps, const odl::level::LevelMesh& mesh) {
    constexpr float close = 0.01F;
    LightTally tally;
    std::size_t vertex = 0;
    for (const auto& model : bsp.models) {
        std::map<std::uint32_t, std::vector<std::size_t>> by_texture;
        for (std::size_t i = 0; i < model.face_count; ++i) {
            const auto& info = bsp.texture_infos[bsp.faces[model.first_face + i].texture_info];
            if (info.has_texture() && (info.texture_flags() & odl::level::liquid_flags) == 0) {
                by_texture[static_cast<std::uint32_t>(info.texture_index())].push_back(model.first_face + i);
            }
        }
        for (const auto& [texture, faces] : by_texture) {
            for (const auto index : faces) {
                const auto& face = bsp.faces[index];
                const auto& stored = lightmaps.faces[index];
                const auto first = vertex;
                vertex += face.edge_count;
                if (!stored.lit()) {
                    continue;
                }
                ++tally.lit;
                const auto axes = lightmap_axes(bsp.planes[face.plane]);
                const std::array<float, 2> size{static_cast<float>(stored.width), static_cast<float>(stored.height)};
                const auto among_its_samples = [&](const Vec3& corner) {
                    const auto along = [&](int axis) {
                        return axis == 0 ? corner.x : axis == 1 ? corner.y : corner.z;
                    };
                    return std::array{(along(axes.s) - static_cast<float>(stored.s_min)) / 64,
                                      (along(axes.t) - static_cast<float>(stored.t_min)) / 64};
                };
                const auto start = among_its_samples(mesh.vertices[first].position);
                const auto& first_laid = mesh.vertices[first].lightmap_coordinates;
                const std::array<float, 2> patch{std::round(first_laid[0] - start[0]),
                                                 std::round(first_laid[1] - start[1])};
                bool found = patch[0] >= 0 && patch[1] >= 0 &&
                             patch[0] + size[0] <= static_cast<float>(mesh.lightmap.width) &&
                             patch[1] + size[1] <= static_cast<float>(mesh.lightmap.height);
                bool spare = true;
                for (std::size_t corner = first; corner < vertex; ++corner) {
                    const auto at = among_its_samples(mesh.vertices[corner].position);
                    const auto& laid = mesh.vertices[corner].lightmap_coordinates;
                    for (std::size_t axis = 0; axis < 2; ++axis) {
                        found &= std::abs(laid[axis] - patch[axis] - at[axis]) < close;
                        spare &= at[axis] >= 1 - close && at[axis] <= size[axis] - 2 + close;
                    }
                }
                const auto samples = lightmaps.samples_of(stored);
                const auto width = static_cast<std::size_t>(stored.width);
                for (std::size_t sample = 0; found && sample < samples.size(); ++sample) {
                    const auto x = static_cast<std::size_t>(patch[0]) + sample % width;
                    const auto y = static_cast<std::size_t>(patch[1]) + sample / width;
                    const auto colour = rgb565_to_rgb888(odl::level::brightened(samples[sample]));
                    const auto* texel = &mesh.lightmap.rgba[(y * mesh.lightmap.width + x) * 4];
                    found = std::to_integer<std::uint8_t>(texel[0]) == colour[0] &&
                            std::to_integer<std::uint8_t>(texel[1]) == colour[1] &&
                            std::to_integer<std::uint8_t>(texel[2]) == colour[2];
                }
                tally.found_in_the_lightmap += found;
                tally.with_a_sample_to_spare += spare;
            }
        }
    }
    return tally;
}

bool doors_own_the_models_after_the_first(const LevelBsp& bsp) {
    std::size_t doors = 0;
    bool valid = !bsp.models.empty() && bsp.models.front().kind == LevelBsp::Model::World && !bsp.entities.empty() &&
                 bsp.entities.front().find("classname") == "worldspawn";
    for (const auto& entity : bsp.entities) {
        if (entity.find("classname") != "func_door") {
            continue;
        }
        ++doors;
        const auto model = entity.find("model");
        const auto kind = entity.find("d6type");
        if (!model || !kind || model->size() < 2 || model->front() != '*') {
            return false;
        }
        const auto index = static_cast<std::size_t>(std::stoul(std::string(model->substr(1))));
        valid &= index >= 1 && index < bsp.models.size() && bsp.models[index].kind == std::stoul(std::string(*kind)) &&
                 (bsp.models[index].kind == LevelBsp::Model::SlidingDoor || bsp.models[index].kind == LevelBsp::Model::RotatingDoor);
    }
    return valid && doors + 1 == bsp.models.size();
}

bool inside_world_model(const LevelBsp& bsp, const Vec3& point) {
    const auto& world = bsp.models.front();
    return point.x >= world.mins.x && point.x <= world.maxs.x && point.y >= world.mins.y && point.y <= world.maxs.y &&
           point.z >= world.mins.z && point.z <= world.maxs.z;
}

bool leaves_see_themselves(const LevelBsp& bsp) {
    bool valid = true;
    // Leaf 0 is the solid leaf and has no bit of its own.
    for (std::size_t leaf = 1; leaf < bsp.leaves.size(); ++leaf) {
        if (bsp.leaves[leaf].visibility_offset != LevelBsp::Leaf::no_visibility) {
            valid &= bsp.visible_leaves(leaf)[leaf];
        }
    }
    return valid;
}

using SceneSlot = odl::simulation::SceneTables;

SceneSlot load_scene_slot(const fs::path& directory, int slot) {
    const auto load = [&](const char* kind) {
        const auto number = std::to_string(slot);
        const auto name = std::string("D6") + kind + (slot < 10 ? "0" : "") + number + ".DAT";
        const auto path = find_file_ignoring_case(directory, name);
        REQUIRE_MESSAGE(path.has_value(), directory.string() << " has no " << name);
        return read_file(*path);
    };
    return {SceneBounds::parse(load("BOUN")), SceneSpecials::parse(load("SPEC")), SceneSwitches::parse(load("SWIT")),
            SceneTraps::parse(load("TRAP")), SceneTriggers::parse(load("TRIG"))};
}

// Record counts an event argument must stay below when its declared name starts with one of these.
std::optional<std::size_t> reference_limit(const SceneSlot& scene, std::string_view argument) {
    const std::pair<std::string_view, std::size_t> kinds[] = {
        {"!STATE", scene_state_count},           {"!XSTATE", scene_state_count},
        {"!WOCC", scene_state_count},            {"!SWITCH", scene.switches.switches.size() + 1},
        {"!EVENT", scene.triggers.triggers.size() + 1}, {"!BOUNDNUM", scene.bounds.areas.size() + 1},
    };
    for (const auto& [prefix, limit] : kinds) {
        if (argument.starts_with(prefix)) {
            return limit;
        }
    }
    return std::nullopt;
}

bool triggers_fit_their_events(const SceneSlot& scene, const EventScripts& scripts) {
    for (const auto& trigger : scene.triggers.triggers) {
        const auto* event = scripts.find(trigger.event);
        if (event == nullptr || (trigger.active && trigger.argument_count != event->arguments.size())) {
            return false;
        }
        for (std::size_t i = 0; i < event->arguments.size(); ++i) {
            const auto limit = reference_limit(scene, event->arguments[i]);
            if (limit && (trigger.arguments[i] < 0 || static_cast<std::size_t>(trigger.arguments[i]) >= *limit)) {
                return false;
            }
        }
    }
    return true;
}

bool scene_references_fit(const SceneSlot& scene, std::size_t treasure_count) {
    const auto trigger_count = static_cast<int>(scene.triggers.triggers.size());
    const auto in_a_level_slot = [](SceneObjectId id) { return id.level() <= static_cast<std::uint32_t>(scene_max_level); };
    bool fit = true;
    for (const auto& area : scene.bounds.areas) {
        fit &= area.trigger <= trigger_count && in_a_level_slot(area.creature);
    }
    for (const auto& special : scene.specials.specials) {
        fit &= special.trigger <= trigger_count;
    }
    for (const auto& entry : scene.switches.switches) {
        fit &= entry.target >= -trigger_count && in_a_level_slot(entry.object) && entry.key >= 0;
    }
    for (const auto& trap : scene.traps.traps) {
        fit &= in_a_level_slot(trap.object) && trap.treasure >= 0 && static_cast<std::size_t>(trap.treasure) <= treasure_count;
    }
    return fit;
}

bool geometry_inside_footprint(const LevelBsp& bsp, const odl::data::SegmentLevel& level) {
    const float cells_per_unit = world_units_per_level_unit / odl::data::SegmentLevel::cell_size;
    return std::all_of(bsp.vertices.begin(), bsp.vertices.end(), [&](const Vec3& vertex) {
        const float x = vertex.x * cells_per_unit;
        const float z = vertex.z * cells_per_unit;
        return x >= static_cast<float>(level.min_x) && x <= static_cast<float>(level.min_x + level.width) &&
               z >= static_cast<float>(level.min_z) && z <= static_cast<float>(level.min_z + level.depth);
    });
}

bool inside_geometry(const LevelBsp& bsp, const odl::data::SegmentLevel& level, const odl::data::SegmentArrival& arrival) {
    const auto in_level = [](std::int32_t place, std::int32_t origin_cell) {
        return (static_cast<float>(place) - static_cast<float>(origin_cell) * odl::data::SegmentLevel::cell_size) /
               world_units_per_level_unit;
    };
    const Vec3 point{in_level(arrival.x, level.x), in_level(arrival.y, 0), in_level(arrival.z, level.z)};
    const auto within = [&](float Vec3::* axis) {
        const auto [low, high] = std::minmax_element(bsp.vertices.begin(), bsp.vertices.end(),
                                                     [axis](const Vec3& a, const Vec3& b) { return a.*axis < b.*axis; });
        return point.*axis >= (*low).*axis && point.*axis <= (*high).*axis;
    };
    return !bsp.vertices.empty() && within(&Vec3::x) && within(&Vec3::y) && within(&Vec3::z);
}

// Reads the Granny files of a game folder by the file names as the game's tables spell them.
odl::model::AnimationSet::SceneSource scenes_of(const fs::path& folder) {
    return [folder](std::string_view name) -> std::optional<Gr2Scene> {
        const auto file = find_file_ignoring_case(folder, odl::data::ModelTable::opened_file(name));
        return file ? std::optional(Gr2Scene::parse(read_file(*file))) : std::nullopt;
    };
}

// Model `number` of the table as a new prop shows it, without textures.
odl::model::Drawable prop_drawable(const fs::path& folder, const odl::data::ModelTable& models, std::size_t number) {
    const auto file = find_file_ignoring_case(folder, odl::data::ModelTable::opened_file(models.models[number].file));
    REQUIRE(file);
    auto drawable = odl::model::Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
    odl::model::bind_starting_animation(drawable, models.models[number], scenes_of(folder));
    return drawable;
}

// Whether a step took a creature further into a creature or a prop than it was.
bool steps_into(const odl::simulation::Obstacles& obstacles, std::uint32_t number, const odl::simulation::Body& body,
                const odl::formats::Vec3& from, const odl::formats::Vec3& to) {
    const auto near = obstacles.around(number, body, to, odl::simulation::Walk::highest_step, 0.0F);
    return std::ranges::any_of(near, [&](const odl::simulation::Obstacle& obstacle) {
        const float distance = obstacle.distance_to(to);
        return distance < obstacle.radius + body.radius - 8.0F && distance < obstacle.distance_to(from) - 1.5F;
    });
}

// The objects of each level of a segment, for the ids that scene tables name them by.
struct SegmentObjects {
    std::vector<LevelObjects> levels;

    bool has(SceneObjectId id, LevelObjects::Kind kind) const {
        if (id.level() < 1 || id.level() > levels.size()) {
            return false;
        }
        const auto& objects = levels[id.level() - 1].objects;
        return id.record() >= 1 && id.record() <= objects.size() && objects[id.record() - 1].kind == kind;
    }
};

} // namespace

// These read the user's own installs and do nothing when the variables are unset.
TEST_CASE("game data: string tables parse and have ascending ids") {
    for_each_game_file(R"(([a-z]?d6string|[a-z]?[imp]name)\.dat)", 4, [](const auto& data) {
        const auto table = StringTable::parse(data);
        CHECK(!table.entries.empty());
        CHECK(std::is_sorted(table.entries.begin(), table.entries.end(),
                             [](const auto& a, const auto& b) { return a.id < b.id; }));
    });
}

TEST_CASE("game data: text paks parse") {
    for_each_game_file(R"([a-z]?textpak\.000|[a-z]?questtext\.pak)", 1, [](const auto& data) {
        CHECK(!TextPak::parse(data).entries.empty());
    });
}

TEST_CASE("game data: npc paks parse and their slots cover the file") {
    for_each_game_file(R"(.*npcdata\.pak)", 1, [](const auto& data) {
        const auto pak = NpcPak::parse(data);
        std::size_t total = pak.slots.size() * 8;
        for (const auto& slot : pak.slots) {
            total += slot.size();
        }
        CHECK(total == data.size());
    });
}

RELEASE_TEST_CASE("game data: each code file fits inside the bytecode of the script with its number") {
    for (const auto& root : install_dirs<Release>()) {
        if (!fs::exists(root / "NPCDATA.PAK") || !fs::is_directory(root / "npccode")) {
            continue;
        }
        const auto pak_data = read_file(root / "NPCDATA.PAK");
        const auto pak = NpcPak::parse(pak_data);
        for (const auto& path : files_matching(root / "npccode", R"(CODEFILE\.\d+)")) {
            CAPTURE(path.string());
            const auto script = static_cast<std::size_t>(std::stoul(path.extension().string().substr(1)));
            REQUIRE(script <= pak.script_capacity());
            const auto code_data = read_file(path);
            const auto listing = CodeFile::parse(code_data);
            REQUIRE(!listing.lines.empty());
            CHECK(listing.lines.back().bytecode_offset < pak.bytecode(script).size());
            CHECK_NOTHROW(pak.messages(script));
            CHECK_NOTHROW(pak.keywords(script));
        }
    }
}

TEST_CASE("game data: every script disassembles with valid jump targets and string indices") {
    for_each_game_file(R"(.*npcdata\.pak)", 1, [](const auto& data) {
        const auto pak = NpcPak::parse(data);
        for (std::size_t script = 1; script <= pak.script_capacity(); ++script) {
            if (pak.bytecode(script).empty()) {
                continue;
            }
            CAPTURE(script);
            const auto instructions = disassemble_npc_script(pak.bytecode(script));
            REQUIRE(!instructions.empty());
            CHECK(instructions.back().opcode == npc_opcode_end);

            std::set<std::uint32_t> starts;
            for (const auto& instruction : instructions) {
                starts.insert(instruction.offset);
            }
            const auto message_count = pak.messages(script).size();
            const auto keyword_count = pak.keywords(script).size();
            bool operands_valid = true;
            for (const auto& instruction : instructions) {
                for (const auto& operand : instruction.operands) {
                    const auto value = static_cast<std::size_t>(operand.value);
                    operands_valid &= operand.kind != NpcOperand::Kind::Target || starts.contains(operand.value);
                    operands_valid &= operand.kind != NpcOperand::Kind::Message || value < message_count;
                    operands_valid &= operand.kind != NpcOperand::Kind::Keyword || value < keyword_count;
                }
            }
            CHECK(operands_valid);
        }
    });
}

RELEASE_TEST_CASE("game data: every listing line starts on an instruction boundary") {
    for (const auto& root : install_dirs<Release>()) {
        for (const auto& [pak_name, listing_dir] : {std::pair{"NPCDATA.PAK", "npccode"},
                                                     std::pair{"DLCEV15_NPCDATA.PAK", "DLCEV15_npccode"}}) {
            if (!fs::exists(root / pak_name) || !fs::is_directory(root / listing_dir)) {
                continue;
            }
            const auto pak_data = read_file(root / pak_name);
            const auto pak = NpcPak::parse(pak_data);
            for (const auto& path : files_matching(root / listing_dir, R"(CODEFILE\.\d+)")) {
                CAPTURE(path.string());
                const auto script = static_cast<std::size_t>(std::stoul(path.extension().string().substr(1)));
                const auto bytecode = pak.bytecode(script);
                std::set<std::uint32_t> starts;
                for (const auto& instruction : disassemble_npc_script(bytecode)) {
                    starts.insert(instruction.offset);
                }
                const auto listing_data = read_file(path);
                bool aligned = true;
                for (const auto& line : CodeFile::parse(listing_data).lines) {
                    aligned &= starts.contains(line.bytecode_offset);
                }
                CHECK(aligned);
            }
        }
    }
}

TEST_CASE("game data: code files parse with ascending bytecode offsets") {
    for_each_game_file(R"(CODEFILE\.\d+)", 100, [](const auto& data) {
        const auto file = CodeFile::parse(data);
        CHECK(std::is_sorted(file.lines.begin(), file.lines.end(),
                             [](const auto& a, const auto& b) { return a.bytecode_offset < b.bytecode_offset; }));
    });
}

TEST_CASE("game data: al textures parse") {
    for_each_game_file(R"(.*\.al[48])", 100, [](const auto& data) {
        const auto texture = AlTexture::parse(data);
        CHECK(!texture.frames.empty());
    });
}

TEST_CASE("game data: fonts and their palettes parse, and no file holds more than its reader takes") {
    for_each_game_file(R"((dakfnt\d\d|d6fnt49)\.fnt)", 22, [](const auto& data) {
        const auto font = BitmapFont::parse(data);
        CHECK(data.size() == 14 + font.glyphs.size() * (2 + std::size_t{font.cell_width} * font.height));
        CHECK((font.glyphs.size() == 128 || font.glyphs.size() == 256));
    });
    for_each_game_file(R"(.*\.p16)", 23, [](const auto& data) {
        CHECK(data.size() == FontPalette::row_count * FontPalette::colours_per_row * 2);
        const auto palette = FontPalette::parse(data);
        const auto row = [&](std::size_t index) {
            const auto colours = palette.row(index);
            return std::vector(colours.begin(), colours.end());
        };
        CHECK(row(0) != row(FontPalette::drawn_row));
    });
    for_each_game_file(R"(deep6\.pal)", 1, [](const auto& data) {
        const auto palette = FontPalette::shades_of(data);
        CHECK(palette.row(FontPalette::drawn_row)[15] == 0xFFFF);
    });
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto files = files_matching(root, R"(dlii_font\d\d\.fnt)");
        CHECK(files.size() == 53);
        for (const auto& path : files) {
            CAPTURE(path.string());
            const auto data = read_file(path);
            const auto font = AtlasFont::parse(data);
            CHECK(data.size() == 20 + font.glyphs.size() * 24 + font.atlas.rgba.size());
            std::set<std::uint8_t> characters;
            for (const auto& glyph : font.glyphs) {
                characters.insert(glyph.character);
            }
            CHECK(characters.size() == font.glyphs.size());
            CHECK(!characters.contains(' '));
        }
    }
}

RELEASE_TEST_CASE("game data: data tables parse and their references stay inside the tables they point to") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto npcs = load_table(root, R"(d6npc\.dat)", NpcRecord::size);
        const auto lists = load_table(root, R"(d6trlist\.dat)", TreasureListRecord::size);
        const auto treasures = load_table(root, R"(d6treas\.dat)", TreasureRecord::size);
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        const auto sounds = load_table(root, R"(d6monsnd\.dat)", MonsterSoundRecord::size);
        const auto props = load_table(root, R"(d6prop\.dat)", PropRecord::size);

        for (std::size_t i = 1; i <= npcs.count(); ++i) {
            for (const auto treasure : NpcRecord::parse(npcs.record(i)).stock_treasures) {
                CHECK(treasure <= treasures.count());
            }
        }
        for (std::size_t i = 1; i <= lists.count(); ++i) {
            CHECK_NOTHROW(TreasureListRecord::parse(lists.record(i)));
        }
        bool treasure_references_valid = true;
        for (std::size_t i = 1; i <= treasures.count(); ++i) {
            for (const auto& entry : TreasureRecord::parse(treasures.record(i)).entries) {
                treasure_references_valid &= entry.kind <= TreasureRecord::List;
                if (entry.kind == TreasureRecord::List) {
                    for (const auto list : entry.lists) {
                        treasure_references_valid &= list <= lists.count();
                    }
                }
            }
        }
        CHECK(treasure_references_valid);
        bool monster_references_valid = true;
        bool monster_values_valid = true;
        for (std::size_t i = 1; i <= monsters.count(); ++i) {
            const auto monster = MonsterRecord::parse(monsters.record(i));
            for (const auto treasure : monster.treasures) {
                monster_references_valid &= treasure >= 0 && static_cast<std::size_t>(treasure) <= treasures.count();
            }
            monster_references_valid &= monster.npc <= npcs.count();
            monster_references_valid &= monster.sound_set >= 0 && static_cast<std::size_t>(monster.sound_set) <= sounds.count();
            for (const auto companion : monster.companions) {
                monster_references_valid &= companion >= 0 && static_cast<std::size_t>(companion) <= monsters.count();
            }
            monster_references_valid &= monster.companions[0] != 0 ||
                                        (monster.companion_chance == 0 && monster.companions[1] == 0);
            monster_values_valid &= monster.type < 16 && std::ranges::max(monster.resistances) <= 100;
            monster_values_valid &= monster.companion_chance >= 0 && monster.companion_chance <= 100;
            const auto& chances = monster.chances;
            for (const auto chance : {chances.strike, chances.cast, chances.leap, chances.steal, chances.raise_shield,
                                      chances.step_aside, chances.step_back, chances.fly, monster.near_spells[0].chance,
                                      monster.near_spells[1].chance}) {
                monster_values_valid &= chance >= 0 && chance <= 100;
            }
        }
        CHECK(monster_references_valid);
        CHECK(monster_values_valid);
        std::size_t breaking = 0;
        for (std::size_t i = 1; i <= props.count(); ++i) {
            const auto prop = PropRecord::parse(props.record(i));
            CHECK((prop.breaking != 0) == ((prop.flags & PropRecord::Breakable) != 0));
            CHECK((prop.sound > 0 || prop.sound_range == 0));
            breaking += prop.breaking == 1;
        }
        CHECK(breaking == 4);
        for (std::size_t i = 1; i <= sounds.count(); ++i) {
            CHECK_NOTHROW(MonsterSoundRecord::parse(sounds.record(i)));
        }
    }
}

RELEASE_TEST_CASE("game data: the options and the keys of the game read, and make the settings of its import") {
    using odl::data::Settings;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        // The game writes this file when it first runs.
        if (const auto file = find_file_ignoring_case(root, steam ? "config.dat" : "gameopt.dat")) {
            const auto options = GameOptions::parse(read_file(*file));
            CHECK(options.monster_difficulty <= (steam ? 3U : 2U));
            CHECK(options.random_encounters <= 2);
            for (const auto slider :
                 {options.mouse_x_sensitivity, options.mouse_y_sensitivity, options.camera_smoothing, options.gamma,
                  options.view_distance, options.tree_and_grass_detail, options.master_volume, options.music_volume,
                  options.speech_volume, options.sound_volume, options.ambient_volume}) {
                CHECK(slider <= 100);
            }
            CHECK(options.width >= 640);
            CHECK(options.height >= 480);
        }

        const auto keys = KeyScript::parse(read_file(game_file(root, R"(default\.kbd)")));
        CHECK(keys.executes.empty());
        CHECK(keys.bindings.size() >= 20);
        Settings unbound;
        for (auto& [action, its_keys] : unbound.keys) {
            its_keys.clear();
        }
        auto taken = unbound;
        odl::importer::take_keys(taken, keys, steam);
        for (const auto* action : {"forward", "back", "left", "right", "jump", "use", "menu"}) {
            CAPTURE(action);
            CHECK(!taken.keys[action].empty());
        }
        for (const auto& binding : keys.bindings) {
            CAPTURE(binding.key_name);
            CHECK(odl::importer::sdl_key_name(binding.key).has_value());
        }

        // The game's start-up never runs `autoexec.kbd`, which would have run `cheats.kbd`.
        const auto autoexec = KeyScript::parse(read_file(game_file(root, R"(autoexec\.kbd)")));
        CHECK(autoexec.bindings.empty());
        CHECK(autoexec.executes == std::vector<std::string>{"cheats.kbd"});
        const auto cheats = KeyScript::parse(read_file(game_file(root, R"(cheats\.kbd)")));
        CHECK(cheats.bindings.size() == 4);
        taken = unbound;
        odl::importer::take_keys(taken, cheats, steam);
        CHECK(taken == unbound);

        CHECK(Settings::parse(read_file(imported_from(root) / Settings::file_name)) ==
              odl::importer::import_settings(root, steam));
    }
}

RELEASE_TEST_CASE("game data: the imported item table covers every item the data refers to") {
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const TemporaryDirectory imported;
        CHECK(odl::importer::import_needed(root, imported.path));
        odl::importer::import_game(root, imported.path);
        CHECK(!odl::importer::import_needed(root, imported.path));
        const auto items = ItemTable::parse(read_file(imported.path / ItemTable::file_name));

        const auto names = StringTable::parse(read_file(game_file(root, R"(iname\.dat)")));
        REQUIRE(!names.entries.empty());
        CHECK(names.entries.size() == items.count());
        CHECK(names.entries.back().id == items.count());

        const bool steam = is_steam_edition(root);
        std::size_t existing = 0;
        std::size_t bows = 0;
        std::size_t spells_with_mana_cost = 0;
        std::size_t bites = 0;
        std::size_t claws = 0;
        std::size_t axes = 0;
        std::map<int, int> weapons_showing;
        bool numbers_in_range = true;
        bool bows_fire_ammunition = true;
        bool gold_amounts_ordered = true;
        bool flags_fit_categories = true;
        bool steam_fields_fit_release = true;
        bool ranges_ordered = true;
        for (std::size_t number = 1; number <= items.count(); ++number) {
            const auto& item = items.item(number);
            if (!item.exists()) {
                continue;
            }
            ++existing;
            numbers_in_range &= item.category <= ItemRecord::ClassAbility && item.skill < 64 &&
                                item.charge_type < 13 && item.ammunition_kind < 6 && item.identify_level <= 20 &&
                                item.use_effect <= ItemRecord::RestoreMana && item.accuracy <= 8 &&
                                item.recharge_seconds >= 0 && item.regeneration_seconds >= 0;
            if (item.category == ItemRecord::Weapon && (item.flags & ItemRecord::HasStrikeEffect) != 0) {
                ++weapons_showing[odl::rules::hit_effect_of(item, {}).value_or(0)];
            }
            for (const auto& hit : item.hit_effects) {
                numbers_in_range &= hit.effect < 16 && hit.chance <= 100;
            }
            for (const auto resistance : item.resistances) {
                numbers_in_range &= resistance <= 100;
            }
            if (item.category == ItemRecord::Weapon && item.kind == 2) {
                ++bows;
                bows_fire_ammunition &= item.ammunition_kind == 1 && item.projectile_item >= 1 &&
                                        item.projectile_item <= items.count() &&
                                        items.item(item.projectile_item).category == ItemRecord::Ammunition;
            }
            if (item.medium_range != 0) {
                ranges_ordered &= item.category == ItemRecord::Weapon && item.kind == 1 &&
                                  item.reach <= item.medium_range && item.medium_range <= item.range;
            }
            if (item.category == ItemRecord::Gold) {
                gold_amounts_ordered &= item.value >= 1 && item.value <= item.quantity;
            }
            if (item.has(ItemRecord::TwoHanded) || item.has(ItemRecord::MagicWeaponUsableInMelee) ||
                item.has(ItemRecord::OffHand) || item.accuracy != 0) {
                flags_fit_categories &= item.category == ItemRecord::Weapon || item.category == ItemRecord::Ammunition;
            }
            if (item.attack_flags != 0) {
                flags_fit_categories &= item.category == ItemRecord::Weapon;
                bites += item.attack_flags == ItemRecord::Bite;
                claws += item.attack_flags == ItemRecord::Claw;
                axes += item.attack_flags == ItemRecord::Axe;
            }
            if (item.has(ItemRecord::ReflectsProjectiles)) {
                flags_fit_categories &= item.category == ItemRecord::Shield;
            }
            if (item.has(ItemRecord::FemaleOnly) || item.has(ItemRecord::WornInPlaceOfHair)) {
                flags_fit_categories &= item.category == ItemRecord::Armour;
            }
            if (item.mana_cost != 0) {
                ++spells_with_mana_cost;
            }
            if (steam) {
                steam_fields_fit_release &= item.quality <= ItemRecord::rolled_quality && item.lowest_rolled_quality <= 5;
            } else {
                steam_fields_fit_release &= item.weight == 0 && item.cooldown_ms == 0 && item.quality == 0;
            }
        }
        // Every strike effect of a weapon is one that its blows show.
        CHECK(weapons_showing == std::map<int, int>{{68, 11}, {114, 8}, {118, 3}, {122, 16}, {125, 10}});
        CHECK(existing == (steam ? 946 : 938));
        CHECK(bites == 26);
        CHECK(claws == 17);
        CHECK(axes == 16);
        CHECK(bows > 10);
        CHECK(numbers_in_range);
        CHECK(bows_fire_ammunition);
        CHECK(gold_amounts_ordered);
        CHECK(flags_fit_categories);
        CHECK(steam_fields_fit_release);
        CHECK(ranges_ordered);
        CHECK((spells_with_mana_cost > 50) == steam);

        bool references_valid = true;
        const auto lists = load_table(root, R"(d6trlist\.dat)", TreasureListRecord::size);
        for (std::size_t i = 1; i <= lists.count(); ++i) {
            for (const auto slot : TreasureListRecord::parse(lists.record(i)).slots) {
                references_valid &= slot <= items.count();
            }
        }
        const auto treasures = load_table(root, R"(d6treas\.dat)", TreasureRecord::size);
        for (std::size_t i = 1; i <= treasures.count(); ++i) {
            for (const auto& entry : TreasureRecord::parse(treasures.record(i)).entries) {
                if (entry.kind == TreasureRecord::Gold || entry.kind == TreasureRecord::Item) {
                    references_valid &= entry.roll.base >= 1 && entry.roll.base <= items.count();
                }
            }
        }
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        for (std::size_t i = 1; i <= monsters.count(); ++i) {
            for (const auto& gear : MonsterRecord::parse(monsters.record(i)).gear) {
                references_valid &= gear.item >= 1 && gear.item <= items.count();
            }
        }
        CHECK(references_valid);
    }
}

RELEASE_TEST_CASE("game data: the files of every level parse and agree with each other") {
    for (const auto& root : install_dirs<Release>()) {
        const auto prop_count = load_table(root, R"(d6prop\.dat)", 64).count();
        const auto monster_count = load_table(root, R"(d6mons\.dat)", MonsterRecord::size).count();
        const auto item_count = StringTable::parse(read_file(game_file(root, R"(iname\.dat)"))).entries.size();

        const auto levels = files_matching(root, R"(.*\.bsp)");
        CHECK(levels.size() >= 40);
        std::size_t objects_placed = 0;
        std::map<std::int32_t, std::size_t> leaves_by_contents;
        std::size_t marked_as_kept_to = 0;
        std::size_t kept_to = 0;
        for (const auto& path : levels) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto textures = LevelTextures::parse(read_companion(path, "twd"));
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            const auto lights = LevelLights::parse(read_companion(path, "lgt"), read_companion(path, "rgb"), read_companion(path, "int"));
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            const auto objects = LevelObjects::parse(read_companion(path, "bol"));

            CHECK(faces_use_existing_textures(bsp, textures));
            CHECK(doors_own_the_models_after_the_first(bsp));
            CHECK(leaves_see_themselves(bsp));
            CHECK(static_cast<std::size_t>(bsp.models.front().visible_leaf_count) < bsp.leaves.size());
            CHECK(bsp.surface_edge_tags.size() == bsp.surface_edges.size());
            CHECK(std::all_of(bsp.faces.begin(), bsp.faces.end(), [](const auto& face) {
                return face.light_offset == -1 && face.styles == std::array<std::uint8_t, 4>{255, 255, 255, 255} && face.side <= 1;
            }));
            CHECK(std::all_of(textures.textures.begin(), textures.textures.end(), [](const auto& texture) { return texture.mips.size() == 4; }));

            REQUIRE(lightmaps.faces.size() == bsp.faces.size());
            const auto tally = tally_lightmaps(bsp, lightmaps);
            CHECK(tally.as_compiled == tally.lit);

            std::set<std::uint32_t> light_ids;
            for (const auto& light : lights.lights) {
                light_ids.insert(light.entity_id);
            }
            CHECK(light_ids.size() == lights.lights.size());
            CHECK(std::all_of(lights.lights.begin(), lights.lights.end(), [&](const auto& light) { return inside_world_model(bsp, light.position); }));

            CHECK(navigation.leaf_nodes.size() == bsp.leaves.size());
            CHECK(navigation.next_id >= navigation.nodes.size());
            CHECK(std::all_of(navigation.nodes.begin(), navigation.nodes.end(), [&](const auto& node) { return inside_world_model(bsp, node.position); }));
            for (const auto& leaf : bsp.leaves) {
                ++leaves_by_contents[leaf.contents];
            }
            const odl::simulation::Paths paths(bsp, navigation);
            for (std::size_t i = 0; i < navigation.nodes.size(); ++i) {
                if ((navigation.nodes[i].flags & 0x08) != 0) {
                    ++marked_as_kept_to;
                    kept_to += paths.kept_to(i);
                }
            }

            objects_placed += objects.objects.size();
            bool objects_fit = true;
            for (const auto& object : objects.objects) {
                const auto& position = object.position;
                objects_fit &= inside_world_model(bsp, {position.x / world_units_per_level_unit, position.y / world_units_per_level_unit,
                                                          position.z / world_units_per_level_unit});
                switch (object.kind) {
                case LevelObjects::Kind::Prop:
                    objects_fit &= object.number >= 1 && object.number <= prop_count;
                    break;
                case LevelObjects::Kind::Monster:
                    objects_fit &= object.number >= 1 && object.number <= monster_count;
                    break;
                case LevelObjects::Kind::Item:
                    objects_fit &= object.number >= 1 && object.number <= item_count;
                    break;
                default:
                    objects_fit &= static_cast<char>(object.kind) == 'B' && object.number == 0;
                }
            }
            CHECK(objects_fit);
        }
        CHECK(objects_placed > 3000);
        // No leaf is lava, and the game asks for no other liquid than water and lava.
        CHECK(leaves_by_contents[-3] == 2877);
        CHECK(leaves_by_contents[-4] == 11);
        CHECK(leaves_by_contents[-5] == 0);
        // All but one of these waypoints are in the water of one level, where the flag does not apply.
        CHECK(marked_as_kept_to == 50);
        CHECK(kept_to == 1);
    }
}

RELEASE_TEST_CASE("game data: lines around every door stop where a trace through the whole level stops them") {
    for (const auto& root : install_dirs<Release>()) {
        std::size_t lines = 0;
        std::size_t stopped = 0;
        std::size_t stopped_by_a_door = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto doors = odl::level::doors_of(bsp);
            std::vector<float> positions;
            for (const auto& door : doors) {
                positions.push_back(door.open_at * 0.4F);
            }
            const auto placements = odl::level::placements(bsp, doors, positions);
            auto walls = bsp;
            walls.models.resize(1);
            odl::level::NearbyTrace nearby(bsp, placements);
            std::minstd_rand random;
            const auto within = [&](float reach) {
                return std::uniform_real_distribution<float>(-reach, reach)(random);
            };
            for (const auto& door : doors) {
                const auto& model = bsp.models[door.model];
                const auto at = placements[door.model].to_world((model.mins + model.maxs) * 0.5F);
                for (int line = 0; line < 200; ++line) {
                    const Vec3 from = at + Vec3{within(90.0F), within(90.0F), within(90.0F)};
                    const Vec3 to = from + Vec3{within(40.0F), within(40.0F), within(40.0F)};
                    const auto end = nearby(from, to);
                    REQUIRE(end == odl::level::trace(bsp, from, to, placements));
                    ++lines;
                    stopped += end == to ? 0 : 1;
                    stopped_by_a_door += end == odl::level::trace(walls, from, to) ? 0 : 1;
                }
            }
        }
        CHECK(lines > 90'000);
        CHECK(stopped > lines / 10);
        CHECK(stopped_by_a_door > lines / 100);
    }
}

RELEASE_TEST_CASE("game data: the doors of every level are those of its models, and rotate so that they stay out of "
                  "rock") {
    for (const auto& root : install_dirs<Release>()) {
        std::size_t sliding = 0;
        std::size_t turning = 0;
        std::size_t without_end = 0;
        std::size_t into_rock = 0;
        std::size_t into_rock_the_other_way = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto doors = odl::level::doors_of(bsp);
            CHECK(doors.size() + 1 == bsp.models.size());
            auto walls = bsp;
            walls.models.resize(1);
            std::set<std::uint32_t> ids;
            for (const auto& door : doors) {
                const auto& model = bsp.models[door.model];
                CHECK(ids.insert(door.id).second);
                CHECK(static_cast<std::uint32_t>(door.kind) == model.kind);
                CHECK(model.origin == Vec3{});
                CHECK(door.open_at == std::round(door.open_at));
                sliding += door.kind == odl::level::Door::Kind::Sliding;
                turning += door.kind == odl::level::Door::Kind::Rotating;
                without_end += door.rotates_endlessly();
                if (door.kind != odl::level::Door::Kind::Rotating || door.rotates_endlessly()) {
                    continue;
                }
                const Vec3 centre{(model.mins.x + model.maxs.x) / 2, (model.mins.y + model.maxs.y) / 2,
                                  (model.mins.z + model.maxs.z) / 2};
                const auto in_rock = [&](float place) {
                    const auto placement = door.placement(place);
                    for (const float x : {model.mins.x, model.maxs.x}) {
                        for (const float y : {model.mins.y, model.maxs.y}) {
                            for (const float z : {model.mins.z, model.maxs.z}) {
                                const Vec3 inside{(x + centre.x) / 2, (y + centre.y) / 2, (z + centre.z) / 2};
                                const auto there = placement.to_world(inside);
                                if (!odl::level::has_line_of_sight(walls, there, there)) {
                                    return true;
                                }
                            }
                        }
                    }
                    return false;
                };
                into_rock += in_rock(door.open_at);
                into_rock_the_other_way += in_rock(-door.open_at);
            }
        }
        CHECK(sliding == 322);
        CHECK(turning == 171);
        CHECK(without_end == 2);
        // A door rotated the other way about its hinge would open into the rock beside it far
        // more often.
        CHECK(into_rock < 10);
        CHECK(into_rock_the_other_way > 90);
    }
}

RELEASE_TEST_CASE("game data: the walls of every level make a mesh, textured and lit as the game draws them") {
    constexpr float close = 0.02F;
    const auto whole = [](float number) { return std::abs(number - std::round(number)) < close; };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        std::size_t drawn = 0;
        std::size_t liquid = 0;
        std::size_t untextured = 0;
        std::size_t door_faces = 0;
        std::size_t door_faces_fitted = 0;
        std::size_t windows = 0;
        std::size_t windows_fitted = 0;
        std::size_t lit = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto textures = LevelTextures::parse(read_companion(path, "twd")).textures;
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            std::vector<std::uint32_t> sizes;
            for (const auto& texture : textures) {
                sizes.push_back(texture.size);
                const auto images = odl::level::images(texture);
                CHECK(images.size() == 4);
                CHECK(images.back().width == texture.size / 8);
            }

            const auto mesh = odl::level::LevelMesh::build(bsp, sizes, &lightmaps);
            REQUIRE(mesh.drawn_faces + mesh.liquid_faces + mesh.faces_without_texture == bsp.faces.size());
            CHECK(mesh.faces_with_too_large_a_lightmap == 0);
            drawn += mesh.drawn_faces;

            // Every wall has samples and lies at least one sample inside its lightmap rectangle on every side, so
            // that bilinear filtering reads nothing of the neighbouring lightmaps.
            const auto light = tally_light(bsp, lightmaps, mesh);
            CHECK(light.lit == mesh.drawn_faces);
            CHECK(light.found_in_the_lightmap == light.lit);
            CHECK(light.with_a_sample_to_spare == light.lit);
            lit += light.lit;
            // The largest texture dimension every Vulkan device supports.
            CHECK(mesh.lightmap.width <= 4096);
            CHECK(mesh.lightmap.height <= 4096);
            CHECK(mesh.lightmap.rgba.size() == std::size_t{mesh.lightmap.width} * mesh.lightmap.height * 4);
            liquid += mesh.liquid_faces;
            untextured += mesh.faces_without_texture;

            std::size_t corners = 0;
            std::size_t batched = 0;
            for (const auto& batch : mesh.batches) {
                CHECK(batch.first_index == batched);
                CHECK(batch.index_count % 3 == 0);
                CHECK(batch.model < bsp.models.size());
                CHECK(batch.texture < textures.size());
                batched += batch.index_count;
            }
            CHECK(batched == mesh.first_water_index);
            CHECK(batched + mesh.water_index_count == mesh.indices.size());
            CHECK(mesh.indices.size() == 3 * (mesh.vertices.size() - 2 * (mesh.drawn_faces + mesh.water_faces)));
            CHECK(std::all_of(mesh.indices.begin(), mesh.indices.end(),
                              [&](std::uint32_t index) { return index < mesh.vertices.size(); }));
            CHECK(std::all_of(mesh.vertices.begin(), mesh.vertices.end(), [](const odl::level::Vertex& vertex) {
                return std::isfinite(vertex.texture_coordinates[0]) && std::isfinite(vertex.texture_coordinates[1]);
            }));

            // A door leaf as high as its texture shows the texture from its top to its bottom,
            // and a window with a stretched texture shows it once.
            for (std::size_t number = 0; number < bsp.models.size(); ++number) {
                const auto& model = bsp.models[number];
                for (std::size_t i = 0; i < model.face_count; ++i) {
                    const auto& face = bsp.faces[model.first_face + i];
                    const auto& info = bsp.texture_infos[face.texture_info];
                    if (!info.has_texture()) {
                        continue;
                    }
                    std::array<float, 2> lowest{1e30F, 1e30F};
                    std::array<float, 2> highest{-1e30F, -1e30F};
                    for (const auto& corner : bsp.face_vertices(face)) {
                        const auto at = odl::level::texture_coordinates(info, corner, sizes[info.texture_index()]);
                        for (std::size_t axis = 0; axis < 2; ++axis) {
                            lowest[axis] = std::min(lowest[axis], at[axis]);
                            highest[axis] = std::max(highest[axis], at[axis]);
                        }
                    }
                    const std::array<float, 2> extent{highest[0] - lowest[0], highest[1] - lowest[1]};
                    corners += face.edge_count;
                    if ((info.texture_flags() & odl::level::stretched_flag) != 0 && extent[0] > 0.5F && extent[1] > 0.5F) {
                        ++windows;
                        windows_fitted += std::abs(extent[0] - 1.0F) < close && std::abs(extent[1] - 1.0F) < close &&
                                          whole(lowest[0]) && whole(lowest[1]);
                    }
                    if (number != 0 && std::abs(extent[1] - 1.0F) < close && extent[0] >= 0.2F) {
                        ++door_faces;
                        door_faces_fitted += whole(lowest[1]);
                    }
                }
            }
            CHECK(corners >= mesh.vertices.size());
        }
        CHECK(drawn > 490000);
        CHECK(lit == drawn);
        CHECK(liquid == 7530);
        CHECK(untextured > 3000);
        CHECK(door_faces > 300);
        CHECK(door_faces_fitted * 5 > door_faces * 4);
        CHECK(windows == 10);
        CHECK(windows_fitted == windows);
    }
}

RELEASE_TEST_CASE("game data: every level lies in a fog that its segments set, and the party's light finds room in "
                  "it") {
    using odl::data::SegmentTable;
    using odl::formats::Vec3;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        const auto wall_end = steam ? odl::level::WallFogEnd::AsSet : odl::level::WallFogEnd::ByViewDistance;
        const auto& party = steam ? odl::level::steam_party_light : odl::level::collectors_party_light;

        std::size_t levels_in_fog = 0;
        using Ranges = std::array<long, 4>;
        std::set<Ranges> fogs_of_closed_levels;
        std::set<Ranges> fogs_under_the_sky;
        std::size_t lights = 0;
        std::size_t stopped_short = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto name = lower(path.stem().string());

            bool in_fog = false;
            for (const auto& segment : table.segments) {
                for (std::size_t i = 0; i < segment.levels.size(); ++i) {
                    if (lower(segment.levels[i].name) != name) {
                        continue;
                    }
                    in_fog = true;
                    const auto& settings = segment.settings_on(i + 1);
                    const auto fog = odl::level::fog_of(settings, {}, wall_end);
                    CHECK(fog.wall_end > fog.wall_start);
                    CHECK(fog.end > fog.start);
                    // Black for the closed levels; the others take the colour of the sky.
                    REQUIRE(settings.fog_colour < table.fog_colours.size());
                    const auto& colour = table.fog_colours[settings.fog_colour];
                    const bool closed = settings.fog_colour == 2;
                    CHECK((colour.at(1.0F) == odl::data::FogColour::Rgb{0, 0, 0}) == closed);
                    (closed ? fogs_of_closed_levels : fogs_under_the_sky)
                        .insert({std::lround(fog.wall_start), std::lround(fog.wall_end), std::lround(fog.start),
                                 std::lround(fog.end)});
                }
            }
            levels_in_fog += in_fog ? 1 : 0;

            // A member at each waypoint, which is where the light starts from, facing each of four headings.
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            for (const auto& node : navigation.nodes) {
                const Vec3 feet{node.position.x, node.position.y - 64.0F, node.position.z};
                for (int quarter = 0; quarter < 4; ++quarter) {
                    const float heading = static_cast<float>(quarter) * std::numbers::pi_v<float> / 2.0F;
                    const auto light = party.on_walls(bsp, feet, heading, 0);
                    const float gone =
                        std::hypot(light.position.x - node.position.x, light.position.z - node.position.z);
                    CHECK(light.position.y == node.position.y);
                    CHECK(gone <= 80.001F);
                    ++lights;
                    stopped_short += gone < 79.999F ? 1 : 0;
                }
                const auto over_the_head = party.on_objects(bsp, feet, node.position);
                CHECK(over_the_head.special);
                CHECK(over_the_head.position.y <= feet.y + 1766.0F / 16.0F + 0.001F);
                CHECK(over_the_head.position.y >= feet.y + 32.0F);
            }
        }
        // Start and end in level units, of the walls and then of everything else. The Collector's
        // Edition ends the walls' fog by the view distance, which is short in some segments.
        if (steam) {
            CHECK(fogs_of_closed_levels == std::set<Ranges>{{640, 2000, 640, 2048}, {2560, 4095, 2560, 5136}});
            CHECK(fogs_under_the_sky == std::set<Ranges>{{960, 4000, 896, 4096}, {1920, 8000, 1920, 8192}});
        } else {
            CHECK(fogs_of_closed_levels == std::set<Ranges>{{640, 2106, 774, 2074},
                                                            {2560, 2808, 2560, 5136},
                                                            {2560, 3042, 2560, 5136},
                                                            {2560, 3744, 2560, 5136}});
            CHECK(fogs_under_the_sky ==
                  std::set<Ranges>{{960, 3082, 896, 3142}, {960, 4110, 896, 3142}, {2560, 7488, 2560, 8298}});
        }
        CHECK(levels_in_fog == (steam ? 40 : 39));
        CHECK(lights == (steam ? 31300 : 31172));
        CHECK(stopped_short == 2302);
    }
}

RELEASE_TEST_CASE("game data: every level's water is half its liquid faces, lit, with a reflection texture its segment "
                  "names") {
    using odl::data::SegmentTable;
    using odl::level::WaveBumpMap;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        const auto water_directory = find_file_ignoring_case(root, "waterart");
        REQUIRE(water_directory.has_value());
        const auto image_file = [&](const std::string& name) {
            const auto path = find_file_ignoring_case(*water_directory, name);
            REQUIRE(path.has_value());
            return read_file(*path);
        };

        const auto waves = WaveBumpMap::from_heights(read_indexed_bmp(image_file("WaterbumpB01.bmp")));
        CHECK(waves.width == 512);
        CHECK(waves.height == 512);
        // The heights fall gently enough that no difference wraps around.
        const auto steepest = std::ranges::max(waves.slopes, {}, [](std::int8_t slope) { return std::abs(slope); });
        CHECK(std::abs(steepest) == 89);

        std::size_t water = 0;
        std::size_t upright = 0;
        std::size_t sloping = 0;
        std::map<std::string, std::size_t> by_image;
        std::set<std::string> levels_with_water;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            std::vector<std::uint32_t> sizes;
            for (const auto& texture : LevelTextures::parse(read_companion(path, "twd")).textures) {
                sizes.push_back(texture.size);
            }
            const auto mesh = odl::level::LevelMesh::build(bsp, sizes, &lightmaps);
            CHECK(mesh.water_faces * 2 == mesh.liquid_faces);
            if (mesh.water_faces == 0) {
                CHECK(mesh.water_index_count == 0);
                continue;
            }

            // All the water is in the level's first model, which no door moves.
            REQUIRE(!bsp.models.empty());
            std::size_t triangles = 0;
            std::size_t faces = 0;
            for (std::size_t i = 0; i < bsp.models.front().face_count; ++i) {
                const auto index = bsp.models.front().first_face + i;
                const auto& face = bsp.faces[index];
                const auto& info = bsp.texture_infos[face.texture_info];
                if (!info.has_texture() || (info.texture_flags() & odl::level::liquid_flags) == 0) {
                    continue;
                }
                CHECK((info.texture_flags() & odl::level::liquid_flags) == odl::level::water_flag);
                CHECK(lightmaps.faces[index].lit());
                if (face.side != 0) {
                    continue;
                }
                ++faces;
                triangles += face.edge_count - 2;
                const auto& normal = bsp.planes[face.plane].normal;
                upright += normal.y == 0.0F ? 1 : 0;
                sloping += normal.y != 0.0F && normal.y != 1.0F ? 1 : 0;
            }
            CHECK(faces == mesh.water_faces);
            CHECK(mesh.water_index_count == triangles * 3);
            for (std::size_t i = 0; i < mesh.water_index_count; ++i) {
                const auto& corner = mesh.vertices[mesh.indices[mesh.first_water_index + i]];
                CHECK(corner.texture_coordinates[0] == corner.position.x / 1024);
                CHECK(corner.texture_coordinates[1] == corner.position.z / 1024);
                CHECK(corner.lightmap_coordinates[0] >= 0.0F);
                CHECK(corner.lightmap_coordinates[1] >= 0.0F);
                CHECK(corner.lightmap_coordinates[0] <= static_cast<float>(mesh.lightmap.width));
                CHECK(corner.lightmap_coordinates[1] <= static_cast<float>(mesh.lightmap.height));
            }
            water += mesh.water_faces;

            const auto name = lower(path.stem().string());
            levels_with_water.insert(name);
            std::set<std::string> mirrored;
            for (const auto& segment : table.segments) {
                const bool holds_it = std::ranges::any_of(
                    segment.levels, [&](const odl::data::SegmentLevel& level) { return lower(level.name) == name; });
                if (holds_it) {
                    REQUIRE(segment.settings.has_value());
                    mirrored.insert(segment.settings->water_texture);
                }
            }
            // Whichever of its segments the party is in, the level's water reflects the same texture.
            REQUIRE(mirrored.size() == 1);
            CHECK(!mirrored.begin()->empty());
            by_image[*mirrored.begin()] += mesh.water_faces;
        }
        CHECK(water == 3765);
        CHECK(upright == 15);
        CHECK(sloping == 6);
        CHECK(levels_with_water.size() == 13);
        CHECK(by_image == std::map<std::string, std::size_t>{
                                {"lavawater00.bmp", 1054}, {"poolwater00.bmp", 265}, {"sewerceilingB01.bmp", 2446}});

        // Each reflection texture has an alpha channel of its own.
        for (const auto& name : {"lavawater00.bmp", "poolwater00.bmp", "sewerceilingB01.bmp", "skywrapE.bmp"}) {
            CAPTURE(name);
            const auto image = read_bmp_with_alpha(image_file(name));
            CHECK(image.has_alpha);
            CHECK(image.height == 512);
            CHECK(image.width == (std::string_view(name) == "skywrapE.bmp" ? 1024 : 512));
        }
    }
}

RELEASE_TEST_CASE("game data: the scene tables of every segment parse and their references stay inside the segment") {
    constexpr int slot_count = 64;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto declarations = game_file(root, R"(events\.dcl)");
        const auto code = find_file_ignoring_case(declarations.parent_path(), "EVENTS.COD");
        REQUIRE(code.has_value());
        const auto scripts = EventScripts::parse(read_file(declarations), read_file(*code));
        CHECK(scripts.events.size() == 182);
        const auto treasure_count = load_table(root, R"(d6treas\.dat)", TreasureRecord::size).count();

        std::size_t trigger_total = 0;
        for (int slot = 0; slot < slot_count; ++slot) {
            CAPTURE(slot);
            const auto scene = load_scene_slot(declarations.parent_path(), slot);
            CHECK(triggers_fit_their_events(scene, scripts));
            CHECK(scene_references_fit(scene, treasure_count));
            trigger_total += scene.triggers.triggers.size();
        }
        CHECK(trigger_total >= 2537);
    }
}

RELEASE_TEST_CASE("game data: the imported segment table gives the levels that the scene tables count on") {
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto level_directory = game_file(root, R"(.*\.bsp)").parent_path();
        const auto scene_directory = game_file(root, R"(events\.dcl)").parent_path();

        std::size_t level_total = 0;
        std::size_t named_objects = 0;
        std::vector<std::string> outside_their_footprint;
        std::vector<std::size_t> scenes_without_levels;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& levels = table.segment(number).levels;
            level_total += levels.size();

            SegmentObjects objects;
            bool files_shipped = true;
            for (const auto& level : levels) {
                CAPTURE(level.name);
                const auto bsp = find_file_ignoring_case(level_directory, level.name + ".bsp");
                const auto bol = find_file_ignoring_case(level_directory, level.objects + ".bol");
                // The Collector's Edition loads this test level without shipping it.
                if (level.name == "CAMTESTA01" && !is_steam_edition(root)) {
                    CHECK(!bsp.has_value());
                    files_shipped = false;
                    continue;
                }
                REQUIRE(bsp.has_value());
                REQUIRE(bol.has_value());
                objects.levels.push_back(LevelObjects::parse(read_file(*bol)));
                if (!geometry_inside_footprint(LevelBsp::parse(read_file(*bsp)), level)) {
                    outside_their_footprint.push_back(level.name);
                }
            }

            const auto scene = load_scene_slot(scene_directory, static_cast<int>(number));
            const bool has_scene = !scene.bounds.areas.empty() || !scene.switches.switches.empty();
            if (levels.empty() && has_scene && number >= 4) {
                scenes_without_levels.push_back(number);
            }
            if (levels.empty() || !files_shipped) {
                continue;
            }
            for (const auto& area : scene.bounds.areas) {
                if (area.active) {
                    const bool on_a_level = area.level >= 1 && area.level <= static_cast<int>(levels.size());
                    CHECK((area.level == SceneBounds::terrain || on_a_level));
                }
                if (area.watch == SceneBounds::Watch::NamedCreature) {
                    CHECK(objects.has(area.creature, LevelObjects::Kind::Monster));
                    ++named_objects;
                }
            }
            for (const auto& special : scene.specials.specials) {
                for (const auto creature : special.values) {
                    if (special.kind == SceneSpecials::Kind::CreaturesGone && creature != 0) {
                        CHECK(objects.has(SceneObjectId{creature}, LevelObjects::Kind::Monster));
                        ++named_objects;
                    }
                }
            }
            for (const auto& entry : scene.switches.switches) {
                if (entry.object.value != 0) {
                    CHECK(objects.has(entry.object, LevelObjects::Kind::Prop));
                    ++named_objects;
                }
            }
            for (const auto& trap : scene.traps.traps) {
                if (trap.object.value != 0) {
                    CHECK(objects.has(trap.object, LevelObjects::Kind::Prop));
                    ++named_objects;
                }
            }
        }
        CHECK(level_total == 54);
        CHECK(named_objects == (is_steam_edition(root) ? 723 : 721));
        CHECK(outside_their_footprint == std::vector<std::string>{"NAGA_CHAMBER_FINAL26"});
        CHECK(scenes_without_levels == std::vector<std::size_t>{32, 39});
    }
}

RELEASE_TEST_CASE("game data: the imported segment settings fit the segments and the files of the game") {
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto table = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto water_directory = find_file_ignoring_case(root, "waterart");
        REQUIRE(water_directory.has_value());

        std::vector<std::size_t> open_sky;
        std::vector<std::size_t> set_up_without_levels;
        std::set<std::string> water_textures;
        std::set<float> view_distances;
        std::set<int> fog_colours;
        std::size_t with_water = 0;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& segment = table.segment(number);
            if (!segment.settings) {
                CHECK(segment.levels.empty());
                continue;
            }
            const auto& settings = *segment.settings;
            CHECK(settings.terrain == (number < 4));
            if (!settings.terrain && segment.levels.empty()) {
                set_up_without_levels.push_back(number);
            }
            if (!settings.water_texture.empty()) {
                CHECK(find_file_ignoring_case(*water_directory, settings.water_texture).has_value());
                water_textures.insert(settings.water_texture);
                ++with_water;
            }
            if (settings.fog_colour == 1) {
                open_sky.push_back(number);
            }
            view_distances.insert(settings.view_distance);
            fog_colours.insert(settings.fog_colour);
            if (settings.terrain) {
                CHECK(settings.view_distance == (steam ? 106496.0F : 71680.0F));
            }
            CHECK(settings.fog_end < settings.view_distance);
        }
        CHECK(set_up_without_levels == std::vector<std::size_t>{39});
        CHECK(open_sky == std::vector<std::size_t>{15, 36, 37, 39, 40, 41, 43, 46});
        CHECK(with_water == 21);
        CHECK(water_textures ==
              std::set<std::string>{"lavawater00.bmp", "poolwater00.bmp", "sewerceilingB01.bmp", "skywrapE.bmp"});
        CHECK(view_distances == (steam ? std::set<float>{49152.0F, 53248.0F, 65536.0F, 106496.0F}
                                       : std::set<float>{49152.0F, 53248.0F, 65536.0F, 71680.0F}));
        CHECK(fog_colours == (steam ? std::set<int>{0, 1, 2, 7} : std::set<int>{0, 1, 2}));
    }
}

RELEASE_TEST_CASE("game data: the imported settings of single levels are those the frame routine sets") {
    using odl::data::SegmentSettings;
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto table = SegmentTable::parse(read_file(imported / SegmentTable::file_name));

        std::map<std::size_t, std::size_t> levels_with_settings;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& segment = table.segment(number);
            for (std::size_t level = 1; level <= segment.levels.size(); ++level) {
                CAPTURE(level);
                const auto& own = segment.levels[level - 1].settings;
                if (!own) {
                    continue;
                }
                ++levels_with_settings[number];
                // The first level of a segment keeps the segment's settings.
                CHECK(level > 1);
                CHECK(*own != *segment.settings);
                CHECK(own->water_texture == segment.settings->water_texture);
                CHECK(own->fog_end < own->view_distance);
                CHECK(own->device_fog_end >= own->view_distance);
                CHECK(*own == *segment.levels[1].settings);
            }
        }
        CHECK(levels_with_settings == std::map<std::size_t, std::size_t>{{45, 12}, {47, 1}, {50, 1}});

        const auto& shadow_realm = table.segment(45).settings_on(2);
        CHECK(shadow_realm.view_distance == 131072.0F);
        CHECK(shadow_realm.fog_colour == 3);
        CHECK(shadow_realm.fog_end == (steam ? 12800.0F : 6552.0F));
        const auto& chamber = table.segment(47).settings_on(2);
        CHECK(chamber.view_distance == 32768.0F);
        CHECK(chamber.fog_colour == table.segment(47).settings->fog_colour);
        CHECK(chamber.fog_end == (steam ? 3200.0F : 7370.0F));
        CHECK(table.segment(50).settings_on(2) ==
              SegmentSettings{false, table.segment(50).settings->water_texture, chamber.view_distance,
                              chamber.fog_colour, chamber.fog_start, chamber.fog_end, chamber.device_fog_start,
                              chamber.device_fog_end});
    }
}

RELEASE_TEST_CASE("game data: the imported random encounters are those the loader sets") {
    using odl::data::SegmentEncounters;
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        std::size_t with_encounters = 0;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& segment = table.segment(number);
            if (!segment.settings) {
                CHECK(segment.encounters == SegmentEncounters{});
                continue;
            }
            with_encounters += segment.encounters.on ? 1 : 0;
            CHECK(segment.encounters.wait >= 4000);
            CHECK(segment.encounters.way >= 3072);
            CHECK(segment.encounters.wait_after_fight >= 60000);
            CHECK(segment.encounters.rest >= 15000);
        }
        CHECK(with_encounters == 18);
        CHECK(table.segment(0).encounters == SegmentEncounters{true, 5000, 5120, 60000, 30000});
        CHECK(table.segment(4).encounters == SegmentEncounters{false, 10000, 5120, 240000, 30000});
        CHECK(table.segment(40).encounters == SegmentEncounters{true, 4000, 3072, 60000, 15000});
        CHECK(table.segment(44).encounters == SegmentEncounters{false, 5000, 5120, 60000, 30000});
        CHECK(table.segment(50).encounters == SegmentEncounters{true, 10000, 5120, 180000, 60000});
    }
}

RELEASE_TEST_CASE("game data: the imported fog colours follow the daylight the way the game's rules do") {
    using odl::data::FogColour;
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto table = SegmentTable::parse(read_file(imported / SegmentTable::file_name));

        const auto& colours = table.fog_colours;
        REQUIRE(colours.size() == (steam ? 9 : 6));
        const FogColour black;
        CHECK(colours[0].day == (steam ? FogColour::Rgb{40, 70, 120} : FogColour::Rgb{48, 108, 120}));
        CHECK(colours[0].night != colours[0].day);
        CHECK(colours[1] == colours[0]);
        CHECK(colours[2] == black);
        CHECK(colours[3].night == colours[3].day);
        CHECK(colours[4].night == colours[4].day);
        CHECK(colours[3] != colours[4]);
        CHECK(colours[5].night == colours[0].night);
        CHECK(colours[5].day != colours[0].day);
        if (steam) {
            CHECK(colours[6] == black);
            CHECK(colours[7].night != colours[7].day);
            CHECK(colours[7] != colours[0]);
            CHECK(colours[8] == colours[7]);
        }

        const auto& by_hour = table.daylight;
        // Day breaks an hour earlier in the Steam Edition, and night falls an hour later.
        const std::size_t first_light = steam ? 5 : 6;
        for (std::size_t hour = 0; hour < by_hour.size(); ++hour) {
            CAPTURE(hour);
            const bool night = hour < first_light || hour > 26 - first_light;
            const bool day = hour >= 9 && hour <= 17;
            CHECK((by_hour[hour] == 0.0F) == night);
            CHECK((by_hour[hour] == 1.0F) == day);
            // The evening mirrors the morning.
            if (hour >= 3) {
                CHECK(by_hour[hour] == by_hour[26 - hour]);
            }
            if (hour >= 4 && hour < 9) {
                CHECK(by_hour[hour] <= by_hour[hour + 1]);
            }
        }
        CHECK(by_hour[first_light] == 0.25F);
        CHECK(table.daylight_at(6.5F) == (steam ? 0.6F : 0.375F));
    }
}

RELEASE_TEST_CASE("game data: the imported arrivals lie in the terrain and inside the levels of their segments") {
    using odl::data::SegmentArrival;
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto table = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto level_directory = game_file(root, R"(.*\.bsp)").parent_path();

        std::vector<std::size_t> outside_every_level;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& segment = table.segment(number);
            const bool terrain = segment.settings && segment.settings->terrain;
            if (number == 0) {
                // The overworld places the party by entry number alone.
                CHECK(!segment.arrival);
                REQUIRE(segment.entries.size() == 44);
                CHECK(segment.entries.front().number == 0);
                CHECK(segment.entries.back().number == 44);
                CHECK(!segment.arrival_by(5));
                for (const auto& entry : segment.entries) {
                    CAPTURE(int{entry.number});
                    CHECK(entry.arrival.x > 0);
                    CHECK(entry.arrival.y == 0);
                    CHECK(entry.arrival.z > 0);
                }
                // The one entry that the two releases place differently.
                CHECK(segment.arrival_by(0) == (steam ? SegmentArrival{1090048, 0, 1496576, 640}
                                                      : SegmentArrival{1084928, 0, 1497600, 768}));
                continue;
            }
            CHECK(segment.entries.empty());
            CHECK(segment.arrival.has_value() == (terrain || !segment.levels.empty()));
            if (segment.levels.empty()) {
                continue;
            }
            const bool inside_a_level = std::any_of(segment.levels.begin(), segment.levels.end(), [&](const auto& level) {
                const auto bsp = find_file_ignoring_case(level_directory, level.name + ".bsp");
                return bsp && inside_geometry(LevelBsp::parse(read_file(*bsp)), level, *segment.arrival);
            });
            if (!inside_a_level) {
                outside_every_level.push_back(number);
            }
        }
        // The Collector's Edition does not ship the test level of segment 34.
        CHECK(outside_every_level == (steam ? std::vector<std::size_t>{} : std::vector<std::size_t>{34}));
    }
}

RELEASE_TEST_CASE("game data: the sky has its textures, and the levels of eight segments lie under it") {
    using odl::data::SegmentLevel;
    using odl::data::SegmentTable;
    namespace sky = odl::sky;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto images = [&](const std::string& name) {
            return AlTexture::parse(read_file(game_file(root, name)));
        };
        const auto moon = images("moon\\.al4");
        CHECK(moon.frames.size() > sky::moon_phase);
        CHECK(moon.width == 128);
        CHECK(moon.height == 128);
        CHECK(moon.frame_as_image(sky::moon_phase).has_alpha);
        // The red sky's cloud textures are as large as the others, so a cloud keeps its size under both.
        for (const std::string kind : {"cloud", "firecloud"}) {
            CAPTURE(kind);
            const auto large = images(kind + "-lg\\.al8");
            const auto small = images(kind + "-sm\\.al8");
            CHECK(large.frames.size() == 1);
            CHECK(small.frames.size() == 1);
            CHECK(large.width == 512);
            CHECK(large.height == 512);
            CHECK(small.width == 256);
            CHECK(small.height == 256);
            CHECK(large.frame_as_image(0).has_alpha);
            CHECK(small.frame_as_image(0).has_alpha);
        }

        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        std::vector<std::size_t> under_the_sky;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& segment = table.segment(number);
            const bool first_is = sky::over_level(table, number, 1);
            if (first_is) {
                under_the_sky.push_back(number);
            }
            for (std::size_t level = 1; level <= segment.levels.size(); ++level) {
                CAPTURE(level);
                const bool is = sky::over_level(table, number, level);
                CHECK(is == (first_is && (number != 46 || level == 1)));
                if (!is) {
                    continue;
                }
                const auto& placed = segment.levels[level - 1];
                CHECK_FALSE(placed.settings);
                // The whole of the level lies where the Collector's Edition takes the sky for
                // the red one: it shows neither moon nor stars over any of them.
                const double east = double{SegmentLevel::cell_size} * (placed.x + placed.min_x + placed.width);
                const double north = double{SegmentLevel::cell_size} * (placed.z + placed.min_z + placed.depth);
                CHECK(sky::under_red_sky(sky::collectors_rules, number, east, north));
                CHECK_FALSE(sky::under_red_sky(sky::steam_rules, number, east, north));
                CHECK_FALSE(sky::clouds_of_the_red_sky(number, east, north));
            }
        }
        CHECK(under_the_sky == std::vector<std::size_t>{15, 36, 37, 39, 40, 41, 43, 46});
        CHECK_FALSE(sky::over_level(table, 0, 1));
    }
}

RELEASE_TEST_CASE("game data: the terrain files parse and agree with each other") {
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        CHECK((*directory != root) == steam);
        const TerrainFiles terrain(*directory);

        const auto& textures = terrain.textures().textures;
        CHECK(textures.size() == (steam ? 659 : 674));
        for (std::size_t i = 0; i < textures.size(); ++i) {
            CHECK(textures[i].offset == TerrainTextureIndex::size + i * TerrainTextureIndex::texture_bytes);
        }
        CHECK(fs::file_size(*find_file_ignoring_case(*directory, "TERRDATA.TEX")) ==
              TerrainTextureIndex::size + textures.size() * TerrainTextureIndex::texture_bytes);

        struct Edges {
            std::vector<float> west, east, south, north;
        };
        std::vector<Edges> edges(Terrain::block_count);
        float lowest = 1.0e30F;
        float highest = -1.0e30F;
        std::size_t water_tiles = 0;
        std::size_t road_tiles = 0;
        std::size_t tiles_kept_fine = 0;
        std::size_t texture_of_other_ground = 0;
        std::size_t props = 0;
        std::size_t sprites = 0;
        std::set<std::int16_t> sprite_kinds;
        std::size_t wrong_highest = 0;
        std::size_t objects_outside_their_block = 0;
        std::size_t odd_objects = 0;
        std::size_t tiles_without_texture = 0;
        std::size_t dry_water_tiles = 0;
        std::size_t wet_tiles_without_water = 0;

        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            const auto grid = terrain.grid(block);
            for (const auto& point : grid.points) {
                lowest = std::min(lowest, point.height);
                highest = std::max(highest, point.height);
            }
            for (std::size_t i = 0; i < Terrain::points_per_side; ++i) {
                edges[block].west.push_back(grid.at(0, i).height);
                edges[block].east.push_back(grid.at(Terrain::cells_per_block, i).height);
                edges[block].south.push_back(grid.at(i, 0).height);
                edges[block].north.push_back(grid.at(i, Terrain::cells_per_block).height);
            }

            const auto tree = terrain.quadtree(block);
            for (std::size_t level = 0; level < TerrainQuadtree::level_count; ++level) {
                const std::size_t half = std::size_t{1} << level;
                for (std::size_t z = 0; z < TerrainQuadtree::nodes_per_side(level); ++z) {
                    for (std::size_t x = 0; x < TerrainQuadtree::nodes_per_side(level); ++x) {
                        float top = -1.0e30F;
                        for (std::size_t dz = 0; dz <= 2; ++dz) {
                            for (std::size_t dx = 0; dx <= 2; ++dx) {
                                top = std::max(top, grid.at((2 * x + dx) * half, (2 * z + dz) * half).height);
                            }
                        }
                        wrong_highest += tree.node(level, x, z).highest == top ? 0 : 1;
                    }
                }
            }
            for (std::size_t z = 0; z < TerrainQuadtree::tiles_per_side; ++z) {
                for (std::size_t x = 0; x < TerrainQuadtree::tiles_per_side; ++x) {
                    const auto& tile = tree.tile(x, z);
                    if (tile.texture >= textures.size()) {
                        ++tiles_without_texture;
                        continue;
                    }
                    texture_of_other_ground += tile.ground_of_texture() == textures[tile.texture].ground ? 0 : 1;
                    road_tiles += tile.road ? 1 : 0;
                    bool wet = false;
                    for (const std::size_t dz : {0, 2}) {
                        for (const std::size_t dx : {0, 2}) {
                            const auto& corner = grid.at(2 * x + dx, 2 * z + dz);
                            wet = wet || corner.water_height > corner.height;
                        }
                    }
                    water_tiles += tile.water ? 1 : 0;
                    dry_water_tiles += tile.water && !wet ? 1 : 0;
                    wet_tiles_without_water += wet && !tile.water ? 1 : 0;
                }
            }
            tiles_kept_fine += static_cast<std::size_t>(std::count(tree.always_tiles.begin(), tree.always_tiles.end(), true));

            const float west = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float south = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            for (const auto& object : terrain.objects(block)) {
                const auto& at = object.position;
                const bool inside = at.x >= west && at.x < west + Terrain::block_size && at.z >= south &&
                                    at.z < south + Terrain::block_size;
                objects_outside_their_block += inside ? 0 : 1;
                bool usual = object.angles.x == 0.0F && object.angles.z == 0.0F && object.scale > 0.25F &&
                             object.scale < 4.0F;
                if (object.kind == TerrainObject::Kind::Sprite) {
                    ++sprites;
                    sprite_kinds.insert(object.number);
                    usual = usual && at.y == 0.0F && object.angles.y == 0.0F && !object.marked;
                } else {
                    ++props;
                    usual = usual && object.angles.y >= 0.0F && object.angles.y < Terrain::angle_units_per_turn;
                }
                odd_objects += usual ? 0 : 1;
            }
        }

        CHECK(lowest == terrain.grid_header().lowest);
        CHECK(highest == terrain.grid_header().highest);
        CHECK(lowest == (steam ? -48748.01171875F : -45792.48046875F));
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            if (block % Terrain::blocks_per_side + 1 < Terrain::blocks_per_side) {
                CHECK(edges[block].east == edges[block + 1].west);
            }
            if (block + Terrain::blocks_per_side < Terrain::block_count) {
                CHECK(edges[block].north == edges[block + Terrain::blocks_per_side].south);
            }
        }
        CHECK(wrong_highest == 0);
        CHECK(water_tiles == 97423);
        CHECK(road_tiles == 12688);
        CHECK(tiles_kept_fine == 30909);
        // The water flag and the water heights are two things: the surface lies above the ground at a
        // corner of most flagged tiles and of few others.
        CHECK(dry_water_tiles < water_tiles / 8);
        CHECK(wet_tiles_without_water < 5000);
        // A few hundred tiles have a texture whose grounds are not theirs.
        CHECK(texture_of_other_ground < 1000);
        CHECK(tiles_without_texture == 0);
        CHECK(objects_outside_their_block == 0);
        // Sprites are unrotated and on the ground; props are rotated about the vertical axis only.
        CHECK(odd_objects == 0);
        CHECK(props == (steam ? 32040 : 37973));
        CHECK(sprites == (steam ? 1147148 : 1010990));
        CHECK(sprite_kinds == std::set<std::int16_t>{6, 8, 9, 10, 11, 12, 13, 14, 24, 25, 26, 27, 28});

        const auto placements = terrain.placements();
        REQUIRE(placements.size() == 910);
        std::map<TerrainPlacement::Kind, std::size_t> by_kind;
        for (std::size_t i = 0; i < placements.size(); ++i) {
            CAPTURE(i);
            const auto& placement = placements[i];
            ++by_kind[placement.kind];
            CHECK(placement.id == static_cast<std::int32_t>(i) + 1);
            CHECK((placement.flags & TerrainPlacement::Present) != 0);
            CHECK((placement.flags & ~0x23) == 0);
            CHECK(placement.saved_state == -1);
            CHECK(placement.position.x >= 0.0F);
            CHECK(placement.position.x < Terrain::block_size * Terrain::blocks_per_side);
            CHECK(placement.position.z >= 0.0F);
            CHECK(placement.position.z < Terrain::block_size * Terrain::blocks_per_side);
            if (placement.kind != TerrainPlacement::Kind::Monster) {
                CHECK(placement.spawn_option == 0);
                CHECK(placement.spawn_flags == 0);
            }
        }
        CHECK(by_kind[TerrainPlacement::Kind::Prop] == 809);
        CHECK(by_kind[TerrainPlacement::Kind::Item] == 6);
        CHECK(by_kind[TerrainPlacement::Kind::Monster] == 95);

        // A texture of one ground is that ground's bitmap, with the colours truncated to RGB565.
        const auto bitmap_folder = find_file_ignoring_case(root, "terrtex_tf");
        REQUIRE(bitmap_folder);
        const auto bitmap_path = find_file_ignoring_case(*bitmap_folder, "terraintexture91.bmp");
        REQUIRE(bitmap_path);
        const auto bitmap = read_file(*bitmap_path);
        const auto uniform = std::find_if(textures.begin(), textures.end(), [](const auto& entry) {
            return entry.ground == std::array<std::uint8_t, 4>{10, 10, 10, 10};
        });
        REQUIRE(uniform != textures.end());
        const auto texture = terrain.texture(static_cast<std::size_t>(uniform - textures.begin()));
        constexpr std::size_t bitmap_header = 54;
        constexpr std::size_t side = TerrainTextureIndex::texture_size;
        REQUIRE(bitmap.size() >= bitmap_header + side * side * 3);
        std::size_t other_pixels = 0;
        for (std::size_t y = 0; y < side; ++y) {
            for (std::size_t x = 0; x < side; ++x) {
                // A BMP stores its rows bottom-up.
                const auto* bgr = &bitmap[bitmap_header + ((side - 1 - y) * side + x) * 3];
                const auto word = static_cast<std::uint16_t>(((std::to_integer<unsigned>(bgr[2]) >> 3) << 11) |
                                                             ((std::to_integer<unsigned>(bgr[1]) >> 2) << 5) |
                                                             (std::to_integer<unsigned>(bgr[0]) >> 3));
                other_pixels += texture.pixels[y * side + x] == word ? 0 : 1;
            }
        }
        CHECK(other_pixels == 0);
    }
}

RELEASE_TEST_CASE("game data: every block of the overworld builds a ground mesh, with the game's roads, water and "
                  "noise") {
    using odl::terrain::GroundMesh;
    using odl::terrain::GroundPoint;
    const auto in_folder = [](const fs::path& root, std::string_view folder, std::string_view name) {
        const auto found = find_file_ignoring_case(root, folder);
        REQUIRE(found);
        const auto file = find_file_ignoring_case(*found, name);
        REQUIRE(file);
        return read_file(*file);
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);

        // Its dimensions divide a block's, so the noise of a point is the same counted from the
        // block's corner as from the corner of the blocks the game holds.
        const auto noise = read_indexed_bmp(in_folder(root, "terrmap", "RGBBUMPMAP.BMP"));
        CHECK(noise.width == 64);
        CHECK(noise.height == 64);
        const auto roads = AlTexture::parse(in_folder(root, "roadway", "roadway.al8"));
        CHECK(roads.frames.size() == TerrainQuadtree::road_pieces);
        CHECK(roads.width == 256);
        CHECK(roads.height == 256);

        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);
        const auto texture_count = terrain.textures().textures.size();
        std::size_t road_tiles = 0;
        std::size_t sheets = 0;
        std::size_t level_water_quads = 0;
        std::size_t out_of_place = 0;
        std::set<std::uint16_t> pieces;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            const auto quadtree = terrain.quadtree(block);
            const auto mesh = odl::terrain::build_ground(terrain.grid(block), quadtree, noise);
            REQUIRE(mesh.points.size() == Terrain::points_per_side * Terrain::points_per_side);
            REQUIRE(mesh.water.size() % GroundMesh::vertices_per_water_quad == 0);
            road_tiles += mesh.road_tiles;
            sheets += mesh.water.size() / GroundMesh::vertices_per_water_quad;
            for (std::size_t z = 0; z < TerrainQuadtree::tiles_per_side; ++z) {
                for (std::size_t x = 0; x < TerrainQuadtree::tiles_per_side; ++x) {
                    const auto& covered = mesh.tile(x, z);
                    const auto& tile = quadtree.tile(x, z);
                    const bool as_the_file = covered.texture == tile.texture && covered.texture < texture_count &&
                                             (covered.orientation & 7) ==
                                                 GroundPoint::orientation_of(tile.quarter_turns, tile.flipped);
                    out_of_place += as_the_file ? 0 : 1;
                    if (covered.road != GroundPoint::no_road) {
                        pieces.insert(covered.road);
                    }
                }
            }
            for (std::size_t sheet = 0; sheet < mesh.water.size(); sheet += GroundMesh::vertices_per_water_quad) {
                const float height = mesh.water[sheet].position.y;
                level_water_quads += std::all_of(mesh.water.begin() + static_cast<std::ptrdiff_t>(sheet),
                                                 mesh.water.begin() + static_cast<std::ptrdiff_t>(sheet + 4),
                                                 [height](const auto& corner) { return corner.position.y == height; })
                                    ? 1
                                    : 0;
            }
        }
        CHECK(road_tiles == 12688);
        CHECK(sheets == 97423);
        CHECK(out_of_place == 0);
        CHECK(pieces.size() == TerrainQuadtree::road_pieces);
        CHECK(*pieces.rbegin() == TerrainQuadtree::road_pieces - 1);
        // The water of the overworld slopes with the ground: hardly a water quad has its corners
        // at one height.
        CHECK(level_water_quads == (steam ? 615 : 0));
    }
}

RELEASE_TEST_CASE("game data: the imported scene rules have the rows that the triggers name") {
    using odl::data::SceneRules;
    // Event instructions that name a table row, with the index of the argument that names it.
    const std::map<std::uint16_t, std::size_t> door_sound{{EventScripts::OpenDoor, 3},   {EventScripts::ShutDoor, 3},
                                                          {EventScripts::OpenDoors, 4},  {EventScripts::ShutDoors, 4},
                                                          {EventScripts::MoveDoor, 6}, {EventScripts::RotateDoor, 4}};
    constexpr std::uint16_t pool = 39;
    constexpr std::uint16_t fire = 40;
    constexpr std::uint16_t beam = 103;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto rules = SceneRules::parse(read_file(imported_from(root) / SceneRules::file_name));
        CHECK(rules.pools.size() == 3);
        CHECK(rules.fires.size() == 6);
        CHECK(rules.beams.size() == 2);
        CHECK(rules.door_sounds.size() == (steam ? 6 : 90));
        CHECK(rules.chess.squares[0][1].z - rules.chess.squares[0][0].z == doctest::Approx(-2560.0F));

        const auto declarations = game_file(root, R"(events\.dcl)");
        const auto code = find_file_ignoring_case(declarations.parent_path(), "EVENTS.COD");
        REQUIRE(code.has_value());
        const auto events = EventScripts::parse(read_file(declarations), read_file(*code));
        std::set<std::int32_t> pools;
        std::set<std::int32_t> fires;
        std::set<std::int32_t> beams;
        std::set<std::int32_t> sounds;
        for (std::int32_t segment = 0; segment < 64; ++segment) {
            const auto scene = load_scene_slot(declarations.parent_path(), segment);
            for (const auto& trigger : scene.triggers.triggers) {
                const auto* event = events.find(trigger.event);
                if (event == nullptr) {
                    continue;
                }
                for (const auto& instruction : event->instructions) {
                    const auto value = [&](std::size_t argument) {
                        return static_cast<std::int32_t>(trigger.arguments.at(instruction.arguments.at(argument)));
                    };
                    if (instruction.opcode == pool) {
                        pools.insert(value(0));
                    } else if (instruction.opcode == fire) {
                        fires.insert(value(0));
                    } else if (instruction.opcode == beam) {
                        beams.insert(value(0));
                    } else if (const auto door = door_sound.find(instruction.opcode); door != door_sound.end()) {
                        sounds.insert(value(door->second));
                    }
                }
            }
        }
        CHECK(pools == std::set<std::int32_t>{1});
        CHECK(fires == std::set<std::int32_t>{1, 3, 4, 5});
        CHECK(beams == std::set<std::int32_t>{0, 1});
        CHECK(sounds == std::set<std::int32_t>{0, 1, 2, 3, 4, 5, 34});
    }
}

RELEASE_TEST_CASE("game data: the imported skills and spells are the ones that items and monsters name") {
    using odl::data::CharacterRules;
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    using odl::data::SpellRecipe;
    using odl::data::SpellTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto imported = imported_from(root);
        const auto rules = CharacterRules::parse(read_file(imported / CharacterRules::file_name));
        const auto spells = SpellTable::parse(read_file(imported / SpellTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        CHECK(rules.skills.size() == (steam ? 57 : 45));
        CHECK(rules.classes.size() == (steam ? 43 : 35));
        CHECK(spells.spells.size() == (steam ? 145 : 141));
        CHECK(spells.reagents.size() == (steam ? 27 : 36));
        CHECK(spells.stones.size() == (steam ? 0 : 24));

        const auto asks = std::count_if(rules.classes.begin(), rules.classes.end(), [](const auto& each) {
            return !each.least_skills.empty();
        });
        CHECK(asks == (steam ? 0 : 30));

        // The kit of a new member: every item of it exists in the game, and each of the four classes that a member
        // starts as adds a melee weapon to the common kit, which has none.
        const auto weapons_of = [&](const std::vector<odl::data::KitItem>& kit) {
            return std::count_if(kit.begin(), kit.end(), [&](const odl::data::KitItem& given) {
                REQUIRE(given.item >= 1);
                REQUIRE(given.item <= items.count());
                const auto& item = items.item(given.item);
                return item.category == ItemRecord::Weapon && item.kind == 0;
            });
        };
        CHECK(rules.kit.size() == 6);
        CHECK(weapons_of(rules.kit) == 0);
        for (std::size_t number = 0; number < rules.classes.size(); ++number) {
            CAPTURE(number);
            const bool starts = number >= 1 && number <= 4;
            CHECK(rules.classes[number].kit.empty() == !starts);
            CHECK((weapons_of(rules.classes[number].kit) >= 1) == starts);
            CHECK(rules.classes[number].takes_off.size() == (number == 1 ? 1 : 0));
        }

        for (std::size_t number = 1; number <= items.count(); ++number) {
            CAPTURE(number);
            const auto& item = items.item(number);
            CHECK(item.skill < rules.skills.size());
            if (item.use_effect == ItemRecord::AttackSpell || item.use_effect == ItemRecord::EnchantHeldWeapon ||
                item.use_effect == ItemRecord::OtherSpell) {
                CHECK(spells.find(item.use_parameter) != nullptr);
            }
        }
        const auto are_made_by = [&](const std::vector<SpellRecipe>& recipes, ItemRecord::Category category) {
            return std::all_of(recipes.begin(), recipes.end(), [&](const SpellRecipe& recipe) {
                const auto& item = items.item(recipe.item);
                return item.category == category && item.use_parameter == recipe.spell;
            });
        };
        CHECK(are_made_by(spells.reagents, ItemRecord::NetherSpell));
        CHECK(are_made_by(spells.stones, ItemRecord::RuneSpell));

        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        for (std::size_t number = 1; number <= monsters.count(); ++number) {
            CAPTURE(number);
            for (const auto spell : MonsterRecord::parse(monsters.record(number)).spells) {
                CHECK(spells.find(spell) != nullptr);
            }
        }
    }
}

TEST_CASE("game data: the imported encounters name monsters and levels of the game") {
    using odl::data::EncounterTable;
    using odl::data::SegmentTable;
    std::vector<EncounterTable> tables;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = EncounterTable::parse(read_file(imported / EncounterTable::file_name));
        const auto segments = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);

        // A spiral from the middle of the square outwards.
        CHECK(table.cell_order.front() == 12);
        for (std::size_t i = 1; i < table.cell_order.size(); ++i) {
            const int from = table.cell_order[i - 1];
            const int to = table.cell_order[i];
            CHECK(std::abs(from % 5 - to % 5) + std::abs(from / 5 - to / 5) == 1);
        }

        const auto has_place = [&](std::uint8_t segment, std::optional<std::uint8_t> level) {
            return !level || *level <= segments.segment(segment).levels.size();
        };
        REQUIRE(table.quiet_boxes.size() == 4);
        REQUIRE(table.empty_boxes.size() == 2);
        for (const auto* boxes : {&table.quiet_boxes, &table.empty_boxes}) {
            for (const auto& box : *boxes) {
                CHECK(has_place(box.segment, box.level));
                CHECK(segments.segment(box.segment).settings.has_value());
            }
        }
        CHECK(table.empty_boxes[1].segment == 45);
        CHECK(table.empty_boxes[1].level == 1);

        REQUIRE(table.tables.size() == 46);
        CHECK(table.levels.size() == 64);
        std::set<std::uint8_t> named(table.overworld.begin(), table.overworld.end());
        std::set<std::uint8_t> with_a_table;
        std::multiset<std::uint8_t> without_the_level;
        for (const auto& level : table.levels) {
            named.insert(level.table);
            if (level.table != 0) {
                with_a_table.insert(level.segment);
            }
            if (!has_place(level.segment, level.level)) {
                without_the_level.insert(level.segment);
            }
        }
        // The list names levels that the loader never reads.
        CHECK(without_the_level == std::multiset<std::uint8_t>{32, 33, 39, 39});
        // Four segments have encounters on but get no table from the loader: nothing spawns there.
        std::set<std::uint8_t> on_without_a_table;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            if (segments.segment(number).encounters.on && !with_a_table.contains(static_cast<std::uint8_t>(number))) {
                on_without_a_table.insert(static_cast<std::uint8_t>(number));
            }
        }
        CHECK(on_without_a_table == std::set<std::uint8_t>{1, 2, 3, 34});
        // Only an event assigns table 13 to a place.
        CHECK(named.size() == 45);
        CHECK(!named.contains(13));

        const auto is_a_monster = [&](std::uint16_t number) {
            return number < monsters.count() && !MonsterRecord::parse(monsters.record(number)).name.empty();
        };
        for (const auto number : named) {
            CAPTURE(int{number});
            // Three tables have nothing in them, for the places without creatures. Table 12 has no
            // common monster: six rolls in ten make nothing there.
            const bool empty = number == 0 || number == 2 || number == 3;
            for (const auto& row : table.tables[number]) {
                for (std::size_t column = 0; column < row.size(); ++column) {
                    const bool none = empty || (number == 12 && column == 0);
                    CHECK((row[column] == 0) == none);
                    CHECK((none || is_a_monster(row[column])));
                }
            }
        }
        for (const auto& water : table.water_tables) {
            for (const auto& row : water) {
                CHECK(std::all_of(row.begin(), row.end(), is_a_monster));
            }
        }
        // Outside its blocks, the overworld uses the table of its own entry.
        CHECK(table.table_at(0, std::nullopt, 17.0F * EncounterTable::block_size, 0.0F) == 1);
        tables.push_back(table);
    }
    if (tables.size() == 2) {
        // The Steam release has other monsters in five tables and nothing else changed.
        std::vector<std::size_t> changed;
        for (std::size_t number = 0; number < tables[0].tables.size(); ++number) {
            if (tables[0].tables[number] != tables[1].tables[number]) {
                changed.push_back(number);
            }
        }
        CHECK(changed == std::vector<std::size_t>{14, 15, 16, 17, 20});
        tables[1].tables = tables[0].tables;
        tables[1].source = tables[0].source;
        CHECK(tables[0] == tables[1]);
    }
}

TEST_CASE("game data: the imported sprite kinds name image files of the game and cover the terrain's sprites") {
    using odl::data::SpriteKind;
    using odl::data::SpriteKindTable;
    std::vector<SpriteKindTable> tables;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = SpriteKindTable::parse(read_file(imported / SpriteKindTable::file_name));
        REQUIRE(table.kinds.size() == (is_steam_edition(root) ? 43 : 30));
        CHECK(table.kind(0) == SpriteKind{"FERNA_256.BMP", 5.0F, 1.0F});
        CHECK(table.kind(9) == SpriteKind{"FLOWERSA.AL8", 768.0F, 0.35F});
        CHECK(table.kind(29) == SpriteKind{"TREANTA.AL8", 1024.0F, 1.0F});

        const auto folder = find_file_ignoring_case(root, "sprites");
        REQUIRE(folder);
        for (const auto& kind : table.kinds) {
            CAPTURE(kind.file);
            const auto image = find_file_ignoring_case(*folder, kind.file);
            REQUIRE(image);
            if (kind.file.ends_with(".AL8")) {
                const auto texture = AlTexture::parse(read_file(*image));
                CHECK(texture.frames.size() == 1);
                CHECK(texture.height >= texture.width);
            }
        }

        const auto terrain_directory = TerrainFiles::find(root);
        REQUIRE(terrain_directory);
        const TerrainFiles terrain(*terrain_directory);
        std::set<std::int16_t> used;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            for (const auto& object : terrain.objects(block)) {
                if (object.kind == TerrainObject::Kind::Sprite) {
                    used.insert(object.number);
                }
            }
        }
        for (const auto number : used) {
            CAPTURE(number);
            REQUIRE(number >= 0);
            const auto& kind = table.kind(static_cast<std::size_t>(number));
            CHECK(kind.file.ends_with(".AL8"));
            // Sizes in world units; the kinds with .BMP images have sizes of a few units.
            CHECK(kind.size >= 768.0F);
        }
        tables.push_back(table);
    }
    if (tables.size() == 2) {
        // The Steam release only adds kinds.
        CHECK(std::equal(tables[0].kinds.begin(), tables[0].kinds.end(), tables[1].kinds.begin()));
    }
}

RELEASE_TEST_CASE("game data: the imported models name files of the game and give the overworld's trees their leaves") {
    using odl::data::Model;
    using odl::data::ModelTable;
    using odl::data::SpriteKindTable;
    constexpr std::size_t prop_record_size = 64;
    constexpr std::size_t prop_model_offset = 0x16;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto table = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto sprites = SpriteKindTable::parse(read_file(imported / SpriteKindTable::file_name));
        REQUIRE(table.models.size() == (steam ? 575 : 564));
        CHECK(table.model(0) == Model{"", 8.0F, {}, {}, {}, {0.0F, 1.0F, 0.5F}});
        CHECK(table.model(18) == Model{"treeT2PineA.grn", 12.34F, {}, 21, 22, {0.0F, 1.0F, 0.33F}});
        const Model chest{"chest.grn",
                          7.34F,
                          {{100, "ChestReadyClosed.grn"}, {101, "ChestOpening.grn"}, {102, "ChestReadyOpen.grn"}},
                          {},
                          {},
                          {0.0F, 1.0F, 0.5F}};
        CHECK(table.model(32) == chest);
        CHECK(table.model(548) == Model{"TreePot.GR2", 5.5F, {}, 29, {}, {0.0F, 1.0F, 0.33F}});
        CHECK(table.model(133).light == odl::data::LightFactors{0.6F, 0.0F, 1.9F});
        // Most models have a diffuse light factor of 0.
        CHECK(std::ranges::count_if(table.models, [](const Model& model) { return model.light.diffuse != 0.0F; }) ==
              (steam ? 61 : 60));

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::set<std::string> files;
        for (const auto& entry : fs::directory_iterator(*folder)) {
            auto name = entry.path().filename().string();
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            files.insert(name);
        }
        const auto shipped = [&files](std::string_view name) {
            auto opened = ModelTable::opened_file(name);
            std::transform(opened.begin(), opened.end(), opened.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return files.contains(opened);
        };
        std::vector<std::size_t> models_without_file;
        std::size_t animations_without_file = 0;
        std::size_t with_leaves = 0;
        std::size_t with_second_leaves = 0;
        std::size_t leaves_without_texture = 0;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto& model = table.models[number];
            CAPTURE(number);
            REQUIRE(!model.file.empty());
            if (!shipped(model.file)) {
                models_without_file.push_back(number);
            }
            for (const auto& animation : model.animations) {
                animations_without_file += !shipped(animation.file);
            }
            with_leaves += model.leaves.has_value();
            with_second_leaves += model.second_leaves.has_value();
            for (const auto kind : {model.leaves, model.second_leaves}) {
                leaves_without_texture += kind && !sprites.kind(*kind).file.ends_with(".AL8");
            }
        }
        // The game cannot open model 388, whose name lacks an extension, and the Steam
        // release names eleven models it has no files for.
        std::vector<std::size_t> expected_without_file{388};
        for (std::size_t number = 564; number < table.models.size(); ++number) {
            expected_without_file.push_back(number);
        }
        CHECK(models_without_file == expected_without_file);
        CHECK(animations_without_file == 0);
        CHECK(with_leaves == (steam ? 27 : 15));
        CHECK(with_second_leaves == 1);
        CHECK(leaves_without_texture == 0);

        const auto props = load_table(root, R"(d6prop\.dat)", prop_record_size);
        const auto model_of_prop = [&](std::size_t prop) {
            ByteReader reader(props.record(prop));
            reader.seek(prop_model_offset);
            return reader.read<std::int16_t>();
        };
        for (std::size_t prop = 1; prop <= props.count(); ++prop) {
            CAPTURE(prop);
            const auto model = model_of_prop(prop);
            REQUIRE(model >= 0);
            REQUIRE(static_cast<std::size_t>(model) < table.models.size());
        }

        const auto terrain_directory = TerrainFiles::find(root);
        REQUIRE(terrain_directory);
        const TerrainFiles terrain(*terrain_directory);
        std::size_t placed = 0;
        std::size_t placed_with_leaves = 0;
        std::size_t placed_without_file = 0;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            for (const auto& object : terrain.objects(block)) {
                if (object.kind != TerrainObject::Kind::Prop) {
                    continue;
                }
                const auto prop = static_cast<std::size_t>(object.number);
                const auto& model = table.model(static_cast<std::size_t>(model_of_prop(prop)));
                ++placed;
                placed_with_leaves += model.leaves.has_value();
                placed_without_file += !shipped(model.file);
            }
        }
        CHECK(placed == (steam ? 32040 : 37973));
        CHECK(placed_with_leaves == (steam ? 10681 : 15766));
        CHECK(placed_without_file == 0);
    }
}

RELEASE_TEST_CASE("game data: the overworld's ground cover is made of every sprite of its blocks, placed on the "
                  "ground") {
    using odl::data::SpriteKindTable;
    using odl::terrain::Cover;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& rules = steam ? odl::terrain::steam_rules : odl::terrain::collectors_rules;
        const auto table = SpriteKindTable::parse(read_file(imported_from(root) / SpriteKindTable::file_name));
        const auto folder = find_file_ignoring_case(root, "sprites");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::map<std::size_t, std::pair<std::uint32_t, std::uint32_t>> sizes;
        const auto height_per_width = [&](std::size_t kind) -> std::optional<std::uint32_t> {
            auto found = sizes.find(kind);
            if (found == sizes.end()) {
                const auto file = find_file_ignoring_case(*folder, table.kind(kind).file);
                REQUIRE(file);
                const auto image = AlTexture::parse(read_file(*file)).frame_as_image(0);
                found = sizes.emplace(kind, std::pair{image.width, image.height}).first;
            }
            return found->second.second / found->second.first;
        };
        const odl::terrain::ShadeAt everywhere = [](std::int32_t, std::int32_t) {
            return std::optional<std::uint8_t>(255);
        };

        std::size_t sprites = 0;
        std::size_t mirrored = 0;
        std::size_t max_per_cell = 0;
        std::size_t blocks_with_cover = 0;
        float widest = 0.0F;
        float highest = 0.0F;
        std::set<std::uint16_t> kinds;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const auto grid = terrain.grid(block);
            const auto objects = terrain.objects(block);
            const auto cover = odl::terrain::cover_of(objects, block, grid, {table.kinds, height_per_width}, everywhere,
                                                      rules);
            CHECK(cover.refused == 0);
            CHECK(cover.without_texture == 0);
            sprites += cover.sprites.size();
            blocks_with_cover += cover.sprites.empty() ? 0 : 1;
            const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            std::map<std::pair<int, int>, std::size_t> by_square;
            auto made = cover.sprites.begin();
            for (const auto& object : objects) {
                if (object.kind != TerrainObject::Kind::Sprite) {
                    continue;
                }
                REQUIRE(made != cover.sprites.end());
                const auto& sprite = *made++;
                kinds.insert(sprite.kind);
                mirrored += sprite.mirrored ? 1 : 0;
                widest = std::max(widest, sprite.width);
                highest = std::max(highest, sprite.height);
                // The file leaves the height of every sprite to the game.
                CHECK(object.position.y == 0.0F);
                CHECK(sprite.width > 0.0F);
                CHECK(sprite.height >= sprite.width);
                const float ground =
                    odl::terrain::height_at(grid, sprite.position.x - corner_x, sprite.position.z - corner_z);
                CHECK(sprite.position.y == ground + sprite.height * 0.5F);
                const auto square = std::pair{static_cast<int>(sprite.position.x / Cover::cell_size),
                                              static_cast<int>(sprite.position.z / Cover::cell_size)};
                max_per_cell = std::max(max_per_cell, ++by_square[square]);
            }
            CHECK(made == cover.sprites.end());
        }
        CHECK(sprites == (steam ? 1147148 : 1010990));
        CHECK(blocks_with_cover == (steam ? 235 : 236));
        // Fewer than the release lets a cell hold, and on Steam more than the other release would.
        CHECK(max_per_cell == (steam ? 65 : 43));
        CHECK(max_per_cell <= rules.cover_per_cell);
        CHECK(mirrored * 2 > sprites * 9 / 10);
        CHECK(mirrored * 2 < sprites);
        CHECK(widest <= 2048.0F);
        CHECK(highest <= 2048.0F);
        CHECK(kinds == std::set<std::uint16_t>{6, 8, 9, 10, 11, 12, 13, 14, 24, 25, 26, 27, 28});
        for (const auto kind : kinds) {
            CAPTURE(kind);
            const auto& [width, height] = sizes.at(kind);
            if (kind == 9 || kind == 10) {
                CHECK(height == 2 * width);
            } else if (kind == 26) {
                // Not twice as high as wide by five rows, so the game makes its sprites as high as wide.
                CHECK(width == 128);
                CHECK(height == 251);
            } else {
                CHECK(height == width);
            }
            CHECK(table.kind(kind).sway > 0.0F);
            CHECK(table.kind(kind).sway <= 1.0F);
        }
    }
}

RELEASE_TEST_CASE("game data: every prop of the overworld's scenery is made, placed on the ground or sunk into it") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    using odl::terrain::ShadeAt;
    constexpr std::size_t large_bush = 17;
    constexpr std::size_t cells = Terrain::blocks_per_side * Terrain::cells_per_block;
    constexpr std::array<float, 3> white{255.0F, 255.0F, 255.0F};
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::vector<TerrainGrid> grids;
        std::vector<std::uint8_t> shades(cells * cells);
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            grids.push_back(terrain.grid(block));
            const auto first_x = block % Terrain::blocks_per_side * Terrain::cells_per_block;
            const auto first_z = block / Terrain::blocks_per_side * Terrain::cells_per_block;
            for (std::size_t z = 0; z < Terrain::cells_per_block; ++z) {
                for (std::size_t x = 0; x < Terrain::cells_per_block; ++x) {
                    shades[(first_z + z) * cells + first_x + x] = grids.back().at(x, z).shade;
                }
            }
        }
        const ShadeAt shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
            const auto last = static_cast<std::int32_t>(cells) - 1;
            if (x < 0 || z < 0 || x > last || z > last) {
                return std::nullopt;
            }
            return shades[static_cast<std::size_t>(z) * cells + static_cast<std::size_t>(x)];
        };
        std::map<std::size_t, std::vector<Vec3>> bounds_vertices;
        const auto measure = [&](std::size_t model) -> const std::vector<Vec3>* {
            auto found = bounds_vertices.find(model);
            if (found == bounds_vertices.end()) {
                const auto drawable = prop_drawable(*folder, models, model);
                auto vertices = odl::level::bounds_vertices(drawable, drawable.initial_pose());
                found = bounds_vertices.emplace(model, std::move(vertices)).first;
            }
            return &found->second;
        };

        const auto lights = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const odl::terrain::SceneryTables tables{kinds,
                                                 models,
                                                 measure,
                                                 lights.outdoors_lit_by_their_models,
                                                 lights.outdoors_without_highlight,
                                                 &lights,
                                                 [](std::size_t, std::string_view) { return std::optional<Vec3>(); }};
        std::size_t props = 0;
        std::size_t set_on_the_ground = 0;
        std::size_t without_highlight = 0;
        std::size_t widened = 0;
        std::size_t at_half_scale = 0;
        float least_sunk = std::numeric_limits<float>::max();
        float least_light = 1.0F;
        std::set<std::size_t> kinds_placed;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const auto objects = terrain.objects(block);
            const auto scenery =
                odl::terrain::scenery_of(objects, block, grids[block], tables, shade_at,
                                         steam ? odl::terrain::steam_rules : odl::terrain::collectors_rules);
            CHECK(scenery.refused == 0);
            CHECK(scenery.without_model == 0);
            // Nothing of the scenery carries a light, or is lit by the numbers of its model.
            CHECK(scenery.lights.empty());
            props += scenery.props.size();
            const Vec3 corner{static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size, 0.0F,
                              static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size};
            auto made = scenery.props.begin();
            for (const auto& object : objects) {
                if (object.kind != TerrainObject::Kind::Prop) {
                    continue;
                }
                const auto& prop = *made++;
                kinds_placed.insert(prop.kind);
                widened += prop.widening > 1.0F;
                at_half_scale += object.scale != 0.5F &&
                                 prop.transform == odl::model::world_transform(prop.position, object.angles,
                                                                               models.models[prop.model].scale * 0.5F);
                const float ground = odl::terrain::height_at(grids[block], object.position.x - corner.x,
                                                             object.position.z - corner.z);
                if (object.position.y == 0.0F) {
                    ++set_on_the_ground;
                    CHECK(prop.position.y == ground);
                } else {
                    CHECK(prop.position.y == object.position.y);
                    least_sunk = std::min(least_sunk, ground - object.position.y);
                }
                CHECK(prop.radius > 0.0F);
                if (prop.kind == large_bush) {
                    CHECK(prop.radius == 8192.0F);
                }
                CHECK_FALSE(prop.factors.has_value());
                without_highlight += prop.without_highlight;
                // The ground under the centre of its bounding sphere, where that is over its block.
                const float under_x = prop.centre.x - corner.x;
                const float under_z = prop.centre.z - corner.z;
                if (under_x >= 0.0F && under_z >= 0.0F && under_x < Terrain::block_size &&
                    under_z < Terrain::block_size) {
                    CHECK(prop.ground == odl::terrain::height_at(grids[block], under_x, under_z));
                }
                const auto sun = odl::terrain::sunlight(odl::terrain::collectors_rules, white, 12.0F, prop.centre,
                                                        prop.radius, prop.shade, {1.0F, 0.0F, 0.0F});
                const float away = std::hypot(sun.position.x - prop.centre.x, sun.position.y - prop.centre.y,
                                              sun.position.z - prop.centre.z);
                least_light = std::min(least_light, 1.0F - away / sun.range);
            }
        }
        CHECK(props == (steam ? 32040 : 37973));
        CHECK(set_on_the_ground == (steam ? 17652 : 19222));
        // Of kinds that a light with a specular highlight gives none.
        CHECK(without_highlight == (steam ? 10828 : 15906));
        CHECK(least_sunk == doctest::Approx(128.0F).epsilon(0.001));
        // The Steam release's trees are larger, and so wider. Its one place has a fern and a tree.
        CHECK(widened == (steam ? 5766 : 0));
        CHECK(at_half_scale == (steam ? 2 : 0));
        CHECK(kinds_placed.size() == 36);
        CHECK(bounds_vertices.size() == 36);
        // Nothing of the scenery plays an animation.
        CHECK(std::ranges::all_of(bounds_vertices, [&](const auto& model) {
            return models.models[model.first].animations.empty();
        }));
        // Sunlight reaches the centre of every prop, the small ones least.
        CHECK(least_light == doctest::Approx(0.46).epsilon(0.03));
    }
}

RELEASE_TEST_CASE("game data: the props placed on the overworld are made in the blocks containing them, at their own "
                  "height") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::formats::TerrainPlacement;
    using odl::model::Drawable;
    using odl::terrain::ShadeAt;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto lights = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::vector<TerrainGrid> grids;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            grids.push_back(terrain.grid(block));
        }
        const ShadeAt shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
            constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
            constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);
            if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
                return std::nullopt;
            }
            return grids[static_cast<std::size_t>(z / cells * side + x / cells)]
                .at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells))
                .shade;
        };
        std::map<std::size_t, std::vector<Vec3>> bounds_vertices;
        std::size_t models_with_animations = 0;
        std::size_t models_that_move = 0;
        const auto measure = [&](std::size_t model) -> const std::vector<Vec3>* {
            auto found = bounds_vertices.find(model);
            if (found == bounds_vertices.end()) {
                const auto drawable = prop_drawable(*folder, models, model);
                models_with_animations += !models.models[model].animations.empty();
                models_that_move += drawable.animation && !drawable.animation->still();
                auto vertices = odl::level::bounds_vertices(drawable, drawable.initial_pose());
                found = bounds_vertices.emplace(model, std::move(vertices)).first;
            }
            return &found->second;
        };

        const auto placements = terrain.placements();
        CHECK(odl::terrain::BlockSource::reading(terrain).placements == placements);
        std::multiset<std::array<float, 3>> to_make;
        for (const auto& placement : placements) {
            if (placement.kind == TerrainPlacement::Kind::Prop && (placement.flags & TerrainPlacement::Present) != 0 &&
                (placement.flags & TerrainPlacement::Gone) == 0) {
                to_make.insert({placement.position.x, placement.position.y, placement.position.z});
            }
        }
        CHECK(to_make.size() == 809);

        std::map<std::pair<std::size_t, std::string>, std::optional<Vec3>> bones;
        const auto bone_position = [&](std::size_t model, std::string_view bone) {
            auto found = bones.find({model, std::string(bone)});
            if (found == bones.end()) {
                const auto drawable = prop_drawable(*folder, models, model);
                found = bones.emplace(std::pair(model, std::string(bone)),
                                      drawable.bone_position(drawable.initial_pose(), bone)).first;
            }
            return found->second;
        };
        const odl::terrain::SceneryTables tables{kinds,
                                                 models,
                                                 measure,
                                                 lights.outdoors_lit_by_their_models,
                                                 lights.outdoors_without_highlight,
                                                 &lights,
                                                 bone_position};
        std::multiset<std::array<float, 3>> made;
        std::size_t carried = 0;
        std::size_t emitters = 0;
        std::size_t blocks_with_lights = 0;
        std::size_t without_highlight = 0;
        float shortest_range = std::numeric_limits<float>::max();
        float longest_range = 0.0F;
        float farthest_from_its_block = 0.0F;
        std::size_t switched_off = 0;
        std::size_t blocks_with_some = 0;
        std::size_t lit_by_their_models = 0;
        std::size_t under_the_ground = 0;
        std::size_t large = 0;
        float highest = 0.0F;
        float deepest = 0.0F;
        std::set<std::uint16_t> kinds_made;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const auto placed = odl::terrain::placed_scenery_of(placements, block, grids[block], tables, shade_at);
            CHECK(placed.refused == 0);
            CHECK(placed.without_model == 0);
            switched_off += placed.switched_off;
            blocks_with_some += !placed.props.empty();
            const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            carried += placed.lights.size();
            emitters += placed.emitters.size();
            blocks_with_lights += !placed.lights.empty();
            for (const auto& light : placed.lights) {
                shortest_range = std::min(shortest_range, light.range);
                longest_range = std::max(longest_range, light.range);
                CHECK_FALSE(light.special);
                const float outside_x = std::max({corner_x - light.position.x,
                                                  light.position.x - corner_x - Terrain::block_size, 0.0F});
                const float outside_z = std::max({corner_z - light.position.z,
                                                  light.position.z - corner_z - Terrain::block_size, 0.0F});
                farthest_from_its_block = std::max({farthest_from_its_block, outside_x, outside_z});
            }
            for (const auto& prop : placed.props) {
                made.insert({prop.position.x, prop.position.y, prop.position.z});
                kinds_made.insert(prop.kind);
                CHECK(prop.radius > 0.0F);
                large += prop.radius >= 4096.0F;
                const float over = prop.position.y - odl::terrain::height_at(grids[block], prop.position.x - corner_x,
                                                                             prop.position.z - corner_z);
                under_the_ground += over < 0.0F;
                highest = std::max(highest, over);
                deepest = std::min(deepest, over);
                if (prop.factors) {
                    ++lit_by_their_models;
                    // The pieces of one town's wall and gates, which have no specular highlight.
                    CHECK(*prop.factors == odl::data::LightFactors{1.33F, 0.0F, 0.5F});
                }
                without_highlight += prop.without_highlight;
            }
        }
        CHECK(switched_off == 5);
        CHECK(made.size() == 804);
        // Each is made once, where the file has it: none is left to the game to set on the ground.
        CHECK(std::ranges::includes(to_make, made));
        CHECK(blocks_with_some == 124);
        CHECK(kinds_made.size() == 206);
        CHECK(bounds_vertices.size() == 205);
        CHECK(models_with_animations == 15);
        // The models that their starting animation moves.
        CHECK(models_that_move == 10);
        CHECK(lit_by_their_models == 38);
        // The lights that the props carry: the Steam release has its camp fires besides.
        CHECK(carried == (steam ? 109 : 89));
        CHECK(emitters == 112);
        CHECK(blocks_with_lights == (steam ? 39 : 24));
        CHECK(shortest_range == 2560.0F);
        CHECK(longest_range == 8192.0F);
        CHECK(farthest_from_its_block == 0.0F);
        // The bones of the lights and of the emitters, by model.
        CHECK(bones.size() == (steam ? 12 : 11));
        CHECK(std::ranges::none_of(bones, [](const auto& bone) { return !bone.second; }));
        CHECK(without_highlight == 31);
        // Buildings stand with their feet in the ground, which is not the same in the two releases,
        // and what is in them stands on their floors.
        CHECK(under_the_ground == (steam ? 521 : 512));
        CHECK(highest == doctest::Approx(steam ? 19372.0F : 19167.5F).epsilon(0.001));
        CHECK(deepest == doctest::Approx(steam ? -8409.3F : -7990.1F).epsilon(0.001));
        // Those with a bounding sphere of 4096 world units or more in radius, which the game
        // draws from farther off.
        CHECK(large == 378);
    }
}

RELEASE_TEST_CASE("game data: the imported body types name files of the game and cover the body types of its "
                  "monsters") {
    using odl::data::BodyType;
    using odl::data::BodyTable;
    using odl::data::ModelTable;
    // Earlier records do not belong to this game, and their body types index another table.
    constexpr std::size_t first_monster_of_the_game = 385;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = BodyTable::parse(read_file(imported / BodyTable::file_name));
        REQUIRE(table.body_types.size() == 162);
        REQUIRE(table.style_sets.size() == 7);
        CHECK(table.body_type(2) == BodyType{});
        CHECK(table.body_type(41).model.file == "WOLF_basemodel.grn");
        CHECK(table.body_type(41).model.scale == 7.6F);
        CHECK(table.body_type(79).model.leaves == 29);
        CHECK(table.body_type(162) == table.body_type(0));

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::set<std::string> files;
        for (const auto& entry : fs::directory_iterator(*folder)) {
            auto name = entry.path().filename().string();
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            files.insert(name);
        }
        const auto shipped = [&files](std::string_view name) {
            auto opened = ModelTable::opened_file(name);
            std::transform(opened.begin(), opened.end(), opened.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return files.contains(opened);
        };
        std::vector<std::size_t> without_model;
        std::vector<std::size_t> without_file;
        std::vector<std::size_t> without_an_animation;
        std::size_t set_up_in_a_style = 0;
        for (std::size_t number = 0; number < table.body_types.size(); ++number) {
            const auto& body_type = table.body_types[number];
            CAPTURE(number);
            if (body_type.model.file.empty()) {
                without_model.push_back(number);
                continue;
            }
            if (!shipped(body_type.model.file)) {
                without_file.push_back(number);
            }
            const auto& animations = body_type.model.animations;
            // A new creature plays the animation with the number 0.
            REQUIRE(!animations.empty());
            CHECK(animations.front().number == 0);
            if (!std::all_of(animations.begin(), animations.end(),
                             [&](const auto& animation) { return shipped(animation.file); })) {
                without_an_animation.push_back(number);
            }
            set_up_in_a_style += body_type.style.has_value();
        }
        // No monster of the game has one of these body types.
        CHECK(without_model == std::vector<std::size_t>{2, 12, 13, 127});
        CHECK(without_file == std::vector<std::size_t>{3, 4, 5});
        CHECK(without_an_animation == std::vector<std::size_t>{3, 4, 5, 6});
        CHECK(set_up_in_a_style == 42);

        for (const auto& set : table.style_sets) {
            for (const auto& style : set) {
                // Every style has its own stance with the weapon in hand.
                REQUIRE(!style.empty());
                CHECK(style.front().number == 9);
                CHECK(std::all_of(style.begin(), style.end(), [&](const auto& animation) { return shipped(animation.file); }));
            }
        }

        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        std::set<std::int16_t> body_types_of_monsters;
        for (std::size_t number = first_monster_of_the_game; number <= monsters.count(); ++number) {
            CAPTURE(number);
            const auto body_type = MonsterRecord::parse(monsters.record(number)).body_type;
            REQUIRE(body_type > 0);
            REQUIRE(static_cast<std::size_t>(body_type) < table.body_types.size());
            CHECK(shipped(table.body_type(static_cast<std::size_t>(body_type)).model.file));
            body_types_of_monsters.insert(body_type);
        }
        CHECK(body_types_of_monsters.size() == 139);
    }
}

RELEASE_TEST_CASE("game data: the body types' animations bind to the models they are played on") {
    using odl::data::BodyTable;
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::size_t played = 0;
        std::size_t without_tracks = 0;
        // Every sixteenth body type, with the animations of the style it is set up in.
        for (std::size_t number = 9; number < table.body_types.size(); number += 16) {
            const auto& body_type = table.body_types[number];
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(body_type.model.file));
            if (!file) {
                continue;
            }
            CAPTURE(number);
            const auto scene = Gr2Scene::parse(read_file(*file));
            REQUIRE(!scene.models.empty());
            const auto model = odl::model::Drawable::build(scene, {}, [](std::string_view) { return std::nullopt; }).models.at(0);
            for (const auto& animation : table.animations(body_type, body_type.style)) {
                const auto animation_file = find_file_ignoring_case(*folder, ModelTable::opened_file(animation.file));
                REQUIRE(animation_file);
                CAPTURE(animation.file);
                const auto bound = odl::model::Animation::bind(Gr2Scene::parse(read_file(*animation_file)), 0, model);
                ++played;
                without_tracks += !bound.has_value();
                if (bound) {
                    CHECK(bound->duration > 0.0F);
                    CHECK(bound->local_pose(model, bound->duration / 2).size() == model.bones.size());
                }
            }
        }
        CHECK(played == 264);
        CHECK(without_tracks == 0);
    }
}

RELEASE_TEST_CASE("game data: the imported actions play animations that body types have, but for a few") {
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    using Way = ActionTable::Way;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        std::set<std::uint8_t> known;
        for (const auto& body_type : bodies.body_types) {
            for (std::uint8_t style = 0; style < BodyTable::style_count; ++style) {
                for (const auto& animation : bodies.animations(body_type, style)) {
                    known.insert(animation.number);
                }
            }
        }

        CHECK(table.actions.size() == (is_steam_edition(root) ? 169 : 167));
        std::map<Way, std::size_t> ways;
        std::size_t mirrored = 0;
        std::size_t with_exceptions = 0;
        std::set<std::uint8_t> missing;
        std::vector<std::size_t> by_chance;
        for (std::size_t number = 0; number < table.actions.size(); ++number) {
            const auto& action = table.actions[number];
            if (action.plays.empty()) {
                continue;
            }
            ++ways[action.plays.front().way];
            mirrored += action.plays.front().mirrored != action.plays.front().animation;
            with_exceptions += !action.exceptions.empty();
            if (action.plays.size() > 1) {
                by_chance.push_back(number);
            }
            for (const auto& play : action.plays) {
                for (const auto& animation : {play.animation, play.mirrored, play.next}) {
                    if (animation && !known.contains(*animation)) {
                        missing.insert(*animation);
                    }
                }
            }
        }
        CHECK(ways == std::map<Way, std::size_t>{{Way::Loop, is_steam_edition(root) ? 38 : 36},
                                                 {Way::Once, 74}, {Way::Over, 39}, {Way::Held, 3}});
        CHECK(mirrored == 8);
        CHECK(with_exceptions == 19);
        CHECK(by_chance == std::vector<std::size_t>{12});
        // The game asks for a few animations that no body type has a file for.
        CHECK(missing.size() == 14);
        // Every body type stands by using its stance.
        CHECK(table.plays(odl::level::creature_action::stand, 0).at(0).way == Way::Loop);
        CHECK_FALSE(table.plays(odl::level::creature_action::stand, 0).at(0).animation);
        CHECK(table.plays(odl::level::creature_action::walk, 0).at(0).animation == 1);
    }
}

RELEASE_TEST_CASE("game data: a creature goes from one action into the next without a jump, and lies dead in the end") {
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    using odl::data::ModelTable;
    using odl::model::Playback;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        constexpr std::size_t wolf = 41;
        const auto& body_type = bodies.body_type(wolf);
        const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(body_type.model.file));
        REQUIRE(file);
        const auto drawable = odl::model::Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
        const auto set = odl::model::AnimationSet::of(body_type.model, drawable.models.at(0), scenes_of(*folder));

        // The maximum distance that a vertex moves within a sixtieth of a second.
        const auto farthest_step = [&](const ActionTable& actions, Playback& playback) {
            constexpr double frame = 1.0 / 60.0;
            const odl::simulation::Performer creature{wolf, false, odl::simulation::creature_stance::at_ease};
            float farthest = 0.0F;
            std::vector<odl::model::Vertex> before;
            double now = 0.0;
            // Standing, walking, a leap at someone, being hit and dying.
            for (const std::size_t action : {0, 1, 41, 11, 12}) {
                REQUIRE(odl::simulation::act(playback, set, actions, action, creature, now));
                for (int i = 0; i < 40; ++i, now += frame) {
                    odl::simulation::update(playback, set, actions, creature, now);
                    auto vertices = drawable.skinned_vertices(odl::model::pose_at(drawable, set, playback, now), 0);
                    for (std::size_t v = 0; v < before.size(); ++v) {
                        const auto& from = before[v].position;
                        const auto& to = vertices[v].position;
                        farthest = std::max(farthest, std::hypot(to.x - from.x, to.y - from.y, to.z - from.z));
                    }
                    before = std::move(vertices);
                }
            }
            odl::simulation::update(playback, set, actions, creature, now + 60.0);
            return farthest;
        };
        Playback playback;
        const float eased = farthest_step(table, playback);
        auto cut = table;
        for (auto& action : cut.actions) {
            for (auto& play : action.plays) {
                play.ease = play.next_ease = 0.0F;
            }
        }
        Playback without_easing;
        const float jump = farthest_step(cut, without_easing);
        CHECK(eased < jump / 3.0F);
        REQUIRE(playback.layers.size() == 1);
        CHECK(int{playback.layers[0].number} == 55);
        CHECK(playback.holds_still(set));
    }
}

RELEASE_TEST_CASE("game data: the Granny files decompress to meshes, skeletons and curves that make sense") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        auto files = files_matching(root, R"(.*\.gr2)");
        std::sort(files.begin(), files.end());
        CHECK(files.size() == (is_steam_edition(root) ? 4974 : 4965));

        std::map<Gr2File::Compression, std::size_t> sections;
        std::size_t meshes = 0;
        std::size_t curves = 0;
        float largest_coordinate = 0;
        float longest_normal = 0;
        bool numbers_are_finite = true;
        bool curves_fit_their_knots = true;
        const auto measure = [&](float value) {
            numbers_are_finite &= std::isfinite(value);
            return std::abs(value);
        };
        const auto check_curve = [&](const Gr2Scene::Curve& curve, std::size_t dimensions) {
            ++curves;
            curves_fit_their_knots &= curve.control_points.size() == curve.knots.size() * dimensions &&
                                      std::is_sorted(curve.knots.begin(), curve.knots.end()) &&
                                      curve.degree >= 0 && curve.degree <= 3;
            for (const float number : curve.control_points) {
                measure(number);
            }
        };

        constexpr std::size_t every = 16;
        for (std::size_t i = 0; i < files.size(); i += every) {
            CAPTURE(files[i].string());
            const auto bytes = read_file(files[i]);
            REQUIRE(Gr2File::checksum(bytes) == Gr2File::stored_checksum(bytes));
            const auto file = Gr2File::parse(bytes);
            for (const auto& section : file.sections) {
                sections[section.compression] += !section.data.empty();
            }
            const auto scene = Gr2Scene::read(file);
            meshes += scene.meshes.size();
            for (const auto& mesh : scene.meshes) {
                REQUIRE((mesh.normals.empty() || mesh.normals.size() == mesh.positions.size()));
                REQUIRE((mesh.texture_coordinates.empty() || mesh.texture_coordinates.size() == mesh.positions.size()));
                REQUIRE(mesh.bone_weights.size() == mesh.positions.size() * mesh.weights_per_vertex);
                for (const auto& position : mesh.positions) {
                    largest_coordinate = std::max({largest_coordinate, measure(position.x), measure(position.y),
                                                   measure(position.z)});
                }
                for (const auto& normal : mesh.normals) {
                    longest_normal = std::max(longest_normal, measure(std::hypot(normal.x, normal.y, normal.z)));
                }
                for (const auto& coordinates : mesh.texture_coordinates) {
                    measure(coordinates[0]);
                    measure(coordinates[1]);
                }
            }
            for (const auto& skeleton : scene.skeletons) {
                for (const auto& bone : skeleton.bones) {
                    for (const float number : bone.inverse_world) {
                        measure(number);
                    }
                }
            }
            for (const auto& group : scene.track_groups) {
                for (const auto& track : group.transform_tracks) {
                    check_curve(track.position, 3);
                    check_curve(track.orientation, 4);
                    check_curve(track.scale_shear, 9);
                }
            }
        }
        CHECK(sections[Gr2File::Compression::None] > 100);
        CHECK(sections[Gr2File::Compression::Oodle0] > 500);
        CHECK(sections[Gr2File::Compression::Oodle1] > 200);
        CHECK(meshes > 500);
        CHECK(curves > 40000);
        CHECK(numbers_are_finite);
        CHECK(curves_fit_their_knots);
        CHECK(largest_coordinate < 5000.0F);
        CHECK(longest_normal < 1.001F);
    }
}

RELEASE_TEST_CASE("game data: the textures of the Granny files decompress to images") {
    // Granny's own library decompresses these to the same pixels.
    struct Known {
        const char* file;
        std::size_t texture;
        std::uint32_t width;
        std::uint32_t height;
        bool alpha;
        std::uint64_t pixels;
    };
    const std::array<Known, 8> known{{
        {"4HeadSpinnerA_Basemodel.GR2", 1, 64, 256, true, 0xEF6C5242D22E3DF2},
        {"4HeadSpinnerA_Basemodel.GR2", 4, 256, 128, false, 0xB7D580686807D492},
        {"AD_Bridge_WholeB.GR2", 0, 512, 128, true, 0x9CAA6314F1297655},
        {"Activator_ElvenArin_On.GR2", 1, 128, 32, false, 0x71B7D8E9929BE00E},
        {"BushT2LargeA.GR2", 0, 8, 8, false, 0xC6ECA08EBDFAB925},
        {"Candle_celesA.GR2", 1, 16, 64, true, 0x9CE27A630CC812D3},
        {"Scorab_basemodel.GR2", 0, 64, 64, true, 0xC1111A50936B2D0F},
        {"ring_talendor.GR2", 0, 128, 32, false, 0x880DC8941CD8DFFD},
    }};
    const auto fnv1a = [](std::span<const std::byte> bytes) {
        std::uint64_t hash = 0xCBF29CE484222325;
        for (const std::byte byte : bytes) {
            hash = (hash ^ std::to_integer<std::uint64_t>(byte)) * 0x100000001B3;
        }
        return hash;
    };

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        for (const auto& image : known) {
            CAPTURE(image.file);
            CAPTURE(image.texture);
            const auto path = find_file_ignoring_case(root / "grn_model", image.file);
            REQUIRE(path);
            const auto scene = Gr2Scene::parse(read_file(*path));
            REQUIRE(image.texture < scene.textures.size());
            const auto& texture = scene.textures[image.texture];
            CHECK(texture.width == image.width);
            CHECK(texture.height == image.height);
            CHECK(texture.has_alpha() == image.alpha);
            CHECK(fnv1a(texture.rgba()) == image.pixels);
        }

        auto files = files_matching(root / "grn_model", R"(.*\.gr2)");
        std::sort(files.begin(), files.end());
        std::map<std::int32_t, std::size_t> images;
        std::size_t named_only = 0;
        bool opaque_where_without_alpha = true;
        constexpr std::size_t every = 16;
        for (std::size_t i = 0; i < files.size(); i += every) {
            CAPTURE(files[i].string());
            const auto scene = Gr2Scene::parse(read_file(files[i]));
            for (const auto& texture : scene.textures) {
                if (!texture.has_pixels()) {
                    ++named_only;
                    continue;
                }
                const auto pixels = texture.rgba();
                REQUIRE(pixels.size() == std::size_t{texture.width} * texture.height * 4);
                ++images[texture.encoding];
                if (!texture.has_alpha()) {
                    for (std::size_t at = 3; at < pixels.size(); at += 4) {
                        opaque_where_without_alpha &= pixels[at] == std::byte{0xFF};
                    }
                }
            }
        }
        CHECK(images[Gr2Scene::Texture::bink_encoding] > 250);
        CHECK(named_only > 50);
        CHECK(opaque_where_without_alpha);

        // The only textures that are not compressed.
        const auto shack = find_file_ignoring_case(root / "grn_model", "ShackA.GR2");
        REQUIRE(shack);
        std::size_t plain = 0;
        for (const auto& texture : Gr2Scene::parse(read_file(*shack)).textures) {
            if (texture.encoding == Gr2Scene::Texture::raw_encoding && texture.has_pixels()) {
                ++plain;
                CHECK(texture.rgba().size() == std::size_t{texture.width} * texture.height * 4);
            }
        }
        CHECK(plain == 8);
    }
}

RELEASE_TEST_CASE("game data: the imported texture rules read the names of the textures in the Granny files") {
    using odl::data::TextureRules;
    using odl::data::TextureTraits;
    constexpr std::uint8_t masked = TextureTraits::AlphaTested;
    constexpr std::uint8_t blended = TextureTraits::AlphaBlended;
    constexpr std::uint8_t double_sided = TextureTraits::DoubleSided;
    constexpr std::uint8_t unlit = TextureTraits::Unlit;
    struct Known {
        const char* file;
        std::size_t texture;
        TextureTraits traits;
    };
    const std::array<Known, 8> known{{
        {"SR_skysphere.GR2", 0, {blended, 3, 0}},
        {"SR_skysphere.GR2", 1, {0, 1, 0}},
        {"SR_skysphere.GR2", 2, {blended, 2, 0}},
        {"Fountain_SnakeA.GR2", 7, {blended | unlit, 0, -5}},
        {"Ghost_basemodel.GR2", 2, {unlit, 0, 0}},
        {"Activator_ElvenArin_basemodel.GR2", 3, {blended | unlit | TextureTraits::Sorted, 0, 0}},
        {"cobwebA.gr2", 0, {blended, 0, 0}},
        {"PineC.gr2", 0, {masked | double_sided, 0, 0}},
    }};

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto rules = TextureRules::parse(read_file(imported / TextureRules::file_name));
        const auto listed_as = [&rules](std::uint8_t flags) {
            return std::count_if(rules.names.begin(), rules.names.end(),
                                 [flags](const TextureRules::Named& named) { return named.flags == flags; });
        };
        REQUIRE(rules.names.size() == 82);
        CHECK(listed_as(masked) == 32);
        CHECK(listed_as(masked | double_sided) == 27);
        CHECK(listed_as(double_sided) == 13);
        CHECK(listed_as(blended) == 6);
        CHECK(listed_as(masked | TextureTraits::Foliage) == 4);

        for (const auto& texture : known) {
            CAPTURE(texture.file);
            CAPTURE(texture.texture);
            const auto path = find_file_ignoring_case(root / "grn_model", texture.file);
            REQUIRE(path);
            const auto scene = Gr2Scene::parse(read_file(*path));
            REQUIRE(texture.texture < scene.textures.size());
            CHECK(rules.traits_of(scene.textures[texture.texture].name()) == texture.traits);
        }

        auto files = files_matching(root / "grn_model", R"(.*\.gr2)");
        std::sort(files.begin(), files.end());
        std::size_t special = 0;
        constexpr std::size_t every = 16;
        for (std::size_t i = 0; i < files.size(); i += every) {
            CAPTURE(files[i].string());
            for (const auto& texture : Gr2Scene::parse(read_file(files[i])).textures) {
                CAPTURE(texture.name());
                const auto traits = rules.traits_of(texture.name());
                special += traits != TextureTraits{};
                CHECK(std::abs(traits.scroll_u) <= 9);
                CHECK(std::abs(traits.scroll_v) <= 9);
                CHECK((traits.has(TextureTraits::AlphaBlended) || !traits.has(TextureTraits::Sorted)));
                CHECK(!traits.has(TextureTraits::Foliage));
            }
        }
        CHECK(special > 60);
    }
}

RELEASE_TEST_CASE("game data: the props of every level are made of models the game has") {
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        std::size_t props = 0;
        std::size_t hidden = 0;
        std::size_t switched_off = 0;
        std::size_t tilted = 0;
        std::set<std::size_t> models;
        std::set<std::size_t> models_of_the_blank_level;
        for (const auto& path : files_matching(root, R"(.*\.bol)")) {
            CAPTURE(path.string());
            const auto objects = LevelObjects::parse(read_file(path));
            const auto placed = odl::level::placed_props(objects, kinds, table, LevelBsp{});
            CHECK(placed.refused == 0);
            CHECK(placed.without_model == 0);
            // A level of the Steam release alone, most of whose props are of models it has no files for.
            auto& its_models = path.stem() == "BSP_BLANK" ? models_of_the_blank_level : models;
            for (const auto& prop : placed.props) {
                its_models.insert(prop.model);
                hidden += prop.hidden;
                switched_off += (PropRecord::parse(kinds.record(prop.kind)).flags & PropRecord::StartsOff) != 0;
            }
            for (const auto& object : objects.objects) {
                if (object.kind == LevelObjects::Kind::Prop) {
                    const auto& angles = object.angles;
                    tilted += angles.x != 0.0F || angles.z != 0.0F;
                    CHECK((angles.x == std::trunc(angles.x) && angles.y == std::trunc(angles.y) && angles.z == std::trunc(angles.z)));
                }
            }
            props += placed.props.size();
        }
        const auto has_file = [&](std::size_t number) {
            return find_file_ignoring_case(*folder, ModelTable::opened_file(table.models[number].file)).has_value();
        };
        CHECK(std::all_of(models.begin(), models.end(), has_file));
        CHECK(std::count_if(models_of_the_blank_level.begin(), models_of_the_blank_level.end(), has_file) ==
              (steam ? 1 : 0));
        CHECK(models_of_the_blank_level.size() == (steam ? 12 : 0));
        CHECK(props == (steam ? 3740 : 3650));
        // 79 are hidden by their records, and the others because their kinds start switched off.
        CHECK(hidden == 362);
        CHECK(switched_off == 283);
        CHECK(tilted == 120);
    }
}

RELEASE_TEST_CASE("game data: the animations that the model table lists play on their models, and a prop that can "
                  "be turned on has those of it") {
    using odl::data::ModelTable;
    using odl::model::AnimationSet;
    namespace numbers = odl::simulation::prop_animation;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto scenes = scenes_of(*folder);

        struct Met {
            AnimationSet animations;
            bool moves = false;
        };
        std::map<std::size_t, std::optional<Met>> met;
        const auto meet = [&](std::size_t number) -> const std::optional<Met>& {
            auto found = met.find(number);
            if (found == met.end()) {
                const auto& entry = table.models[number];
                std::optional<Met> model;
                if (!entry.file.empty() && find_file_ignoring_case(*folder, ModelTable::opened_file(entry.file))) {
                    const auto drawable = prop_drawable(*folder, table, number);
                    model = Met{AnimationSet::of(entry, drawable.models.front(), scenes),
                                drawable.animation && !drawable.animation->still()};
                }
                found = met.emplace(number, std::move(model)).first;
            }
            return found->second;
        };

        std::size_t with_animations = 0;
        std::size_t without_a_file = 0;
        std::size_t listed = 0;
        std::size_t played = 0;
        std::size_t moving_at_first = 0;
        std::size_t moving_while_off = 0;
        std::set<std::uint8_t> numbers_listed;
        for (std::size_t number = 0; number < table.models.size(); ++number) {
            CAPTURE(number);
            const auto& entry = table.models[number];
            if (entry.animations.empty()) {
                continue;
            }
            const auto& model = meet(number);
            if (!model) {
                ++without_a_file;
                continue;
            }
            ++with_animations;
            listed += entry.animations.size();
            played += model->animations.animations.size();
            // A new prop is off.
            CHECK(entry.animations.front().number == numbers::off);
            CHECK(model->animations.first == numbers::off);
            moving_while_off += model->moves;
            for (const auto& animation : entry.animations) {
                numbers_listed.insert(animation.number);
            }
            // What turns a prop on or off leads to an animation that it stays in.
            const auto has = [&](std::uint8_t wanted) { return model->animations.find(wanted) != nullptr; };
            CHECK((!has(numbers::turning_on) || has(numbers::on)));
            CHECK((!has(numbers::turning_off) || has(numbers::off)));
        }
        for (std::size_t number = 0; number < table.models.size(); ++number) {
            const auto& entry = table.models[number];
            if (entry.animations.empty() && !entry.file.empty() && meet(number)) {
                moving_at_first += meet(number)->moves;
            }
        }
        CHECK(with_animations == 68);
        CHECK(without_a_file == 0);
        CHECK(listed == 252);
        CHECK(played == listed);
        CHECK(numbers_listed == std::set<std::uint8_t>{90, 91, 92, 93, 100, 101, 102, 103});
        CHECK(moving_while_off == 22);
        // Models with no animations in the table that their own file animates: traps, wheels, wards.
        CHECK(moving_at_first == (steam ? 26 : 24));

        std::size_t kinds_with_a_second = 0;
        std::size_t falling_apart = 0;
        std::size_t breakable = 0;
        std::size_t kinds_turned_on = 0;
        std::vector<bool> can_be_turned_on(kinds.count() + 1, false);
        std::vector<bool> moves(kinds.count() + 1, false);
        for (std::size_t number = 1; number <= kinds.count(); ++number) {
            CAPTURE(number);
            const auto kind = PropRecord::parse(kinds.record(number));
            const auto first = static_cast<std::size_t>(std::max<std::int16_t>(kind.model, 0));
            const auto second = static_cast<std::size_t>(std::max<std::int16_t>(kind.second_model, 0));
            if (first == 0 || first >= table.models.size() || !meet(first)) {
                continue;
            }
            moves[number] = meet(first)->moves;
            const auto* shown_on = &meet(first)->animations;
            if (second != 0 && second < table.models.size() && meet(second)) {
                ++kinds_with_a_second;
                CHECK(table.models[second].scale == table.models[first].scale);
                shown_on = &meet(second)->animations;
                CHECK(meet(first)->animations.animations.empty());
                // A second model either falls apart, as that of everything that breaks when it is
                // struck does, or is in one pose.
                const bool falls_apart = !shown_on->animations.empty();
                falling_apart += falls_apart;
                for (const auto wanted : {numbers::off, numbers::turning_on, numbers::on}) {
                    CHECK((shown_on->find(wanted) != nullptr) == falls_apart);
                }
                CHECK(shown_on->animations.size() == (falls_apart ? 3 : 0));
                if ((kind.flags & PropRecord::Breakable) != 0) {
                    ++breakable;
                    CHECK(falls_apart);
                }
                can_be_turned_on[number] = true;
            } else {
                can_be_turned_on[number] = shown_on->find(numbers::on) != nullptr;
            }
            kinds_turned_on += can_be_turned_on[number];
        }
        CHECK(kinds_with_a_second == (steam ? 7 : 9));
        CHECK(falling_apart == 5);
        CHECK(breakable == 4);
        CHECK(kinds_turned_on == (steam ? 69 : 71));

        std::size_t props_turned_on = 0;
        std::size_t props_with_a_second = 0;
        std::size_t props_moving = 0;
        for (const auto& path : files_matching(root, R"(.*\.bol)")) {
            if (path.stem() == "BSP_BLANK") {
                continue;
            }
            const auto objects = LevelObjects::parse(read_file(path));
            const auto placed = odl::level::placed_props(objects, kinds, table, LevelBsp{});
            for (const auto& prop : placed.props) {
                props_turned_on += can_be_turned_on[prop.kind];
                props_with_a_second += prop.second_model.has_value();
                props_moving += moves[prop.kind];
            }
        }
        CHECK(props_turned_on == (steam ? 1180 : 1178));
        // Crates and barrels, all of which break.
        CHECK(props_with_a_second == 655);
        CHECK(props_moving == (steam ? 241 : 240));
    }
}

RELEASE_TEST_CASE("game data: the props of a level that the game sets down come to rest on its floors") {
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        constexpr std::uint32_t raised_once_it_is_set_down = 0x2000000;
        std::size_t raised_once_set_down = 0;
        std::size_t of_such_a_kind = 0;
        std::size_t kept_in_place = 0;
        std::size_t in_the_solid = 0;
        std::size_t set_down = 0;
        std::size_t at_rest_as_stored = 0;
        std::size_t lowered_by_a_unit = 0;
        std::size_t raised = 0;
        std::size_t moved_aside = 0;
        float farthest_fall = 0.0F;
        float farthest_rise = 0.0F;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects_path = find_file_ignoring_case(path.parent_path(), path.stem().string() + ".bol");
            if (!objects_path) {
                continue;
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto objects = LevelObjects::parse(read_file(*objects_path));
            const auto stored = odl::level::placed_props(objects, kinds, table, LevelBsp{});
            const auto placed = odl::level::placed_props(objects, kinds, table, bsp);
            REQUIRE(placed.props.size() == stored.props.size());
            CHECK(stored.set_down == 0);
            set_down += placed.set_down;
            auto prop = placed.props.begin();
            for (const auto& object : objects.objects) {
                if (object.kind != LevelObjects::Kind::Prop) {
                    continue;
                }
                REQUIRE(prop != placed.props.end());
                const auto& at = prop++->position;
                const auto kind = PropRecord::parse(kinds.record(object.number));
                raised_once_set_down += (kind.flags & raised_once_it_is_set_down) != 0;
                if ((kind.flags & PropRecord::Grounded) == 0) {
                    CHECK(at == object.position);
                    continue;
                }
                ++of_such_a_kind;
                constexpr float units = odl::level::world_units_per_level_unit;
                const bool open = odl::level::in_open_space(
                    bsp, {object.position.x / units, object.position.y / units, object.position.z / units});
                if ((object.options[3] & odl::level::prop_keeps_its_place) != 0) {
                    ++kept_in_place;
                    CHECK(at == object.position);
                } else if (!open) {
                    ++in_the_solid;
                    CHECK(at == object.position);
                } else if (at == object.position) {
                    ++at_rest_as_stored;
                } else {
                    moved_aside += at.x != object.position.x || at.z != object.position.z;
                    lowered_by_a_unit += object.position.y - at.y > units;
                    raised += at.y > object.position.y;
                    farthest_fall = std::max(farthest_fall, object.position.y - at.y);
                    farthest_rise = std::max(farthest_rise, at.y - object.position.y);
                }
            }
        }
        // No level has a prop with the flag that makes the game raise it after setting it down.
        CHECK(raised_once_set_down == 0);
        CHECK(of_such_a_kind == (steam ? 1948 : 1875));
        CHECK(kept_in_place == 15);
        CHECK(in_the_solid == (steam ? 530 : 502));
        // Every other one has a floor under it.
        CHECK(set_down == of_such_a_kind - kept_in_place - in_the_solid);
        // Most are stored exactly where the game leaves them.
        CHECK(at_rest_as_stored == (steam ? 1100 : 1082));
        CHECK(raised == 76);
        CHECK(farthest_rise < 0.001F);
        CHECK(moved_aside == 0);
        // More than a level unit over the floor: crates, chests and furniture for the most part.
        CHECK(lowered_by_a_unit == (steam ? 151 : 130));
        CHECK(farthest_fall == doctest::Approx(steam ? 1927.0F : 512.0F).epsilon(0.001));
    }
}

RELEASE_TEST_CASE("game data: the imported item models name files of the game and cover the models of its items") {
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        REQUIRE(table.models.size() == 1216);
        CHECK(table.find(0) == nullptr);
        CHECK(table.models[0].file.empty());
        CHECK(table.find(1216) == nullptr);

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::size_t without_a_model = 0;
        std::size_t without_a_file = 0;
        float smallest = std::numeric_limits<float>::max();
        float largest = 0.0F;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto* model = table.find(number);
            if (model == nullptr) {
                ++without_a_model;
                continue;
            }
            without_a_file += !find_file_ignoring_case(*folder, ModelTable::opened_file(model->file));
            smallest = std::min(smallest, model->scale);
            largest = std::max(largest, model->scale);
        }
        CHECK(without_a_model == 0);
        CHECK(without_a_file == 0);
        CHECK(smallest == 2.0F);
        CHECK(largest == 65.5F);

        std::set<std::size_t> lain_as;
        std::size_t without_a_place = 0;
        for (const auto& item : items.items) {
            if (item.world_model != 0) {
                CHECK(table.find(item.world_model) != nullptr);
                lain_as.insert(item.world_model);
            } else {
                ++without_a_place;
            }
        }
        const bool steam = is_steam_edition(root);
        CHECK(lain_as.size() == (steam ? 619 : 618));
        CHECK(without_a_place == (steam ? 90 : 103));
    }
}

RELEASE_TEST_CASE("game data: every level's monsters are placed where the game sets them down, and its items lie as "
                  "stored") {
    using odl::data::BodyTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        std::size_t made = 0;
        std::size_t unseen = 0;
        std::size_t hiding = 0;
        std::size_t keep_their_place = 0;
        std::size_t moved_aside = 0;
        std::size_t raised = 0;
        std::size_t lowered = 0;
        std::size_t turned = 0;
        float farthest_aside = 0.0F;
        float farthest_rise = 0.0F;
        float farthest_fall = 0.0F;
        std::set<std::size_t> body_types_made;
        std::size_t lying = 0;
        std::set<std::size_t> models_lain_as;
        std::map<std::uint16_t, std::size_t> emitters_of_items;
        std::size_t smoking_by_their_records = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects_path = find_file_ignoring_case(path.parent_path(), path.stem().string() + ".bol");
            if (!objects_path) {
                continue;
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto objects = LevelObjects::parse(read_file(*objects_path));
            const auto placed = odl::level::placed_creatures(objects, monsters, bodies, bsp, false);
            CHECK(placed.refused == 0);
            const auto resting = odl::level::resting_position_in(bsp);
            auto creature = placed.creatures.begin();
            for (const auto& object : objects.objects) {
                if (object.kind != LevelObjects::Kind::Monster) {
                    continue;
                }
                REQUIRE(creature != placed.creatures.end());
                ++made;
                unseen += creature->unseen;
                hiding += creature->hides;
                CHECK(!creature->dead);
                body_types_made.insert(creature->body_type);
                turned += creature->heading != 0.0F;
                if ((object.options[0] & odl::level::KeepsPosition) != 0) {
                    ++keep_their_place;
                    CHECK(creature->position == object.position);
                } else {
                    // Every other one has a resting position, and once there it stays there.
                    const auto rest = resting(object.position);
                    REQUIRE(rest);
                    CHECK(creature->position == *rest);
                    const float aside = std::max(std::abs(rest->x - object.position.x),
                                                 std::abs(rest->z - object.position.z));
                    moved_aside += aside != 0.0F;
                    farthest_aside = std::max(farthest_aside, aside);
                    raised += rest->y > object.position.y;
                    lowered += rest->y < object.position.y;
                    farthest_rise = std::max(farthest_rise, rest->y - object.position.y);
                    farthest_fall = std::max(farthest_fall, object.position.y - rest->y);
                    const auto again = resting(*rest);
                    REQUIRE(again);
                    CHECK(again->x == rest->x);
                    CHECK(again->z == rest->z);
                    CHECK(again->y == doctest::Approx(rest->y).epsilon(0.0001));
                }
                ++creature;
            }
            CHECK(creature == placed.creatures.end());

            const auto its_items = odl::level::placed_items(objects, items, item_models);
            CHECK(its_items.refused == 0);
            CHECK(its_items.without_model == 0);
            auto item = its_items.items.begin();
            for (const auto& object : objects.objects) {
                if (object.kind != LevelObjects::Kind::Item) {
                    continue;
                }
                REQUIRE(item != its_items.items.end());
                ++lying;
                models_lain_as.insert(item->model);
                if (item->emitter) {
                    ++emitters_of_items[item->emitter->textures[0].value_or(0)];
                }
                smoking_by_their_records += (object.options[0] & odl::level::item_smokes) != 0;
                CHECK(item->position == object.position);
                CHECK(item->angles == object.angles);
                ++item;
            }
        }
        CHECK(made == (steam ? 256 : 254));
        CHECK(unseen == 0);
        CHECK(hiding == 8);
        CHECK(keep_their_place == 14);
        // Most are stored slightly above the floor. Those stored in solid geometry are moved out: a few sideways out
        // of a wall, the others upwards, six of them from deep under a church's floor.
        CHECK(moved_aside == 3);
        CHECK(raised == 21);
        CHECK(lowered == 207);
        CHECK(turned == (steam ? 139 : 138));
        CHECK(farthest_aside == doctest::Approx(204.8F));
        CHECK(farthest_rise == doctest::Approx(1585.0F).epsilon(0.001));
        CHECK(farthest_fall == doctest::Approx(7358.76F).epsilon(0.001));
        CHECK(body_types_made.size() == 74);
        CHECK(lying == (steam ? 40 : 33));
        // By their texture: blue stars over keys, gems and the like, and the smoke of the one
        // crystal whose record asks for it.
        CHECK(emitters_of_items == std::map<std::uint16_t, std::size_t>{{107, 14}, {128, 1}});
        CHECK(smoking_by_their_records == 1);
        CHECK(models_lain_as.size() == (steam ? 30 : 23));
        const auto body_type_has_a_file = [&](std::size_t body_type) {
            const auto& file = bodies.body_type(body_type).model.file;
            return !file.empty() && find_file_ignoring_case(*folder, ModelTable::opened_file(file)).has_value();
        };
        CHECK(std::all_of(body_types_made.begin(), body_types_made.end(), body_type_has_a_file));
        const auto item_model_has_a_file = [&](std::size_t model) {
            return find_file_ignoring_case(*folder, ModelTable::opened_file(item_models.find(model)->file))
                .has_value();
        };
        CHECK(std::all_of(models_lain_as.begin(), models_lain_as.end(), item_model_has_a_file));
    }
}

namespace {

// The collision shapes of the props in a game's levels, as creatures see them.
class SolidPropsOfLevels {
public:
    explicit SolidPropsOfLevels(const std::filesystem::path& root)
        : kinds_(RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size)),
          models_(odl::data::ModelTable::parse(
              read_file(imported_from(root) / odl::data::ModelTable::file_name))),
          folder_(find_file_ignoring_case(root, "grn_model").value()) {}

    std::vector<odl::simulation::SolidProp> of(const LevelObjects& objects, const LevelBsp& bsp) {
        std::vector<odl::simulation::SolidProp> solid;
        for (const auto& prop : odl::level::placed_props(objects, kinds_, models_, bsp).props) {
            const auto& drawable = drawable_of(prop.model);
            if (prop.hidden || !drawable) {
                continue;
            }
            if (auto made = odl::simulation::solid_prop(PropRecord::parse(kinds_.record(prop.kind)), prop.position,
                                                        *drawable, drawable->initial_pose(), prop.transform)) {
                solid.push_back(std::move(*made));
            }
        }
        return solid;
    }

private:
    const std::optional<odl::model::Drawable>& drawable_of(std::size_t model) {
        const auto [found, is_new] = drawables_.try_emplace(model);
        if (is_new &&
            find_file_ignoring_case(folder_, odl::data::ModelTable::opened_file(models_.models[model].file))) {
            found->second = prop_drawable(folder_, models_, model);
        }
        return found->second;
    }

    RecordTable kinds_;
    odl::data::ModelTable models_;
    std::filesystem::path folder_;
    std::map<std::size_t, std::optional<odl::model::Drawable>> drawables_;
};

} // namespace

RELEASE_TEST_CASE("game data: a member of the party gets about in every level, and never into its walls") {
    using odl::formats::Vec3;
    using odl::level::world_units_per_level_unit;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        SolidPropsOfLevels solid_props(root);
        std::size_t starts = 0;
        std::size_t moved = 0;
        std::size_t jumps = 0;
        std::size_t swims = 0;
        std::size_t falls = 0;
        std::size_t put_back = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            odl::simulation::Obstacles obstacles;
            obstacles.set_props(0, solid_props.of(LevelObjects::parse(read_companion(path, "bol")), bsp));
            const odl::simulation::Paths paths(bsp, navigation, obstacles);
            const auto& world = bsp.models.front();
            std::minstd_rand random;
            for (std::size_t i = 0; i < navigation.nodes.size(); i += 1 + navigation.nodes.size() / 12) {
                const auto& waypoint = navigation.nodes[i];
                const Vec3 bottom{waypoint.position.x, world.mins.y, waypoint.position.z};
                if (std::ranges::all_of(waypoint.links,
                                        [](std::int16_t to) { return to == LevelNavigation::none; }) ||
                    !odl::level::sweep(bsp, waypoint.position, bottom).normal) {
                    continue;
                }
                CAPTURE(i);
                const auto start = waypoint.position * world_units_per_level_unit;
                odl::simulation::PartyMovement member(start, static_cast<float>(random() % 1024),
                                                      odl::simulation::member_at(start).body);
                ++starts;
                bool in_a_wall = false;
                float farthest = 0.0F;
                float longest_step = 0.0F;
                odl::simulation::Steering steering;
                for (int step = 0; step < 600; ++step) {
                    if (step % 30 == 0) {
                        const auto wish = random() % 16;
                        steering = {};
                        steering.forward = wish < 12;
                        steering.back = wish == 12;
                        steering.left = wish % 5 == 0;
                        steering.right = wish % 7 == 0;
                        steering.runs = wish % 2 == 0;
                        steering.jumps = wish % 3 == 0;
                        steering.turn = static_cast<float>(random() % 400) - 200.0F;
                        jumps += steering.jumps;
                    }
                    const auto before = member.feet();
                    member.update(1.0F / 30.0F, steering, paths);
                    steering.turn = 0.0F;
                    steering.jumps = false;
                    const auto feet = member.feet();
                    // Here and there the hull has a crack beside a wall. One that falls out of the level is
                    // put back where it stood.
                    if (feet.y - before.y > 32768.0F) {
                        ++put_back;
                        continue;
                    }
                    longest_step = std::max(longest_step, std::hypot(feet.x - before.x, feet.z - before.z));
                    farthest = std::max(farthest, length(feet - start));
                    falls += member.landed_after().value_or(0.0F) > 512.0F;
                    swims += member.swims();
                    const auto at = feet * (1.0F / world_units_per_level_unit);
                    in_a_wall = in_a_wall || odl::level::sweep(bsp, at, at).share == 0.0F;
                }
                const auto end = member.feet() * (1.0F / world_units_per_level_unit);
                for (const int axis : {0, 1, 2}) {
                    CHECK(component(end, axis) >= component(world.mins, axis));
                    CHECK(component(end, axis) <= component(world.maxs, axis));
                }
                CAPTURE(start.x / world_units_per_level_unit);
                CAPTURE(start.y / world_units_per_level_unit);
                CAPTURE(start.z / world_units_per_level_unit);
                CHECK(!in_a_wall);
                CHECK(farthest > 512.0F);
                // At most the step out of a prop.
                CHECK(longest_step < 1500.0F);
                moved += farthest > 2048.0F;
            }
        }
        CHECK(starts > 400);
        CHECK(moved > starts * 95 / 100);
        CHECK(jumps > 1000);
        CHECK(swims > 1000);
        CHECK(falls > 1000);
        CHECK(put_back <= 2);
    }
}

RELEASE_TEST_CASE("game data: no door of a level shuts on a member of the party that stands in its way") {
    using odl::formats::Vec3;
    using odl::level::Door;
    using odl::level::world_units_per_level_unit;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto actions = odl::data::ActionTable::parse(
            read_file(imported_from(root) / odl::data::ActionTable::file_name));
        std::size_t stood_in = 0;
        std::size_t pushed = 0;
        std::size_t kept_open = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            for (const auto& door : odl::level::doors_of(bsp)) {
                CAPTURE(door.model);
                const auto& model = bsp.models[door.model];
                const Vec3 middle{(model.mins.x + model.maxs.x) / 2.0F + model.origin.x,
                                  (model.mins.y + model.maxs.y) / 2.0F + model.origin.y,
                                  (model.mins.z + model.maxs.z) / 2.0F + model.origin.z};
                odl::level::MovingDoors doors(bsp, {door}, 1.0F);
                const auto open = doors.placements();
                const auto floor = odl::level::sweep(bsp, middle, {middle.x, middle.y - 200.0F, middle.z}, open);
                if (floor.share == 0.0F || !floor.normal) {
                    continue;
                }
                ++stood_in;
                odl::simulation::WorldFlags flags;
                odl::simulation::Simulation simulation(bsp, navigation, std::move(doors), 1, flags, nullptr);
                const auto start = floor.end * world_units_per_level_unit;
                simulation.lead({30, start, 0.0F, actions});
                simulation.open_doors(false);
                double now = 0.0;
                bool shut_on_it = false;
                for (int i = 0; i < 300; ++i) {
                    now += 1.0 / 30.0;
                    simulation.update(1.0F / 30.0F, now, std::nullopt);
                    const auto feet = simulation.leader()->movement.feet() * (1.0F / world_units_per_level_unit);
                    shut_on_it = shut_on_it ||
                                 odl::level::sweep(bsp, feet, feet, simulation.doors().placements()).share == 0.0F;
                }
                CHECK(!shut_on_it);
                pushed += length(simulation.leader()->movement.feet() - start) > 1.0F;
                kept_open +=
                    simulation.doors().placements() != std::vector<odl::level::ModelPlacement>(bsp.models.size());
            }
        }
        CHECK(stood_in > 300);
        CHECK(pushed > 100);
        CHECK(kept_open > 200);
    }
}

RELEASE_TEST_CASE("game data: the creatures of every level that are awake go about it, round all that is in their way, "
                  "and none gets stuck") {
    using odl::data::SegmentTable;
    using odl::formats::Vec3;
    using odl::simulation::ActingCreature;
    using odl::simulation::CharacterScript;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = odl::data::BodyTable::parse(read_file(imported / odl::data::BodyTable::file_name));
        const auto actions = odl::data::ActionTable::parse(read_file(imported / odl::data::ActionTable::file_name));
        const auto segments = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto scripts = NpcPak::parse(read_file(root / "NPCDATA.PAK"));
        SolidPropsOfLevels solid_props(root);

        std::size_t dormant = 0;
        std::size_t statues = 0;
        std::size_t characters = 0;
        std::size_t others = 0;
        std::size_t walked = 0;
        std::size_t sent = 0;
        std::size_t sent_to_no_waypoint = 0;
        std::size_t steps_into_something = 0;
        std::set<std::size_t> started;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            const auto objects = LevelObjects::parse(read_companion(path, "bol"));
            odl::simulation::Obstacles obstacles;
            obstacles.set_props(0, solid_props.of(objects, bsp));
            const odl::simulation::Paths paths(bsp, navigation, obstacles);
            std::int32_t number = 0;
            for (const auto& segment : segments.segments) {
                for (std::size_t i = 0; number == 0 && i < segment.levels.size(); ++i) {
                    if (lower(segment.levels[i].name) == lower(path.stem().string())) {
                        number = static_cast<std::int32_t>(i + 1);
                    }
                }
            }
            const auto placed = odl::level::placed_creatures(objects, monsters, bodies, bsp, false);
            std::minstd_rand random;
            odl::simulation::WorldFlags flags;
            struct Alive {
                ActingCreature acting;
                std::uint32_t number = 0;
                float stride = 0;
                Vec3 start;
                Vec3 last;
                float farthest = 0;
                float longest_step = 0;
                float still = 0;
                float longest_still = 0;
                bool walks = false;
            };
            std::vector<Alive> alive;
            constexpr float frame = 1.0F / 30.0F;
            for (const auto& creature : placed.creatures) {
                const auto kind = MonsterRecord::parse(monsters.record(creature.kind));
                CAPTURE(creature.kind);
                if (creature.unseen) {
                    continue;
                }
                obstacles.set_creature(creature.number, odl::simulation::body_of(kind), creature.position);
                statues += creature.action != odl::level::creature_action::stand;
                if (creature.dormant) {
                    ++dormant;
                    continue;
                }
                std::optional<CharacterScript> script;
                if (kind.npc != 0) {
                    script.emplace(odl::formats::disassemble_npc_script(scripts.bytecode(kind.npc)),
                                   static_cast<std::int32_t>(creature.instance));
                    for (const auto action : script->actions()) {
                        CHECK(!actions.plays(action, creature.body_type).empty());
                    }
                    // The script never sends the creature out of its level, however long it runs.
                    auto alone = *script;
                    std::set<std::uint16_t> waypoints;
                    odl::simulation::Behaviour behaviour;
                    for (int i = 0; i < 300; ++i) {
                        alone.update(1.0F, {behaviour, flags, random, [&](float) { return i % 2 == 0; }, std::nullopt});
                        if (const auto& destination = alone.orders().destination) {
                            CHECK(destination->level == number);
                            waypoints.insert(destination->waypoint.value_or(0));
                        }
                    }
                    waypoints.erase(0);
                    sent += !waypoints.empty();
                    sent_to_no_waypoint += static_cast<std::size_t>(
                        std::ranges::count_if(waypoints, [&](std::uint16_t id) { return !paths.with_id(id); }));
                }
                ++(script ? characters : others);

                alive.push_back({.acting = ActingCreature(creature, kind, 300.0F, std::move(script)),
                                 .number = creature.number,
                                 .stride = static_cast<float>(kind.speed) * 28.0F * 1.75F * frame * 1.01F,
                                 .start = creature.position,
                                 .last = creature.position});
            }
            for (float now = 0.0F; now < 60.0F; now += frame) {
                for (auto& one : alive) {
                    one.acting.update(frame, {paths, number, flags, random, std::nullopt});
                    if (const auto action = one.acting.take_action()) {
                        started.insert(*action);
                        one.walks = *action == odl::level::creature_action::walk ||
                                    *action == odl::level::creature_action::run;
                    }
                    const auto at = one.acting.position();
                    const auto across = [&](const Vec3& from) { return std::hypot(at.x - from.x, at.z - from.z); };
                    const float step = across(one.last);
                    one.still = one.walks && step == 0.0F ? one.still + frame : 0.0F;
                    one.longest_still = std::max(one.longest_still, one.still);
                    one.longest_step = std::max(one.longest_step, step);
                    one.farthest = std::max(one.farthest, across(one.start));
                    if (step > 0.0F) {
                        steps_into_something += steps_into(obstacles, one.number, one.acting.body(), one.last, at);
                        obstacles.set_creature(one.number, one.acting.body(), at);
                    }
                    one.last = at;
                }
            }
            for (const auto& one : alive) {
                CAPTURE(one.number);
                CHECK(one.longest_step <= one.stride);
                CHECK(one.longest_still < 2.0F);
                for (const int axis : {0, 1, 2}) {
                    const auto& world = bsp.models.front();
                    const float in_level_units = component(one.last, axis) / odl::level::world_units_per_level_unit;
                    CHECK(in_level_units >= component(world.mins, axis));
                    CHECK(in_level_units <= component(world.maxs, axis));
                }
                walked += one.farthest > 1024.0F;
            }
        }
        const bool steam = is_steam_edition(root);
        CHECK(dormant == 143);
        CHECK(statues == 10);
        CHECK(characters == (steam ? 94 : 93));
        CHECK(others == (steam ? 19 : 18));
        CHECK(sent > 40);
        CHECK(sent_to_no_waypoint == 1);
        CHECK(walked > 30);
        CHECK(steps_into_something == 0);
        CHECK(started == std::set<std::size_t>{0, 1, 77});
    }
}

RELEASE_TEST_CASE("game data: the dormant creatures of the levels wake by the events that name them, by somebody who "
                  "comes near or by being spoken to") {
    using odl::simulation::Behaviour;
    using odl::simulation::SceneEvents;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto declarations = game_file(root, R"(events\.dcl)");
        const auto code = find_file_ignoring_case(declarations.parent_path(), "EVENTS.COD");
        REQUIRE(code.has_value());
        const auto events = EventScripts::parse(read_file(declarations), read_file(*code));

        // By segment.
        std::map<std::int32_t, std::set<std::uint32_t>> named;
        std::size_t named_in_all = 0;
        std::size_t woken_in_all = 0;
        for (std::int32_t segment = 0; segment < 64; ++segment) {
            const auto scene = load_scene_slot(declarations.parent_path(), segment);
            for (const auto& trigger : scene.triggers.triggers) {
                const auto* event = events.find(trigger.event);
                if (event == nullptr) {
                    continue;
                }
                for (const auto& instruction : event->instructions) {
                    for (const auto argument : instruction.arguments) {
                        if (instruction.opcode == EventScripts::WakeCreatures && trigger.arguments.at(argument) > 0) {
                            const auto number = static_cast<std::uint32_t>(trigger.arguments.at(argument));
                            named[segment].insert(SceneObjectId::in_segment(segment, number).value);
                        }
                    }
                }
            }
            if (!named.contains(segment)) {
                continue;
            }
            // All that a party can do without a word: be in every area, kill whoever has to be, and
            // use every switch and every prop with a trap.
            odl::simulation::WorldFlags flags;
            SceneEvents running(segment, scene, events, flags);
            std::set<std::uint32_t> gone;
            std::set<std::uint32_t> woken;
            const auto update = [&](std::int32_t level, const std::vector<SceneEvents::Occupant>& occupants) {
                running.update(0.0F, level, occupants, [&](SceneObjectId id) { return gone.contains(id.value); });
                for (std::uint32_t of_level = 0; of_level <= odl::data::SegmentTable::max_levels; ++of_level) {
                    for (const auto id : running.take_outcome(of_level).woken) {
                        woken.insert(id.value);
                    }
                }
            };
            for (int round = 0; round < 3; ++round) {
                for (const auto& area : scene.bounds.areas) {
                    const auto creature = area.watch == SceneBounds::Watch::NamedCreature
                                              ? std::optional(area.creature)
                                              : std::nullopt;
                    update(area.level, {{(area.min + area.max) * 0.5F, creature}});
                    update(area.level, {});
                }
                for (const auto& one : scene.switches.switches) {
                    running.operate(one.object);
                    update(1, {});
                }
                for (const auto& trap : scene.traps.traps) {
                    running.operate(trap.object);
                    update(1, {});
                }
                for (const auto& special : scene.specials.specials) {
                    if (special.kind == SceneSpecials::Kind::CreaturesGone) {
                        gone.insert(special.values.begin(), special.values.end());
                    }
                }
            }
            CHECK(std::ranges::includes(named[segment], woken));
            named_in_all += named[segment].size();
            woken_in_all += woken.size();
        }
        CHECK(named_in_all == 121);
        // The others wait for a flag that only the talk of a character sets.
        CHECK(woken_in_all == 114);

        const auto& imported = imported_from(root);
        const auto bodies = odl::data::BodyTable::parse(read_file(imported / odl::data::BodyTable::file_name));
        const auto segments = odl::data::SegmentTable::parse(
            read_file(imported / odl::data::SegmentTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto scripts = NpcPak::parse(read_file(root / "NPCDATA.PAK"));
        std::size_t by_events = 0;
        std::size_t come_out = 0;
        std::size_t get_up = 0;
        std::size_t sleep_on = 0;
        std::size_t reached = 0;
        std::size_t out_of_reach = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            std::int32_t segment = 0;
            std::uint32_t level = 0;
            for (std::size_t s = 0; s < segments.segments.size(); ++s) {
                const auto& levels = segments.segments[s].levels;
                for (std::size_t i = 0; level == 0 && i < levels.size(); ++i) {
                    if (lower(levels[i].name) == lower(path.stem().string())) {
                        segment = static_cast<std::int32_t>(s);
                        level = static_cast<std::uint32_t>(i + 1);
                    }
                }
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto placed = odl::level::placed_creatures(LevelObjects::parse(read_companion(path, "bol")), monsters,
                                                             bodies, bsp, segment == 0);
            if (std::ranges::none_of(placed.creatures, &odl::level::Creature::dormant)) {
                continue;
            }
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            const odl::simulation::Paths paths(bsp, navigation);
            for (const auto& creature : placed.creatures) {
                CAPTURE(creature.object);
                if (!creature.dormant) {
                    continue;
                }
                const auto kind = MonsterRecord::parse(monsters.record(creature.kind));
                std::optional<odl::simulation::CharacterScript> script;
                if (kind.npc != 0) {
                    script.emplace(odl::formats::disassemble_npc_script(scripts.bytecode(kind.npc)),
                                   static_cast<std::int32_t>(creature.instance), kind.npc);
                }
                odl::simulation::ActingCreature acting(creature, kind, 300.0F, std::move(script));
                // Somewhere near, in its sight.
                std::optional<odl::simulation::Member> member;
                const auto someone = odl::simulation::body_of(MonsterRecord{});
                for (int turn = 0; turn < 16 && !member; ++turn) {
                    const float angle = static_cast<float>(turn) * std::numbers::pi_v<float> / 8.0F;
                    const auto& from = creature.position;
                    const auto feet = paths.footing(
                        {from.x + 1500.0F * std::sin(angle), from.y, from.z + 1500.0F * std::cos(angle)});
                    if (feet && paths.sees(from, acting.body().height, *feet, someone.height)) {
                        member = {*feet, someone};
                    }
                }
                std::minstd_rand random;
                odl::simulation::WorldFlags flags;
                const auto live = [&](float seconds, const std::optional<odl::simulation::Member>& with) {
                    constexpr float frame = 1.0F / 30.0F;
                    float until_up = std::numeric_limits<float>::infinity();
                    for (float now = 0.0F; now < seconds; now += frame) {
                        acting.update(frame, {paths, static_cast<std::int32_t>(level), flags, random, with});
                        if (acting.take_action() == odl::level::creature_action::get_up) {
                            until_up = now + 2.0F;
                        }
                        if (now >= until_up) {
                            acting.finish(odl::level::creature_action::get_up);
                        }
                    }
                    return acting.behaviour().mode != Behaviour::dormant;
                };
                CHECK(!live(2.0F, std::nullopt));
                CHECK(acting.position().x == creature.position.x);
                CHECK(acting.position().z == creature.position.z);
                if (named[segment].contains(level * SceneObjectId::ids_per_level + creature.object)) {
                    ++by_events;
                    CHECK(!live(2.0F, member));
                    acting.wake();
                } else if (live(4.0F, member)) {
                    ++come_out;
                    CHECK(creature.hides);
                } else if (acting.speak(); live(4.0F, member)) {
                    ++get_up;
                    CHECK(kind.npc != 0);
                } else {
                    ++sleep_on;
                    continue;
                }
                if (member && kind.npc == 0 && kind.speed != 0) {
                    live(10.0F, member);
                    CHECK(acting.behaviour().has_target);
                    CHECK(!acting.hidden());
                    const auto at = acting.position();
                    const float left = std::hypot(at.x - member->feet.x, at.z - member->feet.z);
                    ++(left < 1600.0F ? reached : out_of_reach);
                }
            }
        }
        CHECK(by_events == 113);
        CHECK(come_out == 6);
        CHECK(get_up == 11);
        // These wait for a flag, for what a player answers or gives them, or for nothing.
        CHECK(sleep_on == 13);
        CHECK(reached == 76);
        CHECK(out_of_reach == 0);
    }
}

RELEASE_TEST_CASE("game data: the scripts of the overworld's characters send them round its water, its props and each "
                  "other, and none strolls") {
    using odl::data::ModelTable;
    using odl::formats::Terrain;
    using odl::formats::Vec3;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto bodies = odl::data::BodyTable::parse(
            read_file(imported_from(root) / odl::data::BodyTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto scripts = odl::formats::NpcPak::parse(read_file(root / "NPCDATA.PAK"));
        const auto folder = odl::formats::TerrainFiles::find(root);
        REQUIRE(folder);
        const odl::formats::TerrainFiles terrain(*folder);
        struct Block {
            odl::formats::TerrainGrid grid;
            odl::formats::TerrainQuadtree quadtree;
        };
        // Creatures ask for the ground on other threads too.
        std::vector<Block> blocks;
        for (std::size_t number = 0; number < Terrain::blocks_per_side * Terrain::blocks_per_side; ++number) {
            blocks.push_back({terrain.grid(number), terrain.quadtree(number)});
        }
        struct Place {
            const Block* block = nullptr;
            float x = 0;
            float z = 0;
        };
        const auto place_at = [&](float x, float z) {
            const auto along = [](float place) { return static_cast<std::size_t>(place / Terrain::block_size); };
            return Place{&blocks.at(along(z) * Terrain::blocks_per_side + along(x)), std::fmod(x, Terrain::block_size),
                         std::fmod(z, Terrain::block_size)};
        };
        const auto ground_at = [&](float x, float z) {
            const auto [block, within_x, within_z] = place_at(x, z);
            return odl::terrain::height_at(block->grid, within_x, within_z);
        };
        const auto in_water = [&](float x, float z) {
            const auto [block, within_x, within_z] = place_at(x, z);
            const auto tile = [](float place) { return static_cast<std::size_t>(place / Terrain::cell_size) / 2; };
            const auto tile_x = tile(within_x);
            const auto tile_z = tile(within_z);
            return block->quadtree.tiles[tile_z * odl::formats::TerrainQuadtree::tiles_per_side + tile_x].water &&
                   block->grid.at(tile_x * 2 + 1, tile_z * 2 + 1).water_height > ground_at(x, z);
        };
        const auto placements = terrain.placements();
        const auto props = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto model_folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(model_folder);
        std::map<std::size_t, odl::model::Drawable> drawables;
        const auto drawable_of = [&](std::size_t model) -> const odl::model::Drawable& {
            auto found = drawables.find(model);
            if (found == drawables.end()) {
                found = drawables.emplace(model, prop_drawable(*model_folder, models, model)).first;
            }
            return found->second;
        };
        const std::vector<Vec3> no_vertices;
        const odl::terrain::SceneryTables tables{
            props, models, [&](std::size_t) { return &no_vertices; }, {}, {}, nullptr, {}};
        const odl::terrain::ShadeAt no_shade = [](std::int32_t, std::int32_t) { return std::nullopt; };
        odl::simulation::Obstacles obstacles;
        std::size_t solid_props = 0;
        for (std::size_t block = 0; block < blocks.size(); ++block) {
            const auto& grid = blocks[block].grid;
            std::vector<odl::simulation::SolidProp> solid;
            for (const auto& scenery :
                 {odl::terrain::scenery_of(terrain.objects(block), block, grid, tables, no_shade),
                  odl::terrain::placed_scenery_of(placements, block, grid, tables, no_shade)}) {
                for (const auto& prop : scenery.props) {
                    const auto& drawable = drawable_of(prop.model);
                    if (auto made = odl::simulation::solid_prop(PropRecord::parse(props.record(prop.kind)),
                                                                prop.position, drawable, drawable.initial_pose(),
                                                                prop.transform)) {
                        solid.push_back(std::move(*made));
                    }
                }
            }
            solid_props += solid.size();
            obstacles.set_props(static_cast<std::uint32_t>(block), std::move(solid));
        }
        CHECK(solid_props > 20000);
        const odl::simulation::Paths paths(
            [&](const Vec3& feet, const auto&) { return ground_at(feet.x, feet.z); },
            [&](const Vec3& at) {
                const auto [block, within_x, within_z] = place_at(at.x, at.z);
                const auto water = odl::terrain::water_height_at(block->grid, block->quadtree, within_x, within_z);
                return water && at.y < *water;
            },
            obstacles);

        std::size_t characters = 0;
        std::size_t others = 0;
        std::size_t walked = 0;
        std::size_t left_their_blocks = 0;
        std::size_t steps_into_something = 0;
        struct Alive {
            odl::simulation::ActingCreature acting;
            std::minstd_rand random;
            std::uint32_t number = 0;
            const Block* block = nullptr;
            Vec3 start;
            Vec3 last;
            float farthest = 0;
            std::size_t steps_in_water = 0;
        };
        odl::simulation::WorldFlags flags;
        std::vector<Alive> alive;
        for (const auto& [block, creature] : odl::terrain::placed_creatures_of(placements, monsters, bodies, nullptr,
                                                                               ground_at)) {
            CAPTURE(creature.number);
            if (creature.unseen) {
                continue;
            }
            const auto kind = MonsterRecord::parse(monsters.record(creature.kind));
            obstacles.set_creature(creature.number, odl::simulation::body_of(kind), creature.position);
            if (creature.dormant) {
                continue;
            }
            ++(kind.npc != 0 ? characters : others);
            REQUIRE(kind.npc != 0);
            odl::simulation::CharacterScript script(odl::formats::disassemble_npc_script(scripts.bytecode(kind.npc)),
                                                    static_cast<std::int32_t>(creature.instance));
            std::minstd_rand random(creature.number);
            auto alone = script;
            odl::simulation::Behaviour behaviour;
            for (int step = 0; step < 30; ++step) {
                alone.update(1.0F / 30.0F, {behaviour, flags, random, [](float) { return false; }, std::nullopt});
            }
            const bool strolls =
                behaviour.mode == odl::simulation::Behaviour::goes_about && !alone.orders().destination;
            CHECK(!strolls);
            alive.push_back({.acting = odl::simulation::ActingCreature(creature, kind, 300.0F, std::move(script)),
                             .random = random,
                             .number = creature.number,
                             .block = &blocks[block],
                             .start = creature.position,
                             .last = creature.position});
        }
        for (int step = 0; step < 30 * 120; ++step) {
            for (auto& one : alive) {
                one.acting.update(1.0F / 30.0F,
                                  {paths, odl::simulation::the_open, flags, one.random, std::nullopt});
                const auto at = one.acting.position();
                if (at.x != one.last.x || at.z != one.last.z) {
                    one.steps_in_water += in_water(at.x, at.z);
                    one.farthest = std::max(one.farthest, std::hypot(at.x - one.start.x, at.z - one.start.z));
                    steps_into_something += steps_into(obstacles, one.number, one.acting.body(), one.last, at);
                    obstacles.set_creature(one.number, one.acting.body(), at);
                }
                one.last = at;
            }
        }
        for (const auto& one : alive) {
            CAPTURE(one.number);
            CHECK(!one.acting.gone());
            CHECK(one.steps_in_water == 0);
            walked += one.farthest > 1024.0F;
            left_their_blocks += place_at(one.last.x, one.last.z).block != one.block;
        }
        CHECK(characters == 69);
        CHECK(others == 0);
        CHECK(walked == 25);
        CHECK(left_their_blocks >= 1);
        CHECK(steps_into_something == 0);
    }
}

RELEASE_TEST_CASE("game data: the monsters placed on the overworld stand on its ground, the items at a height of their "
                  "own") {
    using odl::data::BodyTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    using odl::formats::TerrainPlacement;
    using odl::model::Drawable;
    using odl::terrain::ShadeAt;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::vector<TerrainGrid> grids;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            grids.push_back(terrain.grid(block));
        }
        const ShadeAt shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
            constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
            constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);
            if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
                return std::nullopt;
            }
            return grids[static_cast<std::size_t>(z / cells * side + x / cells)]
                .at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells))
                .shade;
        };
        using BoundsVertices = std::map<std::size_t, std::vector<Vec3>>;
        const auto measuring = [&](BoundsVertices& bounds_vertices, auto file_of) {
            return [&bounds_vertices, &folder, file_of](std::size_t number) -> const std::vector<Vec3>* {
                auto found = bounds_vertices.find(number);
                if (found == bounds_vertices.end()) {
                    const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(file_of(number)));
                    REQUIRE(file);
                    const auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
                    auto vertices = odl::level::bounds_vertices(drawable, drawable.initial_pose());
                    found = bounds_vertices.emplace(number, std::move(vertices)).first;
                }
                return &found->second;
            };
        };
        BoundsVertices body_types_measured;
        BoundsVertices item_models_measured;
        const odl::terrain::MonsterTables monster_tables{
            monsters, bodies,
            measuring(body_types_measured,
                      [&](std::size_t body_type) { return bodies.body_type(body_type).model.file; })};
        const odl::terrain::ItemTables item_tables{
            items, item_models,
            measuring(item_models_measured, [&](std::size_t model) { return item_models.find(model)->file; })};

        const auto placements = terrain.placements();
        std::size_t monsters_to_make = 0;
        std::size_t items_to_make = 0;
        for (const auto& placement : placements) {
            const bool made = (placement.flags & TerrainPlacement::Present) != 0 &&
                              (placement.flags & TerrainPlacement::Gone) == 0;
            monsters_to_make += made && placement.kind == TerrainPlacement::Kind::Monster;
            items_to_make += made && placement.kind == TerrainPlacement::Kind::Item;
        }
        CHECK(monsters_to_make == 95);
        CHECK(items_to_make == 6);

        std::size_t made = 0;
        std::size_t unseen = 0;
        std::size_t on_the_ground = 0;
        std::size_t under_the_ground = 0;
        std::size_t blocks_with_monsters = 0;
        std::size_t lying = 0;
        float lowest_item = std::numeric_limits<float>::max();
        float highest_item = std::numeric_limits<float>::lowest();
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            const auto cover_view = [&](const Vec3& position) {
                return position.y -
                       odl::terrain::height_at(grids[block], position.x - corner_x, position.z - corner_z);
            };
            const auto there = odl::terrain::placed_monsters_of(placements, block, grids[block], monster_tables,
                                                                shade_at);
            CHECK(there.refused == 0);
            CHECK(there.without_model == 0);
            unseen += there.unseen;
            blocks_with_monsters += !there.monsters.empty();
            for (const auto& monster : there.monsters) {
                ++made;
                CHECK(monster.radius > 0.0F);
                const float over = cover_view(monster.position);
                on_the_ground += over == 0.0F;
                under_the_ground += over < 0.0F;
            }
            const auto its_items = odl::terrain::placed_items_of(placements, block, grids[block], item_tables,
                                                                 shade_at);
            CHECK(its_items.refused == 0);
            CHECK(its_items.without_model == 0);
            for (const auto& item : its_items.items) {
                ++lying;
                CHECK(item.radius > 0.0F);
                const float over = cover_view(item.position);
                lowest_item = std::min(lowest_item, over);
                highest_item = std::max(highest_item, over);
            }
        }
        CHECK(made + unseen == monsters_to_make);
        // Three are of kinds that are never seen. Of the others, those that keep their height stand on
        // what is built there, two of them under the ground.
        CHECK(unseen == 3);
        CHECK(on_the_ground == 56);
        CHECK(under_the_ground == 2);
        CHECK(blocks_with_monsters == 38);
        CHECK(body_types_measured.size() == 37);
        CHECK(lying == items_to_make);
        CHECK(item_models_measured.size() == 4);
        // The items lie on what is built there, whose height differs between the releases.
        CHECK(lowest_item == doctest::Approx(steam ? 297.104F : 266.85F).epsilon(0.001));
        CHECK(highest_item == doctest::Approx(steam ? 2157.02F : 2191.39F).epsilon(0.001));
    }
}

namespace {

// The image that a texture swap puts in place of a texture, where the game has it.
std::optional<Image> substitute_in(const std::filesystem::path& root, const odl::data::TextureSwap& swap) {
    auto directory = std::optional(root);
    for (std::size_t start = 0; directory && start < swap.folder.size();) {
        const auto end = swap.folder.find('/', start);
        directory = find_file_ignoring_case(*directory, swap.folder.substr(start, end - start));
        start = end + 1;
    }
    const auto path = directory ? find_file_ignoring_case(*directory, swap.substitute + ".bmp") : std::nullopt;
    return path ? std::optional(read_bmp(read_file(*path))) : std::nullopt;
}

} // namespace

RELEASE_TEST_CASE("game data: what the monsters of the levels and of the overworld wear has a bone of their bodies and "
                  "a model, and each of their texture swaps a texture") {
    using odl::data::AttachmentTable;
    using odl::data::BodyTable;
    using odl::data::BodyTextureTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    using odl::data::TextureSwap;
    using odl::formats::TerrainPlacement;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        CHECK(attachments.sockets.size() == 28);
        CHECK(attachments.body_types.size() == bodies.body_types.size());
        CHECK(attachments.replacements.size() == 15);
        CHECK(attachments.shoulder_pairs.size() == 7);
        CHECK(attachments.other_body_types.mirrored_when_odd);
        CHECK(std::count_if(attachments.body_types.begin(), attachments.body_types.end(),
                            [](const auto& rules) { return !rules.mirrored_when_odd; }) == 51);
        const auto has_hair = [](const AttachmentTable::BodyTypeRules& rules) {
            return rules.hair != decltype(rules.hair){};
        };
        CHECK(std::count_if(attachments.body_types.begin(), attachments.body_types.end(), has_hair) == 7);
        CHECK(!has_hair(attachments.other_body_types));
        for (const auto& rules : attachments.body_types) {
            for (const auto item : rules.hair) {
                CHECK((item == 0 || (items.item(item).category == odl::data::ItemRecord::Armour &&
                                     items.item(item).kind == 6)));
            }
        }

        const auto built = [&](const std::string& name) -> std::optional<Drawable> {
            const auto file = name.empty() ? std::nullopt
                                           : find_file_ignoring_case(*folder, ModelTable::opened_file(name));
            return file ? std::optional(Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr)) : std::nullopt;
        };
        std::map<std::size_t, Drawable> bodies_built;
        const auto body_of = [&](std::size_t body_type) -> const Drawable& {
            auto found = bodies_built.find(body_type);
            if (found == bodies_built.end()) {
                auto drawable = built(bodies.body_type(body_type).model.file);
                REQUIRE(drawable);
                found = bodies_built.emplace(body_type, std::move(*drawable)).first;
            }
            return found->second;
        };
        // For each people that the player can pick, the helm and shoulder models that a member shows exist, and its
        // body has the bones for all that it can show.
        constexpr std::size_t peoples_to_pick = 7;
        CHECK(attachments.members_helms.size() == 24);
        CHECK(attachments.members_right_shoulders.size() == 16);
        CHECK(attachments.members_left_shoulders.size() == 16);
        for (const auto* models : {&attachments.members_helms, &attachments.members_right_shoulders,
                                   &attachments.members_left_shoulders}) {
            for (const auto& of_a_model : *models) {
                for (std::size_t people = 0; people < peoples_to_pick; ++people) {
                    for (const auto model : of_a_model.shown_as[people]) {
                        CHECK(item_models.find(static_cast<std::size_t>(model)) != nullptr);
                    }
                }
            }
        }
        for (std::size_t people = 0; people < peoples_to_pick; ++people) {
            for (const bool woman : {false, true}) {
                const auto& body = body_of(odl::data::party_body_type(people, woman));
                for (const auto socket :
                     {odl::level::RightHand, odl::level::LeftHand, odl::level::Helm, odl::level::MembersShield,
                      odl::level::RightShoulder, odl::level::LeftShoulder, odl::level::RightUpperArm,
                      odl::level::LeftUpperArm}) {
                    CAPTURE(people);
                    CAPTURE(socket);
                    CHECK(body.bone_of(attachments.sockets[socket]));
                }
            }
        }
        // Whether the model of an item can be had, attached to a socket or worn on its own
        // skeleton: the latter has to bind to the body's animation number 0.
        std::map<std::pair<std::size_t, std::optional<std::size_t>>, bool> pieces_had;
        const auto can_be_had = [&](std::size_t model, std::optional<std::size_t> worn_by) {
            const auto [found, is_new] = pieces_had.try_emplace({model, worn_by}, false);
            if (!is_new) {
                return found->second;
            }
            const auto* entry = item_models.find(model);
            const auto drawable = entry != nullptr ? built(entry->file) : std::nullopt;
            if (!drawable || (worn_by && drawable->models.empty())) {
                return false;
            }
            found->second = true;
            if (worn_by) {
                const auto& body_type = bodies.body_type(*worn_by);
                found->second = false;
                for (const auto& animation : bodies.animations(body_type, body_type.style)) {
                    const auto file = animation.number == 0
                                          ? find_file_ignoring_case(*folder, ModelTable::opened_file(animation.file))
                                          : std::nullopt;
                    if (file) {
                        found->second = odl::model::Animation::bind(Gr2Scene::parse(read_file(*file)), 0,
                                                                    drawable->models.front())
                                            .has_value();
                        break;
                    }
                }
            }
            return found->second;
        };
        const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
        CHECK(textures.armour_sets.size() == 9);
        CHECK(textures.armour_set_of.size() == bodies.body_types.size());
        REQUIRE(textures.variants.size() == 2);
        CHECK(textures.variants[0].body_type == 24);
        CHECK(textures.variants[1].body_type == 25);
        const odl::level::GearTables gear{items, item_models, attachments, textures};

        // Whether each texture swap of a monster replaces a texture of its body: the game applies
        // none whose dimensions differ from the texture's.
        const auto rules =
            odl::data::TextureRules::parse(read_file(imported / odl::data::TextureRules::file_name));
        const auto cache_dir = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(cache_dir);
        const auto cached = [&](std::string_view name) -> std::optional<Image> {
            const auto path = find_file_ignoring_case(*cache_dir, name);
            return path ? std::optional(read_image(read_file(*path))) : std::nullopt;
        };
        const auto substitute_of = [&](const TextureSwap& swap) { return substitute_in(root, swap); };
        std::map<std::pair<std::size_t, std::vector<TextureSwap>>, bool> looks;
        const auto can_be_dressed = [&](std::size_t body_type, const std::vector<TextureSwap>& swaps) {
            const auto [found, is_new] = looks.try_emplace({body_type, swaps}, false);
            if (is_new) {
                const auto file =
                    find_file_ignoring_case(*folder, ModelTable::opened_file(bodies.body_type(body_type).model.file));
                REQUIRE(file);
                auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), rules, cached);
                const auto before = drawable.textures;
                found->second = drawable.swap_textures(swaps, substitute_of) == swaps.size();
                for (std::size_t i = 0; i < before.size(); ++i) {
                    CHECK(drawable.textures[i].traits == before[i].traits);
                    CHECK(drawable.textures[i].image.width == before[i].image.width);
                    CHECK(drawable.textures[i].image.height == before[i].image.height);
                    // No swap is of an alpha-tested texture: the colour key shows nowhere.
                    const bool swapped = drawable.textures[i].image != before[i].image;
                    CHECK_FALSE((swapped && before[i].traits.has(odl::data::TextureTraits::AlphaTested)));
                }
            }
            return found->second;
        };

        struct Dressed {
            std::size_t creatures = 0;
            std::size_t mirrored = 0;
            std::size_t dressed = 0;
            std::size_t pieces = 0;
            std::size_t put_away = 0;
            std::size_t on_their_own_skeleton = 0;
            std::size_t with_other_textures = 0;
            std::set<std::string> bones;
        };
        Dressed in_the_levels;
        std::size_t without_a_bone = 0;
        std::size_t without_a_model = 0;
        std::size_t without_a_texture = 0;
        std::size_t with_a_shield = 0;
        std::size_t without_a_guard = 0;
        const auto actions =
            odl::data::ActionTable::parse(read_file(imported / odl::data::ActionTable::file_name));
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects_path = find_file_ignoring_case(path.parent_path(), path.stem().string() + ".bol");
            if (!objects_path) {
                continue;
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto objects = LevelObjects::parse(read_file(*objects_path));
            const auto bare = odl::level::placed_creatures(objects, monsters, bodies, bsp, false);
            const auto placed = odl::level::placed_creatures(objects, monsters, bodies, bsp, false, &gear);
            REQUIRE(placed.creatures.size() == bare.creatures.size());
            for (std::size_t i = 0; i < placed.creatures.size(); ++i) {
                const auto& creature = placed.creatures[i];
                CHECK(creature.number >= odl::level::first_placed_creature);
                CHECK(creature.position == bare.creatures[i].position);
                CHECK(creature.transform == (creature.mirrored ? odl::model::mirrored(bare.creatures[i].transform)
                                                               : bare.creatures[i].transform));
                CHECK(bare.creatures[i].gear.empty());
                CHECK(bare.creatures[i].swaps.empty());
                if (creature.unseen) {
                    continue;
                }
                if (!creature.swaps.empty()) {
                    ++in_the_levels.with_other_textures;
                    without_a_texture += !can_be_dressed(creature.body_type, creature.swaps);
                }
                if (creature.shield > 0) {
                    ++with_a_shield;
                    const auto& body_type = bodies.body_type(creature.body_type);
                    const auto had = bodies.animations(body_type, body_type.style);
                    const auto wanted = odl::simulation::animations_of({odl::level::creature_action::guard},
                                                                       creature.body_type, actions);
                    without_a_guard += !std::ranges::all_of(wanted, [&](std::uint8_t number) {
                        return std::ranges::any_of(
                            had, [&](const auto& animation) { return animation.number == number; });
                    });
                }
                ++in_the_levels.creatures;
                in_the_levels.mirrored += creature.mirrored;
                in_the_levels.dressed += !creature.gear.empty();
                for (const auto& piece : creature.gear) {
                    ++in_the_levels.pieces;
                    if (piece.socket) {
                        const auto& bone = attachments.sockets.at(*piece.socket);
                        in_the_levels.bones.insert(bone);
                        without_a_bone += !body_of(creature.body_type).bone_of(bone);
                        without_a_model += !can_be_had(piece.model, std::nullopt);
                    } else {
                        ++in_the_levels.on_their_own_skeleton;
                        without_a_model += !can_be_had(piece.model, creature.body_type);
                    }
                }
            }
        }
        CHECK(without_a_bone == 0);
        CHECK(without_a_model == 0);
        CHECK(with_a_shield == 97);
        CHECK(without_a_guard == 0);
        CHECK(in_the_levels.creatures == (steam ? 256 : 254));
        CHECK(in_the_levels.mirrored == (steam ? 99 : 98));
        CHECK(in_the_levels.dressed == (steam ? 130 : 129));
        CHECK(without_a_texture == 0);
        // Four more than the items of the records: the hair of the thralls of one level.
        CHECK(in_the_levels.pieces == (steam ? 268 : 265));
        CHECK(in_the_levels.on_their_own_skeleton == 3);
        CHECK(in_the_levels.bones.size() == 10);
        CHECK(in_the_levels.bones.contains(attachments.sockets.at(odl::level::Hair)));
        // Two trolls with hair on their heads, and a man with a scar.
        CHECK(in_the_levels.with_other_textures == 3);

        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);
        const auto placements = terrain.placements();
        std::map<std::size_t, std::vector<Vec3>> bounds_vertices;
        const odl::terrain::MonsterTables tables{
            monsters,
            bodies,
            [&](std::size_t body_type) -> const std::vector<Vec3>* {
                auto found = bounds_vertices.find(body_type);
                if (found == bounds_vertices.end()) {
                    const auto& drawable = body_of(body_type);
                    found = bounds_vertices.emplace(body_type,
                                                    odl::level::bounds_vertices(drawable, drawable.initial_pose()))
                                .first;
                }
                return &found->second;
            },
            &gear,
            [&](std::size_t body_type, std::string_view bone) { return body_of(body_type).bone_of(bone); },
            can_be_had,
            can_be_dressed};
        std::set<std::size_t> blocks;
        for (const auto& placement : placements) {
            if (placement.kind == TerrainPlacement::Kind::Monster) {
                const auto along = [](float distance) {
                    return static_cast<std::size_t>(std::clamp(distance / Terrain::block_size, 0.0F,
                                                               static_cast<float>(Terrain::blocks_per_side - 1)));
                };
                blocks.insert(along(placement.position.z) * Terrain::blocks_per_side + along(placement.position.x));
            }
        }
        Dressed on_the_overworld;
        std::size_t left_out = 0;
        for (const auto block : blocks) {
            CAPTURE(block);
            const auto there = odl::terrain::placed_monsters_of(
                placements, block, terrain.grid(block), tables,
                [](std::int32_t, std::int32_t) { return std::optional<std::uint8_t>(255); });
            left_out += there.pieces_skipped;
            on_the_overworld.creatures += there.monsters.size();
            const auto handedness = [](const odl::model::Matrix& axes) {
                return axes[0] * (axes[5] * axes[10] - axes[6] * axes[9]) -
                       axes[1] * (axes[4] * axes[10] - axes[6] * axes[8]) +
                       axes[2] * (axes[4] * axes[9] - axes[5] * axes[8]);
            };
            const bool as_stored = handedness(odl::model::world_transform({}, {}, 1.0F)) < 0.0F;
            for (const auto& monster : there.monsters) {
                on_the_overworld.mirrored += (handedness(monster.transform) < 0.0F) != as_stored;
            }
            std::set<std::size_t> wearing;
            for (const auto& piece : there.pieces) {
                REQUIRE(piece.monster < there.monsters.size());
                if (piece.scale_relative_to_body == 0.0F) {
                    ++on_the_overworld.put_away;
                    continue;
                }
                wearing.insert(piece.monster);
                ++on_the_overworld.pieces;
                on_the_overworld.on_their_own_skeleton += !piece.bone;
                CHECK(piece.scale_relative_to_body > 0.0F);
            }
            on_the_overworld.dressed += wearing.size();
            for (const auto& look : there.dressed) {
                REQUIRE(look.monster < there.monsters.size());
                CHECK(!look.swaps.empty());
                ++on_the_overworld.with_other_textures;
            }
        }
        CHECK(left_out == 0);
        CHECK(on_the_overworld.creatures == 92);
        CHECK(on_the_overworld.mirrored == 25);
        // Eight of them have the hair of their bodies, and four of those nothing else.
        CHECK(on_the_overworld.dressed == 48);
        CHECK(on_the_overworld.pieces == 92);
        // Bows, their arrows and weapons to throw, not drawn until a creature takes them in its hand.
        CHECK(on_the_overworld.put_away == 68);
        CHECK(on_the_overworld.on_their_own_skeleton == 0);
        // Those in armour among the ones that the game dresses as the party.
        CHECK(on_the_overworld.with_other_textures == 6);
        CHECK(std::all_of(looks.begin(), looks.end(), [](const auto& look) { return look.second; }));
        CHECK(looks.size() == 8);
    }
}

RELEASE_TEST_CASE("game data: every monster that strikes has the animations of each move of its body type") {
    using odl::data::ActionTable;
    using odl::data::AttachmentTable;
    using odl::data::BodyTable;
    using odl::data::BodyTextureTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    namespace action = odl::level::creature_action;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
        const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
        const auto actions = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const odl::level::GearTables gear{items, item_models, attachments, textures};

        // The records that strike, the body types that lack an animation for a move, and the records that lack one
        // for a move of a leap or for a step.
        std::set<std::size_t> strike;
        std::set<std::size_t> without_a_move;
        std::set<std::size_t> without_a_leaping_move;
        std::set<std::size_t> without_a_step;
        // A record rolls what it holds, so each is made several times.
        constexpr std::uint32_t makes = 16;
        for (std::size_t id = 1; id <= monsters.count(); ++id) {
            const auto kind = MonsterRecord::parse(monsters.record(id));
            for (std::uint32_t number = 0; number < makes; ++number) {
                odl::level::Spawn spawn;
                spawn.monster = static_cast<std::uint16_t>(id);
                spawn.number = odl::level::first_placed_creature + number;
                const auto creature = odl::level::spawned(
                    spawn, monsters, bodies, false, [](const Vec3&) { return std::optional<Vec3>(); }, &gear);
                if (!creature || creature->weapon == 0 || kind.chances.strike <= 0) {
                    continue;
                }
                const auto& weapon = items.item(creature->weapon);
                if (weapon.kind != 0) {
                    continue;
                }
                const auto& body_type = bodies.body_type(creature->body_type);
                const auto had = bodies.animations(body_type, body_type.style);
                const auto has_all = [&](const std::set<std::size_t>& of) {
                    return std::ranges::all_of(
                        odl::simulation::animations_of(of, creature->body_type, actions), [&](std::uint8_t wanted) {
                            return std::ranges::any_of(had, [&](const auto& one) { return one.number == wanted; });
                        });
                };
                odl::rules::Attacker who{.body_type = creature->body_type,
                                         .kind = creature->kind,
                                         .instance = creature->instance,
                                         .weapon = creature->weapon,
                                         .stance = weapon.stance,
                                         .claws = weapon.has(ItemRecord::Claw),
                                         .bites = weapon.has(ItemRecord::Bite)};
                strike.insert(id);
                if (!has_all(odl::rules::attack_actions(who))) {
                    without_a_move.insert(creature->body_type);
                }
                who.leaps = true;
                if (kind.chances.leap > 0 && !has_all(odl::rules::attack_actions(who))) {
                    without_a_leaping_move.insert(id);
                }
                const bool steps = kind.chances.step_aside > 0 || kind.chances.step_back > 0;
                if (steps && !has_all({action::step_right, action::step_left, action::step_back})) {
                    without_a_step.insert(id);
                }
            }
        }
        CHECK(strike.size() > 300);
        // Five body types share one set of animations, which has none for the plain attack that is their only move.
        CHECK(without_a_move == std::set<std::size_t>{32, 49, 64, 66, 75});
        CHECK(without_a_leaping_move.empty());
        CHECK(without_a_step.empty());
    }
}

RELEASE_TEST_CASE("game data: a monster with a bow or a weapon to throw has the animation of its shot and the "
                  "models that it holds") {
    using odl::data::ActionTable;
    using odl::data::AttachmentTable;
    using odl::data::BodyTable;
    using odl::data::BodyTextureTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
        const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
        const auto actions = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const odl::level::GearTables gear{items, item_models, attachments, textures};

        // The records that shoot or throw, with the body types that lack the animation and the records that have
        // nothing to show for the weapon or for what flies.
        std::set<std::size_t> shoot;
        std::set<std::size_t> throwing;
        std::set<std::size_t> without_the_animation;
        std::set<std::size_t> without_a_model;
        // A record rolls what it holds, so each is made several times.
        constexpr std::uint32_t makes = 16;
        for (std::size_t id = 1; id <= monsters.count(); ++id) {
            const auto kind = MonsterRecord::parse(monsters.record(id));
            for (std::uint32_t number = 0; number < makes; ++number) {
                odl::level::Spawn spawn;
                spawn.monster = static_cast<std::uint16_t>(id);
                spawn.number = odl::level::first_placed_creature + number;
                const auto creature = odl::level::spawned(
                    spawn, monsters, bodies, false, [](const Vec3&) { return std::optional<Vec3>(); }, &gear);
                if (!creature || creature->ranged_weapon == 0 || kind.chances.strike <= 0) {
                    continue;
                }
                const auto& weapon = items.item(creature->ranged_weapon);
                REQUIRE((weapon.kind == 1 || weapon.kind == 2));
                const bool thrown = weapon.kind == 1;
                (thrown ? throwing : shoot).insert(id);
                const auto missile = thrown ? creature->ranged_weapon : weapon.projectile_item;
                REQUIRE(missile != 0);
                REQUIRE(missile <= items.count());
                // An arrow is gone when it meets a wall. A thrown weapon is not one.
                CHECK((items.item(missile).category == ItemRecord::Ammunition) == !thrown);
                if (item_models.find(items.item(missile).world_model) == nullptr ||
                    creature->put_away.size() != (thrown ? 1U : 2U)) {
                    without_a_model.insert(id);
                }
                const auto& body_type = bodies.body_type(creature->body_type);
                const auto had = bodies.animations(body_type, body_type.style);
                const auto shot = odl::rules::shot_of(creature->body_type, thrown);
                const bool has_it = std::ranges::all_of(
                    odl::simulation::animations_of({shot.action}, creature->body_type, actions),
                    [&](std::uint8_t wanted) {
                        return std::ranges::any_of(had, [&](const auto& one) { return one.number == wanted; });
                    });
                if (!has_it) {
                    without_the_animation.insert(creature->body_type);
                }
            }
        }
        CHECK(shoot.size() > 40);
        CHECK(throwing.size() > 20);
        CHECK(without_the_animation.empty());
        CHECK(without_a_model.empty());
    }
}

RELEASE_TEST_CASE("game data: every look that a member of the party picks has its textures on the body, and its hair "
                  "a model") {
    using odl::data::AttachmentTable;
    using odl::data::BodyTable;
    using odl::data::BodyTextureTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::Look;
    using odl::data::ModelTable;
    using odl::data::TextureSwap;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
        const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
        const auto rules = odl::data::TextureRules::parse(read_file(imported / odl::data::TextureRules::file_name));
        const odl::level::GearTables gear{items, item_models, attachments, textures};
        const auto folder = find_file_ignoring_case(root, "grn_model");
        const auto cache_dir = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(folder);
        REQUIRE(cache_dir);
        const auto cached = [&](std::string_view name) -> std::optional<Image> {
            const auto path = find_file_ignoring_case(*cache_dir, name);
            return path ? std::optional(read_image(read_file(*path))) : std::nullopt;
        };
        const auto scene_of = [&](const std::string& name) {
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(name));
            REQUIRE(file);
            return Gr2Scene::parse(read_file(*file));
        };

        // The nine body types that the player picks from, and the four of the monsters that the game
        // dresses as the party.
        std::vector<std::int32_t> with_looks;
        for (const auto& member : textures.members) {
            with_looks.push_back(member.body_type);
        }
        CHECK(with_looks == std::vector<std::int32_t>{30, 32, 33, 49, 64, 65, 66, 75, 76, 78, 80, 81, 82});

        std::map<std::string, std::optional<Image>> substitutes;
        const auto substitute_of = [&](const TextureSwap& swap) {
            const auto [found, is_new] = substitutes.try_emplace(swap.folder + swap.substitute);
            if (is_new) {
                found->second = substitute_in(root, swap);
            }
            return found->second;
        };
        // The thrall guard is named like a thrall of the party, but of those textures its model has only the boots
        // and the belt.
        constexpr std::int32_t thrall_guard = 78;
        // The (armour kind, part) pairs that items texture, according to what a monster shows of them if its body type
        // is one that the game dresses as the party.
        std::set<std::pair<std::size_t, std::size_t>> worn_as;
        const auto* dressed_as_the_party = textures.member(80);
        REQUIRE(dressed_as_the_party != nullptr);
        MonsterRecord wearer;
        wearer.body_type = 80;
        for (std::size_t item = 1; item <= items.count(); ++item) {
            const std::array<std::uint16_t, 1> worn{static_cast<std::uint16_t>(item)};
            for (const auto& swap : odl::level::texture_swaps_of(wearer, 0, worn, gear)) {
                for (std::size_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
                    for (std::size_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
                        if (dressed_as_the_party->armour[0][kind][part] == swap) {
                            worn_as.insert({kind, part});
                        }
                    }
                }
            }
        }
        std::size_t looks = 0;
        std::set<int> kinds_without_a_file;
        std::set<std::pair<std::size_t, std::size_t>> worn_without_a_file;
        for (const auto& member : textures.members) {
            CAPTURE(member.body_type);
            auto drawable = Drawable::build(
                scene_of(bodies.body_type(static_cast<std::size_t>(member.body_type)).model.file), rules, cached);
            const auto before = drawable.textures;
            // The game puts the colours alone of a substitute in two masks, and in nothing else
            // that is not opaque all over.
            std::vector<bool> opaque;
            for (const auto& texture : before) {
                bool all_over = !texture.traits.has(odl::data::TextureTraits::AlphaTested);
                for (std::size_t at = 3; all_over && at < texture.image.rgba.size(); at += 4) {
                    all_over = texture.image.rgba[at] == std::byte{255};
                }
                opaque.push_back(all_over);
            }
            const auto dressed_with = [&](std::span<const TextureSwap> swaps) {
                const auto swapped = drawable.swap_textures(swaps, substitute_of, Drawable::SubstituteGives::Colours);
                for (std::size_t i = 0; i < before.size(); ++i) {
                    if (drawable.textures[i].image != before[i].image) {
                        CHECK((opaque[i] || before[i].name.starts_with("MASK_")));
                        drawable.textures[i].image = before[i].image;
                    }
                }
                ++looks;
                return swapped;
            };
            const auto has_a_file = [&](const TextureSwap& swap) { return substitute_of(swap).has_value(); };
            const auto to_replace = [&](std::span<const TextureSwap> swaps) {
                return static_cast<std::size_t>(std::count_if(swaps.begin(), swaps.end(), [&](const TextureSwap& swap) {
                    return has_a_file(swap) && (member.body_type != thrall_guard || swap.original.ends_with("_BOOTS") ||
                                                swap.original.ends_with("_BELT"));
                }));
            };
            for (std::uint8_t skin = 0; skin < Look::skins; ++skin) {
                CAPTURE(int{skin});
                for (std::uint8_t colour = 0; colour < Look::hair_colours; ++colour) {
                    CAPTURE(int{colour});
                    const auto bare =
                        odl::level::texture_swaps_of_member(member.body_type, {skin, 0, colour}, {}, textures);
                    CHECK(std::all_of(bare.begin(), bare.end(), has_a_file));
                    CHECK(dressed_with(bare) == to_replace(bare));
                }
                for (std::uint8_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
                    CAPTURE(int{kind});
                    const auto swaps = odl::level::texture_swaps_of_member(member.body_type, {skin, 0, 0},
                                                                           {kind, kind, kind, kind, kind}, textures);
                    const auto armour = std::span(swaps).last(BodyTextureTable::armour_parts);
                    for (std::size_t i = 0; i < armour.size(); ++i) {
                        // The parts are in reverse order.
                        const std::pair<std::size_t, std::size_t> worn{kind, armour.size() - 1 - i};
                        if (!has_a_file(armour[i])) {
                            kinds_without_a_file.insert(kind);
                            if (worn_as.contains(worn)) {
                                worn_without_a_file.insert(worn);
                            }
                        }
                    }
                    CHECK(dressed_with(armour) == to_replace(armour));
                }
            }
        }
        CHECK(looks == 13 * 3 * 22);
        // The game has the torso alone of four kinds of armour, or less.
        CHECK(kinds_without_a_file == std::set<int>{2, 9, 11, 12, 16});
        // Of what an item puts on a body, the gloves of kind 2 have no file for five of the
        // peoples, and the torso of kind 12 has one for the women alone.
        CHECK(worn_as.size() == 74);
        CHECK(worn_without_a_file == std::set<std::pair<std::size_t, std::size_t>>{{2, BodyTextureTable::Hands},
                                                                                   {12, BodyTextureTable::Torso}});

        std::vector<std::int32_t> with_hair_to_pick;
        std::map<std::pair<std::int32_t, std::uint16_t>, bool> hair_had;
        std::size_t without_a_model = 0;
        for (const auto& picked : attachments.picked_hair) {
            CAPTURE(picked.body_type);
            with_hair_to_pick.push_back(picked.body_type);
            const auto& body_type = bodies.body_type(static_cast<std::size_t>(picked.body_type));
            for (std::size_t number = 0; number < picked.of_a_look.size(); ++number) {
                for (std::size_t helm = 0; helm < AttachmentTable::helm_kinds; ++helm) {
                    const auto item = picked.of_a_look[number][helm];
                    if (item == 0) {
                        continue;
                    }
                    const auto [found, is_new] = hair_had.try_emplace({picked.body_type, item}, false);
                    if (is_new) {
                        const auto hair = odl::level::hair_of(picked.body_type, Look::numbered(number), helm, gear);
                        if (hair) {
                            const auto worn =
                                Drawable::build(scene_of(item_models.find(hair->model)->file), {}, nullptr);
                            found->second = !worn.meshes.empty();
                            // Hair in place of the body's own is skinned to the body's skeleton.
                            for (const auto& animation : bodies.animations(body_type, body_type.style)) {
                                if (!hair->socket && animation.number == 0) {
                                    found->second = !worn.models.empty() &&
                                                    odl::model::Animation::bind(scene_of(animation.file), 0,
                                                                                worn.models.front())
                                                        .has_value();
                                    break;
                                }
                            }
                        }
                    }
                    without_a_model += !found->second;
                }
            }
        }
        CHECK(with_hair_to_pick == std::vector<std::int32_t>{30, 32, 49, 64, 65, 66, 81});
        CHECK(without_a_model == 0);
        CHECK(hair_had.size() == 196);
    }
}

TEST_CASE("game data: the two releases dress their creatures alike") {
    using odl::data::AttachmentTable;
    using odl::data::BodyTextureTable;
    const auto installs = install_dirs();
    if (installs.size() != 2) {
        return;
    }
    const auto& imported = imported_from(installs[0]);
    const auto& other = imported_from(installs[1]);

    const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
    const auto other_attachments = AttachmentTable::parse(read_file(other / AttachmentTable::file_name));
    CHECK(attachments.sockets == other_attachments.sockets);
    CHECK(attachments.body_types == other_attachments.body_types);
    CHECK(attachments.other_body_types == other_attachments.other_body_types);
    CHECK(attachments.replacements == other_attachments.replacements);
    CHECK(attachments.shoulder_pairs == other_attachments.shoulder_pairs);
    CHECK(attachments.picked_hair == other_attachments.picked_hair);
    CHECK(attachments.members_helms == other_attachments.members_helms);
    CHECK(attachments.members_right_shoulders == other_attachments.members_right_shoulders);
    CHECK(attachments.members_left_shoulders == other_attachments.members_left_shoulders);

    const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
    const auto other_textures = BodyTextureTable::parse(read_file(other / BodyTextureTable::file_name));
    CHECK(textures.armour_sets == other_textures.armour_sets);
    CHECK(textures.armour_set_of == other_textures.armour_set_of);
    CHECK(textures.armour_set_of_other_body_types == other_textures.armour_set_of_other_body_types);
    CHECK(textures.variant_folder == other_textures.variant_folder);
    CHECK(textures.variants == other_textures.variants);
    CHECK(textures.members == other_textures.members);
}

RELEASE_TEST_CASE("game data: the lights of a level and of its props reach most of the props placed in it, and its "
                  "walls") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto prop_lights = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        // Each model in its initial pose, without its textures.
        struct Shape {
            Drawable drawable;
            odl::model::Pose pose;
        };
        std::map<std::size_t, std::optional<Shape>> shapes;
        const auto shape_of = [&](std::size_t model) -> const std::optional<Shape>& {
            auto found = shapes.find(model);
            if (found == shapes.end()) {
                std::optional<Shape> shape;
                const auto name = ModelTable::opened_file(table.models[model].file);
                if (find_file_ignoring_case(*folder, name)) {
                    auto drawable = prop_drawable(*folder, table, model);
                    auto pose = drawable.initial_pose();
                    shape = Shape{std::move(drawable), std::move(pose)};
                }
                found = shapes.emplace(model, std::move(shape)).first;
            }
            return found->second;
        };

        std::size_t levels = 0;
        std::size_t in_no_light = 0;
        std::size_t in_more_than_two_lights = 0;
        std::size_t most_lights = 0;
        std::size_t lit_at_their_edge_alone = 0;
        std::size_t lit_fire_logs = 0;
        std::size_t carried = 0;
        std::size_t emitters = 0;
        std::size_t emitters_left_out = 0;
        std::size_t left_out = 0;
        std::size_t lights_at_a_bone = 0;
        std::size_t bones_outside_their_prop = 0;
        std::size_t lit_by_a_prop = 0;
        std::size_t painted = 0;
        std::size_t painted_to_no_effect = 0;
        std::size_t samples_raised = 0;
        std::size_t samples_of_water_changed = 0;
        std::size_t levels_painted = 0;
        std::size_t lit_by_their_models = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects = find_file_ignoring_case(root, path.stem().string() + ".bol");
            if (!objects) {
                continue;
            }
            ++levels;
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto companion = [&](const char* extension) {
                const auto file = find_file_ignoring_case(root, path.stem().string() + extension);
                return file ? read_file(*file) : std::vector<std::byte>{};
            };
            auto lights =
                odl::level::point_lights(LevelLights::parse(companion(".lgt"), companion(".rgb"), companion(".int")));
            const auto lights_of_the_level = lights.size();
            const auto placed =
                odl::level::placed_props(LevelObjects::parse(read_file(*objects)), kinds, table, bsp);
            std::vector<odl::level::WallLight> on_walls;
            for (const auto& prop : placed.props) {
                const auto& shape = shape_of(prop.model);
                const auto kind = PropRecord::parse(kinds.record(prop.kind));
                const auto bone_position = [&](std::string_view bone) {
                    return shape ? odl::level::bone_world_position(shape->drawable, shape->pose, prop.transform, bone)
                                 : std::nullopt;
                };
                const auto its_lights = odl::level::carried_lights(prop_lights, prop, kind, bone_position);
                const auto its_emitter = odl::level::carried_emitter(prop_lights, prop, kind, bone_position);
                emitters += its_emitter.has_value();
                emitters_left_out += kind.emitter > 0 && !its_emitter;
                const auto its_wall_lights = odl::level::wall_lights(prop_lights, prop, kind, bone_position);
                on_walls.insert(on_walls.end(), its_wall_lights.begin(), its_wall_lights.end());
                const auto of_its_kind = prop_lights.of(prop.kind, kind.emitter > 0);
                left_out += static_cast<std::size_t>(std::ranges::count_if(
                                of_its_kind, [](const auto& light) { return !light.on_walls; })) -
                            its_lights.size();
                lights.insert(lights.end(), its_lights.begin(), its_lights.end());
                for (const auto& light : of_its_kind) {
                    if (!shape || light.on_walls || light.of_bone != 1.0F || light.offset != odl::formats::Vec3{}) {
                        continue;
                    }
                    const auto bone =
                        odl::level::bone_world_position(shape->drawable, shape->pose, prop.transform, light.bone);
                    const auto sphere = odl::level::bounding_sphere_of(shape->drawable, shape->pose, prop.transform);
                    REQUIRE(bone);
                    REQUIRE(sphere);
                    ++lights_at_a_bone;
                    const auto away = std::hypot(bone->x / 16.0F - sphere->centre.x, bone->y / 16.0F - sphere->centre.y,
                                                 bone->z / 16.0F - sphere->centre.z);
                    bones_outside_their_prop += away > sphere->radius;
                }
            }
            carried += lights.size() - lights_of_the_level;

            std::vector<std::uint32_t> sizes;
            for (const auto& texture : LevelTextures::parse(read_companion(path, "twd")).textures) {
                sizes.push_back(texture.size);
            }
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            auto mesh = odl::level::LevelMesh::build(bsp, sizes, &lightmaps);
            const auto unpainted = mesh.lightmap.rgba;
            // The BSP tree that the game paints by, from node 0, is that of the level's first model.
            REQUIRE(!bsp.models.empty());
            CHECK(bsp.models.front().head_nodes[0] == 0);
            std::size_t raised_here = 0;
            for (const auto& light : on_walls) {
                const auto raised = odl::level::paint(mesh, bsp, light);
                painted_to_no_effect += raised == 0;
                raised_here += raised;
            }
            painted += on_walls.size();
            samples_raised += raised_here;
            levels_painted += raised_here != 0;
            for (const auto& patch : mesh.patches) {
                const auto& info = bsp.texture_infos[bsp.faces[patch.face].texture_info];
                if ((info.texture_flags() & odl::level::water_flag) == 0) {
                    continue;
                }
                for (std::uint32_t y = 0; y < patch.height; ++y) {
                    for (std::uint32_t x = 0; x < patch.width; ++x) {
                        const auto at = (std::size_t{patch.y + y} * mesh.lightmap.width + patch.x + x) * 4;
                        samples_of_water_changed +=
                            !std::equal(unpainted.begin() + static_cast<std::ptrdiff_t>(at),
                                        unpainted.begin() + static_cast<std::ptrdiff_t>(at + 4),
                                        mesh.lightmap.rgba.begin() + static_cast<std::ptrdiff_t>(at));
                    }
                }
            }
            // Painting never darkens a sample, and samples change only where a light raised them.
            CHECK((raised_here != 0) == (mesh.lightmap.rgba != unpainted));
            CHECK(std::ranges::equal(unpainted, mesh.lightmap.rgba,
                                     [](std::byte before, std::byte after) { return before <= after; }));
            for (const auto& prop : placed.props) {
                const auto& shape = shape_of(prop.model);
                if (prop.hidden || !shape) {
                    continue;
                }
                const auto sphere = odl::level::bounding_sphere_of(shape->drawable, shape->pose, prop.transform);
                REQUIRE(sphere);
                const auto factors = prop_lights.factors_of(prop.kind, table.models[prop.model]);
                lit_by_their_models += std::ranges::binary_search(prop_lights.lit_by_their_models, prop.kind);
                const auto lighting = odl::level::lighting_of(lights, bsp, sphere->centre, sphere->radius, factors);
                in_no_light += lighting.lights.empty();
                in_more_than_two_lights += lighting.lights.size() > 2;
                most_lights = std::max(most_lights, lighting.lights.size());
                bool by_a_prop = false;
                for (const auto& light : lighting.lights) {
                    REQUIRE(light.source < lights.size());
                    if (light.source < lights_of_the_level) {
                        CHECK(odl::level::has_line_of_sight(bsp, lights[light.source].position, sphere->centre));
                    } else {
                        by_a_prop = true;
                    }
                }
                lit_by_a_prop += by_a_prop;
                const bool has_ambient = lighting.ambient != odl::level::Colour{};
                lit_at_their_edge_alone += !lighting.lights.empty() && !has_ambient;
                CHECK((!has_ambient || !lighting.lights.empty()));
                // The logs in the two fireplaces of the inn, in the light of their own fire.
                if (path.stem() == "Inn21" && table.models[prop.model].file == "firelogsA.grn") {
                    lit_fire_logs += lighting.lights.size() >= 2 && has_ambient;
                }
            }
        }
        std::size_t models_measured_in_part = 0;
        for (const auto& [number, shape] : shapes) {
            if (!shape) {
                continue;
            }
            const auto& drawable = shape->drawable;
            models_measured_in_part += std::ranges::any_of(drawable.meshes, [&](const auto& mesh) {
                return mesh.name.starts_with("NOCOLL_") || drawable.models.at(mesh.model).name.starts_with("NOCOLL_");
            });
        }
        CHECK(models_measured_in_part == 0);
        CHECK(levels == (steam ? 42 : 40));
        CHECK(lit_fire_logs == 2);
        CHECK(carried == (steam ? 581 : 567));
        CHECK(emitters == (steam ? 428 : 417));
        CHECK(emitters_left_out == 0);
        CHECK(left_out == 0);
        CHECK(lights_at_a_bone == (steam ? 278 : 268));
        CHECK(bones_outside_their_prop == 0);
        CHECK(lit_by_a_prop == (steam ? 1107 : 1072));
        CHECK(in_no_light == (steam ? 299 : 298));
        CHECK(in_more_than_two_lights == (steam ? 1567 : 1504));
        CHECK(most_lights == 30);
        CHECK(lit_at_their_edge_alone == 235);
        CHECK(painted == (steam ? 325 : 314));
        CHECK(painted_to_no_effect == (steam ? 21 : 16));
        CHECK(samples_raised == (steam ? 187825 : 187522));
        CHECK(samples_of_water_changed == 13);
        CHECK(levels_painted == (steam ? 34 : 33));
        CHECK(lit_by_their_models == 493);
    }
}

RELEASE_TEST_CASE("game data: the imported prop lights are of kinds the game has, at bones their models have") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto table = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        CHECK(table.lights.size() == (steam ? 106 : 104));
        std::set<std::uint16_t> kinds_with_lights;
        std::set<std::uint16_t> kinds_that_paint;
        std::set<std::string> bones;
        std::size_t with_emitter = 0;
        std::size_t at_a_bone = 0;
        std::size_t without_their_bone = 0;
        std::size_t painted = 0;
        std::size_t painted_with_emitter = 0;
        std::size_t painted_at_a_bone = 0;
        std::size_t painted_in_the_colour_carried = 0;
        for (std::size_t i = 0; i < table.lights.size(); ++i) {
            const auto& light = table.lights[i];
            CAPTURE(light.kind);
            if (light.on_walls) {
                // A light is painted where the kind has just been given one to carry, with that one's range.
                REQUIRE(i > 0);
                auto carried = table.lights[i - 1];
                painted_in_the_colour_carried += carried.colour == light.colour;
                carried.colour = light.colour;
                carried.on_walls = true;
                CHECK(carried == light);
                ++painted;
                painted_with_emitter += light.with_emitter;
                painted_at_a_bone += !light.bone.empty();
                kinds_that_paint.insert(light.kind);
                continue;
            }
            kinds_with_lights.insert(light.kind);
            with_emitter += light.with_emitter;
            REQUIRE(light.kind < kinds.count());
            const auto kind = PropRecord::parse(kinds.record(light.kind));
            REQUIRE(kind.model > 0);
            REQUIRE(static_cast<std::size_t>(kind.model) < models.models.size());
            CHECK((!light.with_emitter || kind.emitter > 0));
            CHECK(light.range >= 512.0F);
            CHECK(light.range <= 32768.0F);
            if (light.bone.empty()) {
                continue;
            }
            ++at_a_bone;
            bones.insert(light.bone);
            const auto name = ModelTable::opened_file(models.models[static_cast<std::size_t>(kind.model)].file);
            const auto file = find_file_ignoring_case(*folder, name);
            REQUIRE(file);
            const auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
            without_their_bone += !drawable.bone_position(drawable.initial_pose(), light.bone);
        }
        CHECK(kinds_with_lights.size() == (steam ? 65 : 64));
        CHECK(with_emitter == (steam ? 34 : 33));
        CHECK(at_a_bone == (steam ? 32 : 31));
        CHECK(without_their_bone == 0);
        CHECK(painted == (steam ? 37 : 36));
        CHECK(kinds_that_paint.size() == painted);
        CHECK(painted_with_emitter == (steam ? 31 : 30));
        CHECK(painted_at_a_bone == (steam ? 28 : 27));
        CHECK(painted_in_the_colour_carried == 10);
        CHECK(bones == (steam ? std::set<std::string>{"EmitBase", "EmitBase00", "EmitBaseA"}
                              : std::set<std::string>{"EmitBase", "EmitBaseA"}));
        // A camp fire, which the Steam release alone makes with a light, carried and painted.
        CHECK(table.of(0xFD, true).size() == (steam ? 2 : 0));

        // The Steam release has everything take more of the ambient light.
        CHECK(table.usual == odl::data::LightFactors{1.33F, 0.5F, steam ? 0.65F : 0.5F});
        CHECK(table.lit_by_their_models.size() == 46);
        CHECK(table.without_specular.size() == 11);
        std::size_t kinds_of_bush = 0;
        for (const auto listed : table.lit_by_their_models) {
            CAPTURE(listed);
            REQUIRE(listed <= kinds.count());
            const auto kind = PropRecord::parse(kinds.record(listed));
            REQUIRE(kind.model > 0);
            const auto& light = models.model(static_cast<std::size_t>(kind.model)).light;
            // None of these models has the usual light factors.
            CHECK(light.diffuse >= 0.6F);
            kinds_of_bush += light == odl::data::LightFactors{0.6F, 0.0F, 1.9F};
        }
        CHECK(kinds_of_bush == 15);

        // Where there is terrain, the pieces of one town's wall and gates are lit by their models.
        CHECK(table.outdoors_lit_by_their_models.size() == 9);
        for (const auto listed : table.outdoors_lit_by_their_models) {
            CAPTURE(listed);
            REQUIRE(listed <= kinds.count());
            const auto kind = PropRecord::parse(kinds.record(listed));
            REQUIRE(kind.model > 0);
            CHECK(models.model(static_cast<std::size_t>(kind.model)).light ==
                  odl::data::LightFactors{1.33F, 0.0F, 0.5F});
        }
        // The Steam release adds the fifteen kinds before those of the Collector's Edition.
        CHECK(table.outdoors_without_highlight.size() == (steam ? 36 : 21));

        std::size_t props_with_lights = 0;
        std::size_t lights = 0;
        std::size_t hidden_with_lights = 0;
        std::size_t props_that_paint = 0;
        std::size_t props_lit_by_their_models = 0;
        std::size_t bushes = 0;
        for (const auto& path : files_matching(root, R"(.*\.bol)")) {
            CAPTURE(path.string());
            const auto placed =
                odl::level::placed_props(LevelObjects::parse(read_file(path)), kinds, models, LevelBsp{});
            for (const auto& prop : placed.props) {
                const auto its_lights = table.of(prop.kind, PropRecord::parse(kinds.record(prop.kind)).emitter > 0);
                const auto its_painted = static_cast<std::size_t>(
                    std::ranges::count_if(its_lights, [](const auto& light) { return light.on_walls; }));
                props_with_lights += !its_lights.empty();
                hidden_with_lights += prop.hidden && !its_lights.empty();
                lights += its_lights.size() - its_painted;
                REQUIRE(its_painted <= 1);
                props_that_paint += its_painted;
                if (std::ranges::binary_search(table.lit_by_their_models, prop.kind)) {
                    ++props_lit_by_their_models;
                    bushes += models.model(prop.model).light == odl::data::LightFactors{0.6F, 0.0F, 1.9F};
                }
            }
        }
        CHECK(props_lit_by_their_models == 665);
        CHECK(bushes == 429);
        CHECK(props_with_lights == (steam ? 637 : 623));
        CHECK(lights == (steam ? 770 : 756));
        CHECK(hidden_with_lights == 0);
        CHECK(props_that_paint == (steam ? 338 : 327));
    }
}

RELEASE_TEST_CASE("game data: every kind of prop that names an emitter has one of the imported table, at a bone its "
                  "model has") {
    using odl::data::EffectTable;
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto table = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto effects = EffectTable::parse(read_file(imported_from(root) / EffectTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        CHECK(table.emitter_setups.size() == 16);
        // The Steam release has its camp fire burn at a bone.
        CHECK(table.emitter_anchors.size() == (steam ? 38 : 37));
        std::size_t circling = 0;
        for (const auto& setup : table.emitter_setups) {
            REQUIRE(setup.kind < effects.emitters.size());
            CHECK(setup.scale >= 0.75F);
            CHECK(setup.scale <= 4.0F);
            for (const auto& texture : setup.textures) {
                CHECK((!texture || (*texture < effects.textures.size() && !effects.textures[*texture].empty())));
            }
            namespace emitter_flag = odl::effects::emitter_flag;
            circling += (effects.emitters[setup.kind].flags & (emitter_flag::ring | emitter_flag::sphere)) != 0;
        }
        // One emitter kind has circling particles. One prop of the overworld uses it, and no level prop.
        CHECK(circling == 1);

        std::set<std::int16_t> named;
        std::size_t kinds_with_one = 0;
        std::size_t at_a_bone = 0;
        std::size_t without_their_bone = 0;
        for (std::uint16_t number = 1; number < kinds.count(); ++number) {
            CAPTURE(number);
            const auto kind = PropRecord::parse(kinds.record(number));
            if (kind.emitter <= 0) {
                continue;
            }
            ++kinds_with_one;
            named.insert(kind.emitter);
            CHECK(table.emitter_setup(kind.emitter));
            const auto anchor = table.emitter_anchor(number);
            if (anchor.bone.empty()) {
                continue;
            }
            ++at_a_bone;
            REQUIRE(kind.model > 0);
            REQUIRE(static_cast<std::size_t>(kind.model) < models.models.size());
            const auto name = ModelTable::opened_file(models.models[static_cast<std::size_t>(kind.model)].file);
            const auto file = find_file_ignoring_case(*folder, name);
            REQUIRE(file);
            const auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
            without_their_bone += !drawable.bone_position(drawable.initial_pose(), anchor.bone);
        }
        CHECK(kinds_with_one == 49);
        CHECK(named.size() == 14);
        CHECK(at_a_bone == (steam ? 33 : 32));
        CHECK(without_their_bone == 0);
    }
}

RELEASE_TEST_CASE("game data: the models that the table gives leaves have bones for them") {
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        std::size_t checked = 0;
        std::size_t with_second_leaf_bones = 0;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto& model = table.models[number];
            if (!model.leaves) {
                continue;
            }
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(model.file));
            if (!file) {
                continue;
            }
            CAPTURE(number);
            // A tree in a pot is two models, each with a skeleton.
            const auto scene = Gr2Scene::parse(read_file(*file));
            std::size_t leaf_bones = 0;
            std::size_t second_leaf_bones = 0;
            for (const auto& skeleton : scene.skeletons) {
                for (const auto& bone : skeleton.bones) {
                    leaf_bones += bone.name.starts_with("LeafBase");
                    second_leaf_bones += bone.name.starts_with("BLeafBase");
                }
            }
            CHECK(leaf_bones > 0);
            // The snow-covered pine of the Steam release has the bones without the second leaves.
            CHECK((second_leaf_bones > 0 || !model.second_leaves));
            with_second_leaf_bones += second_leaf_bones > 0;
            ++checked;
        }
        const bool steam = is_steam_edition(root);
        CHECK(checked == (steam ? 27 : 15));
        CHECK(with_second_leaf_bones == (steam ? 2 : 1));
    }
}

RELEASE_TEST_CASE("game data: the leaves of the table's models are at their bones, textured with the sprites' images") {
    using odl::data::ModelTable;
    using odl::data::SpriteKindTable;
    using odl::data::TextureRules;
    using odl::model::Drawable;
    constexpr std::uint8_t drawn_from = 40;
    const auto cover_of = [](const Image& image) {
        std::size_t drawn = 0;
        for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
            drawn += std::to_integer<unsigned>(image.rgba[i]) >= drawn_from;
        }
        return static_cast<double>(drawn) / static_cast<double>(image.rgba.size() / 4);
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto kinds = SpriteKindTable::parse(read_file(imported / SpriteKindTable::file_name));
        const auto rules = TextureRules::parse(read_file(imported / TextureRules::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        const auto sprite_folder = find_file_ignoring_case(root, "sprites");
        REQUIRE(folder);
        REQUIRE(sprite_folder);
        std::map<std::string, Image, std::less<>> images;
        const Drawable::ImageSource sprites = [&](std::string_view name) -> std::optional<Image> {
            const auto path = find_file_ignoring_case(*sprite_folder, name);
            if (!path) {
                return std::nullopt;
            }
            auto image = AlTexture::parse(read_file(*path)).frame_as_image(0);
            images.insert_or_assign(std::string(name), image);
            return image;
        };

        std::size_t models = 0;
        std::size_t leaves = 0;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto& model = table.models[number];
            const auto file = model.leaves ? find_file_ignoring_case(*folder, ModelTable::opened_file(model.file))
                                           : std::nullopt;
            if (!file) {
                continue;
            }
            CAPTURE(number);
            auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), rules, nullptr);
            const std::size_t own_textures = drawable.textures.size();
            drawable.add_leaves_of(model, kinds, sprites);

            std::size_t leaf_bones = 0;
            for (const auto& part : drawable.models) {
                for (const auto& bone : part.bones) {
                    leaf_bones += bone.name.starts_with("LeafBase") ||
                                  (model.second_leaves && bone.name.starts_with("BLeafBase"));
                }
            }
            CHECK(drawable.leaves.size() == leaf_bones);
            REQUIRE(drawable.textures.size() == own_textures + (model.second_leaves ? 2 : 1));
            CHECK(drawable.textures[own_textures].name == kinds.kind(*model.leaves).file);

            // The game puts a leaf at its bone's position in the pose; a pose's skinning matrix
            // maps the bone's bind position there.
            const auto pose = drawable.initial_pose();
            const auto places = drawable.leaf_positions(pose);
            REQUIRE(places.size() == drawable.leaves.size());
            float farthest = 0.0F;
            for (std::size_t i = 0; i < places.size(); ++i) {
                const auto& leaf = drawable.leaves[i];
                CHECK(leaf.size == doctest::Approx(kinds.kind(leaf.texture == own_textures ? *model.leaves
                                                                                           : *model.second_leaves)
                                                   .size /
                                               model.scale));
                if (leaf.model != 0) {
                    continue;
                }
                const auto& bone = pose.bones.at(leaf.bone);
                const float size = 1.0F + std::abs(bone[12]) + std::abs(bone[13]) + std::abs(bone[14]);
                farthest = std::max({farthest, std::abs(places[i].x - bone[12]) / size,
                                     std::abs(places[i].y - bone[13]) / size, std::abs(places[i].z - bone[14]) / size});
            }
            CHECK(farthest < 1e-4F);
            ++models;
            leaves += drawable.leaves.size();
        }
        const bool steam = is_steam_edition(root);
        CHECK(models == (steam ? 27 : 15));
        CHECK(leaves == (steam ? 1605 : 914));

        // A leaf texture is square, and its mip levels keep its alpha-test coverage.
        CHECK(images.size() == (steam ? 16 : 9));
        for (const auto& [name, image] : images) {
            CAPTURE(name);
            CHECK(image.width == image.height);
            const double cover = cover_of(image);
            CHECK(cover > 0.2);
            CHECK(cover < 0.9);
            for (const auto& level : alpha_tested_mip_levels(image, drawn_from)) {
                if (level.width >= 16) {
                    CAPTURE(level.width);
                    CHECK(std::abs(cover_of(level) - cover) < 0.01);
                }
            }
        }
    }
}

RELEASE_TEST_CASE("game data: sections that two Granny files compress differently decompress to the same bytes") {
    using Compression = Gr2File::Compression;
    struct Twin {
        std::string_view file;
        Compression compression;
        std::string_view other_file;
        Compression other_compression;
        std::size_t section;
        std::size_t size;
    };
    const Twin twins[] = {
        {"Souldevourer_talk_UTP_talk_1.GR2", Compression::None, "Souldevourer_talk_UTP_talk_2.GR2", Compression::Oodle0,
         1, 1024},
        {"Souldevourer_Attack_Thrash.GR2", Compression::None, "Souldevourer_attack_combo1_A.GR2", Compression::Oodle0,
         1, 256},
        {"armor_helm_draedothG_PCZM.GR2", Compression::Oodle0, "armor_helm_draedothG_PCWM.GR2", Compression::Oodle1, 2,
         6528},
        {"armor_helm_hornedB_attach_PCZM.GR2", Compression::Oodle0, "armor_helm_hornedB_attach_PCWM.GR2",
         Compression::Oodle1, 2, 5688},
        {"armor_SA_R_SpikeA_PCDM.GR2", Compression::Oodle0, "armor_SA_R_SpikeA_PCDT.GR2", Compression::Oodle1, 2, 3936},
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        for (const auto& twin : twins) {
            CAPTURE(twin.file);
            const auto path = find_file_ignoring_case(*folder, twin.file);
            const auto other_path = find_file_ignoring_case(*folder, twin.other_file);
            REQUIRE(path);
            REQUIRE(other_path);
            const auto section = Gr2File::parse(read_file(*path)).sections.at(twin.section);
            const auto other_section = Gr2File::parse(read_file(*other_path)).sections.at(twin.section);
            CHECK(section.compression == twin.compression);
            CHECK(other_section.compression == twin.other_compression);
            CHECK(section.data.size() == twin.size);
            CHECK(section.data == other_section.data);
        }
    }
}

RELEASE_TEST_CASE("game data: the image files of the texture cache read as images") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto cache = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(cache);
        std::size_t with_alpha = 0;
        std::size_t without = 0;
        for (const auto& entry : fs::directory_iterator(*cache)) {
            auto extension = entry.path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (!entry.is_regular_file() || (extension != ".bmp" && extension != ".tga")) {
                continue;
            }
            CAPTURE(entry.path().string());
            const auto image = read_image(read_file(entry.path()));
            CHECK(image.width <= 1024);
            CHECK(image.height <= 1024);
            REQUIRE(image.rgba.size() == std::size_t{image.width} * image.height * 4);
            // The images with alpha are the TGA files.
            CHECK(image.has_alpha == (extension == ".tga"));
            (image.has_alpha ? with_alpha : without) += 1;
            if (!image.has_alpha) {
                bool opaque = true;
                for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
                    opaque = opaque && image.rgba[i] == std::byte{255};
                }
                CHECK(opaque);
            }
        }
        CHECK(with_alpha == 71);
        CHECK(without == 390);
    }
}

RELEASE_TEST_CASE("game data: the models build into drawables") {
    using odl::data::TextureRules;
    using odl::model::Drawable;
    using Source = odl::model::Texture::Source;

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto rules = TextureRules::parse(read_file(imported / TextureRules::file_name));
        const auto cache_dir = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(cache_dir);
        std::map<std::string, std::optional<Image>, std::less<>> loose;
        const auto cache = [&](std::string_view name) -> std::optional<Image> {
            auto known = loose.find(name);
            if (known == loose.end()) {
                std::optional<Image> image;
                if (const auto path = find_file_ignoring_case(*cache_dir, name)) {
                    try {
                        image = read_image(read_file(*path));
                    } catch (const FormatError&) {
                    }
                }
                known = loose.emplace(std::string(name), std::move(image)).first;
            }
            return known->second;
        };
        const auto model_file = [&](const char* name) {
            const auto path = find_file_ignoring_case(root / "grn_model", name);
            REQUIRE(path);
            return Gr2Scene::parse(read_file(*path));
        };
        // The largest distance between a vertex's skinned positions in two poses, as a fraction of
        // its mesh's extent; with one pose, between its skinned and its bind-pose position.
        const auto apart = [](const Drawable& drawable, const odl::model::Pose& pose,
                              const odl::model::Pose* other = nullptr) {
            float most = 0;
            for (std::size_t mesh = 0; mesh < drawable.meshes.size(); ++mesh) {
                const auto& stored = drawable.meshes[mesh].vertices;
                const auto there = drawable.skinned_vertices(pose, mesh);
                const auto here = other != nullptr ? drawable.skinned_vertices(*other, mesh) : stored;
                float size = 1e-6F;
                for (const auto& vertex : stored) {
                    size = std::max({size, std::abs(vertex.position.x), std::abs(vertex.position.y),
                                     std::abs(vertex.position.z)});
                }
                for (std::size_t i = 0; i < stored.size(); ++i) {
                    const auto& a = here[i].position;
                    const auto& b = there[i].position;
                    most = std::max({most, std::abs(a.x - b.x) / size, std::abs(a.y - b.y) / size,
                                     std::abs(a.z - b.z) / size});
                }
            }
            return most;
        };

        SUBCASE("a building whose rest pose differs from its bind pose is in bind pose as its animation starts") {
            const auto drawable = Drawable::build(model_file("AD_building_Inn.GR2"), rules, cache);
            REQUIRE(drawable.animation);
            CHECK(apart(drawable, drawable.initial_pose()) < 1e-3F);
            CHECK(apart(drawable, drawable.pose(nullptr, 0.0F)) > 0.05F);
        }
        SUBCASE("a skull is oriented as its animation poses it, not as in its bind pose") {
            const auto drawable = Drawable::build(model_file("Bone_SkullD.GR2"), rules, cache);
            CHECK(apart(drawable, drawable.initial_pose()) > 0.5F);
        }
        SUBCASE("a chest opens with the animation of another file, and a ghost strikes with one") {
            for (const auto& [model, animation] : {std::pair{"chest.gr2", "ChestOpening.gr2"},
                                                   std::pair{"Ghost_basemodel.GR2", "Ghost_attack_chain1_a.GR2"}}) {
                CAPTURE(model);
                const auto drawable = Drawable::build(model_file(model), rules, cache);
                REQUIRE(!drawable.models.empty());
                const auto playing = odl::model::Animation::bind(model_file(animation), 0, drawable.models.front());
                REQUIRE(playing);
                CHECK(playing->duration > 0.3F);
                const auto start = drawable.pose(&*playing, 0.0F);
                const auto centre = drawable.pose(&*playing, playing->duration * 0.5F);
                const auto end = drawable.pose(&*playing, playing->duration);
                CHECK(apart(drawable, centre, &start) > 0.05F);
                CHECK(apart(drawable, centre, &start) < 3.0F);
                // Looping, an animation ends in the pose it started in.
                CHECK(apart(drawable, end, &start) < 1e-3F);
            }
        }
        SUBCASE("played once, the opening of a chest starts shut and stays open") {
            const auto drawable = Drawable::build(model_file("chest.gr2"), rules, cache);
            const auto opening = odl::model::Animation::bind(model_file("ChestOpening.gr2"), 0, drawable.models.at(0));
            const auto shut = odl::model::Animation::bind(model_file("ChestReadyClosed.gr2"), 0, drawable.models.at(0));
            const auto open = odl::model::Animation::bind(model_file("ChestReadyOpen.gr2"), 0, drawable.models.at(0));
            REQUIRE(opening);
            REQUIRE(shut);
            REQUIRE(open);
            const auto start = drawable.pose(&*opening, 0.0F, 1);
            const auto end = drawable.pose(&*opening, opening->duration, 1);
            const auto later = drawable.pose(&*opening, opening->duration + 5.0F, 1);
            CHECK(apart(drawable, end, &start) > 0.2F);
            CHECK(apart(drawable, later, &end) == 0.0F);
            const auto resting_shut = drawable.pose(&*shut, 0.0F);
            const auto resting_open = drawable.pose(&*open, 0.0F);
            CHECK(apart(drawable, start, &resting_shut) < 0.01F);
            CHECK(apart(drawable, end, &resting_open) < 0.01F);
            // Looping, the opening starts a little open already.
            const auto round = drawable.pose(&*opening, 0.0F);
            CHECK(apart(drawable, round, &resting_shut) > 0.01F);
        }
        SUBCASE("a file that is only an animation holds nothing to draw") {
            const auto drawable = Drawable::build(model_file("Ghost_attack_chain1_a.GR2"), rules, cache);
            CHECK(drawable.meshes.empty());
            CHECK(drawable.models.empty());
            CHECK(!drawable.animation);
        }
        SUBCASE("a character's textures come from its file, the cape double-sided by the executable's list") {
            const auto drawable = Drawable::build(model_file("ELFArindale_basemodel.GR2"), rules, cache);
            REQUIRE(drawable.textures.size() == 8);
            CHECK(drawable.textures[0].source == Source::File);
            CHECK(drawable.textures[0].traits == odl::data::TextureTraits{odl::data::TextureTraits::DoubleSided, 0, 0});
        }
        SUBCASE("a tree takes its textures from the cache's image files") {
            const auto drawable = Drawable::build(model_file("TreeT2D.GR2"), rules, cache);
            REQUIRE(drawable.textures.size() == 5);
            for (const auto& texture : drawable.textures) {
                CAPTURE(texture.name);
                CHECK(texture.source == Source::Cache);
            }
            CHECK(drawable.textures[1].traits.has(odl::data::TextureTraits::AlphaTested));
            CHECK(drawable.textures[1].image.has_alpha);
        }
        SUBCASE("one model file in sixteen") {
            auto files = files_matching(root / "grn_model", R"(.*\.gr2)");
            std::sort(files.begin(), files.end());
            std::map<Source, std::size_t> sources;
            std::size_t meshes = 0;
            std::size_t untextured = 0;
            std::size_t batches = 0;
            std::size_t in_place = 0;
            std::size_t built = 0;
            std::size_t animated = 0;
            std::size_t moving = 0;
            std::size_t undefined_alpha = 0;
            constexpr std::size_t every = 16;
            for (std::size_t i = 0; i < files.size(); i += every) {
                CAPTURE(files[i].string());
                const auto scene = Gr2Scene::parse(read_file(files[i]));
                const auto drawable = Drawable::build(scene, rules, cache);
                ++built;
                const auto start = drawable.initial_pose();
                in_place += apart(drawable, start) < 0.01F;
                if (drawable.animation && !drawable.meshes.empty()) {
                    ++animated;
                    const float duration = drawable.animation->duration;
                    const auto end = drawable.pose(&*drawable.animation, duration);
                    CHECK(apart(drawable, end, &start) < 1e-3F);
                    bool moves = false;
                    for (const float part : {0.21F, 0.5F, 0.83F}) {
                        const auto pose = drawable.pose(&*drawable.animation, duration * part);
                        const float far = apart(drawable, pose, &start);
                        CHECK(std::isfinite(far));
                        CHECK(far < 100.0F);
                        moves = moves || far > 0.01F;
                    }
                    moving += moves;
                }
                for (const auto& texture : drawable.textures) {
                    ++sources[texture.source];
                    undefined_alpha += texture.alpha_is_undefined();
                    if (texture.source == Source::Missing) {
                        CHECK(texture.image.rgba.empty());
                        CHECK(texture.traits == odl::data::TextureTraits{});
                    } else {
                        CHECK(texture.image.rgba.size() == std::size_t{texture.image.width} * texture.image.height * 4);
                    }
                }
                const std::size_t first_mesh = meshes;
                for (const auto& mesh : drawable.meshes) {
                    ++meshes;
                    CAPTURE(mesh.name);
                    CHECK(mesh.model < scene.models.size());
                    bool sound = true;
                    for (const auto& vertex : drawable.skinned_vertices(start, meshes - 1 - first_mesh)) {
                        for (const float number : {vertex.position.x, vertex.position.y, vertex.position.z, vertex.normal.x,
                                                   vertex.normal.y, vertex.normal.z, vertex.texture_coordinates[0],
                                                   vertex.texture_coordinates[1]}) {
                            sound = sound && std::isfinite(number);
                        }
                        sound = sound && std::abs(vertex.position.x) < 1e5F && std::abs(vertex.position.y) < 1e5F &&
                                std::abs(vertex.position.z) < 1e5F;
                    }
                    CHECK(sound);
                    for (const auto& batch : mesh.batches) {
                        ++batches;
                        untextured += !batch.texture;
                        CHECK(batch.index_count % 3 == 0);
                        CHECK(std::size_t{batch.first_index} + batch.index_count <= mesh.indices.size());
                        CHECK((!batch.texture || *batch.texture < drawable.textures.size()));
                    }
                }
            }
            MESSAGE(built << " files: " << meshes << " meshes, " << batches << " batches, " << untextured
                          << " without a texture; textures: " << sources[Source::File] << " in files, "
                          << sources[Source::Cache] << " loose, " << sources[Source::Missing] << " missing, "
                          << undefined_alpha << " of undefined alpha; " << in_place << " files in bind pose; "
                          << animated << " models with an animation of their own, " << moving << " that it moves");
            CHECK(built > 300);
            CHECK(meshes > 400);
            CHECK(sources[Source::File] > 200);
            CHECK(sources[Source::Cache] > 20);
            CHECK(sources[Source::Missing] * 10 < sources[Source::File]);
            CHECK(untextured * 4 < batches);
            // Most models start their animation in their bind pose.
            CHECK(in_place * 10 > built * 8);
            CHECK(animated > 100);
            CHECK(moving > 10);
        }
    }
}

RELEASE_TEST_CASE("game data: the Steam release's models of the sky are domes that face the viewer inside them, and "
                  "the Collector's Edition has none") {
    using odl::data::ModelTable;
    using odl::data::SkyModelTable;
    using odl::model::Drawable;
    using odl::sky::Dome;

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto table = SkyModelTable::parse(read_file(imported_from(root) / SkyModelTable::file_name));
        if (!is_steam_edition(root)) {
            CHECK(table.files.empty());
            continue;
        }
        REQUIRE(table.skies() == 5);
        // The sky after the dusk's, which the game's clock never reaches, is the dusk's again.
        for (std::size_t weather = 0; weather < SkyModelTable::weathers; ++weather) {
            CHECK(table.file(3, weather) == table.file(odl::sky::dusk_sky, weather));
        }
        std::set<std::string> files;
        for (const auto& file : table.files) {
            files.insert(lower(file));
        }
        CHECK(files.size() == 8);

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        for (const auto& name : files) {
            CAPTURE(name);
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(name));
            REQUIRE(file);
            const auto scene = Gr2Scene::parse(read_file(*file));

            // The curves of the later revisions: a turn that stays at the identity, and no others.
            REQUIRE(scene.track_groups.size() == 1);
            REQUIRE(scene.track_groups[0].transform_tracks.size() == 1);
            const auto& track = scene.track_groups[0].transform_tracks[0];
            CHECK(track.position.knots.empty());
            CHECK(track.scale_shear.knots.empty());
            CHECK(track.orientation.degree == 2);
            REQUIRE(track.orientation.knots.size() == 3);
            REQUIRE(track.orientation.control_points.size() == 12);
            for (std::size_t knot = 0; knot < 3; ++knot) {
                const auto turn = std::span(track.orientation.control_points).subspan(knot * 4, 4);
                CHECK(std::abs(turn[0]) + std::abs(turn[1]) + std::abs(turn[2]) < 1e-6F);
                CHECK(turn[3] == doctest::Approx(1.0F));
            }

            const auto drawable =
                Drawable::build(scene, {}, [](std::string_view) -> std::optional<Image> { return std::nullopt; });
            REQUIRE(drawable.meshes.size() == 1);
            CHECK(drawable.meshes[0].rigid);
            REQUIRE(drawable.textures.size() == 1);
            CHECK(drawable.textures[0].image.width == 256);
            CHECK(drawable.textures[0].image.height == 256);
            // Its animation leaves it as it is without one.
            REQUIRE(drawable.animation);
            const auto resting = drawable.skinned_positions(drawable.pose(nullptr, 0.0F), 0);
            for (const float seconds : {0.0F, 1.0F, 3.3F}) {
                const auto posed = drawable.skinned_positions(drawable.pose(&*drawable.animation, seconds), 0);
                bool at_rest = posed.size() == resting.size();
                for (std::size_t i = 0; at_rest && i < posed.size(); ++i) {
                    at_rest = std::abs(posed[i].x - resting[i].x) + std::abs(posed[i].y - resting[i].y) +
                                  std::abs(posed[i].z - resting[i].z) < 1e-4F;
                }
                CHECK(at_rest);
            }

            const auto dome = odl::sky::dome_of(drawable);
            CHECK(dome.vertices.size() == 257);
            CHECK(dome.indices.size() == 480 * 3);
            REQUIRE(dome.parts.size() == 1);
            CHECK(dome.parts[0] == Dome::Part{0, 480 * 3, 0});
            CHECK(dome.radius > 68000.0F);
            CHECK(dome.radius < 69200.0F);

            const auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
            float lowest = std::numeric_limits<float>::max();
            float highest = std::numeric_limits<float>::lowest();
            float nearest_the_centre = std::numeric_limits<float>::max();
            float farthest_from_the_centre = 0;
            float farthest_from_the_viewer = 0;
            float least_lit = 1;
            float most_lit = 0;
            for (const auto& vertex : dome.vertices) {
                const auto& at = vertex.position;
                lowest = std::min(lowest, at.y);
                highest = std::max(highest, at.y);
                const Vec3 from_centre{at.x, at.y + Dome::depth, at.z};
                const float from_the_centre = std::sqrt(dot(from_centre, from_centre));
                nearest_the_centre = std::min(nearest_the_centre, from_the_centre);
                farthest_from_the_centre = std::max(farthest_from_the_centre, from_the_centre);
                const float from_the_viewer = std::sqrt(dot(at, at));
                farthest_from_the_viewer = std::max(farthest_from_the_viewer, from_the_viewer);
                // The cosine of the angle between the normal and the way to the viewer, where the light is.
                const float lit = -dot(vertex.normal, at) / from_the_viewer;
                least_lit = std::min(least_lit, lit);
                most_lit = std::max(most_lit, lit);
            }
            // A hemisphere whose rim is as far below the viewer as its centre.
            CHECK(lowest == doctest::Approx(-Dome::depth).epsilon(0.001));
            CHECK(highest > 12500.0F);
            CHECK(highest < 13500.0F);
            CHECK(nearest_the_centre > 45000.0F);
            CHECK(farthest_from_the_centre < 46500.0F);
            // The light's range is 32 times the radius: the whole dome takes nearly all of it.
            CHECK(farthest_from_the_viewer < dome.radius);
            CHECK(least_lit > 0.65F);
            CHECK(most_lit > 0.999F);

            // Every triangle is wound clockwise for the viewer.
            std::size_t facing_away = 0;
            for (std::size_t corner = 0; corner + 2 < dome.indices.size(); corner += 3) {
                const auto& a = dome.vertices[dome.indices[corner]].position;
                const auto& b = dome.vertices[dome.indices[corner + 1]].position;
                const auto& c = dome.vertices[dome.indices[corner + 2]].position;
                const Vec3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
                const Vec3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
                const Vec3 across{ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x};
                facing_away += dot(across, a) >= 0.0F ? 1 : 0;
            }
            CHECK(facing_away == 0);
        }
    }
}

RELEASE_TEST_CASE("game data: the imported effects name texture files of the game, and what is launched is drawn "
                  "with them") {
    using odl::data::EffectTable;
    using odl::effects::EffectSystem;
    using odl::effects::LitKind;
    namespace emitter_flag = odl::effects::emitter_flag;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = EffectTable::parse(read_file(imported_from(root) / EffectTable::file_name));

        CHECK(table.textures.size() == (steam ? 142 : 141));
        CHECK(table.textures[0].empty());
        std::vector<std::uint16_t> frames_of_texture(table.textures.size(), 0);
        std::size_t named = 0;
        std::size_t with_one_frame = 0;
        std::set<std::string> folders;
        for (std::size_t number = 0; number < table.textures.size(); ++number) {
            const auto& path = table.textures[number];
            if (path.empty()) {
                continue;
            }
            CAPTURE(number);
            ++named;
            const auto slash = path.find('/');
            folders.insert(path.substr(0, slash));
            const auto folder = find_file_ignoring_case(root, path.substr(0, slash));
            REQUIRE(folder);
            const auto file = find_file_ignoring_case(*folder, path.substr(slash + 1));
            REQUIRE(file);
            const auto texture = AlTexture::parse(read_file(*file));
            REQUIRE(!texture.frames.empty());
            CHECK(AlTexture::frame_count(read_file_part(*file, 0, AlTexture::header_size)) == texture.frames.size());
            CHECK(texture.width <= 512);
            CHECK(texture.height <= 512);
            const auto image = texture.frame_as_image(texture.frames.size() - 1);
            CHECK(image.rgba.size() == std::size_t{texture.width} * texture.height * 4);
            frames_of_texture[number] = static_cast<std::uint16_t>(texture.frames.size());
            with_one_frame += texture.frames.size() == 1 ? 1 : 0;
        }
        CHECK(named == (steam ? 77 : 76));
        CHECK(folders.size() == (steam ? 2 : 1));
        CHECK(with_one_frame > 0);
        CHECK(with_one_frame < named);

        REQUIRE(table.models.size() == 30);
        const auto model_folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(model_folder);
        std::size_t animated_by_others = 0;
        for (const auto& model : table.models) {
            CAPTURE(model.file);
            CHECK(find_file_ignoring_case(*model_folder, odl::data::ModelTable::opened_file(model.file)));
            CHECK(model.scale >= 5.0F);
            CHECK(model.scale <= 15.0F);
            animated_by_others += model.animations.empty() ? 0 : 1;
            for (const auto& animation : model.animations) {
                CHECK(find_file_ignoring_case(*model_folder, odl::data::ModelTable::opened_file(animation.file)));
            }
        }
        CHECK(animated_by_others == 7);
        CHECK(table.models[22].animations.size() == 5);

        CHECK(table.emitters.size() == 90);
        odl::effects::Emitters emitters(table.emitters, frames_of_texture);
        const auto having = [&](std::uint32_t flags) {
            return std::count_if(table.emitters.begin(), table.emitters.end(),
                                 [&](const auto& emitter) { return (emitter.flags & flags) != 0; });
        };
        CHECK(having(emitter_flag::ring | emitter_flag::sphere) == 6);
        CHECK(having(emitter_flag::funnel) == 2);
        CHECK(having(emitter_flag::rings) == 1);
        CHECK(having(emitter_flag::by_depth) == 2);
        CHECK(having(emitter_flag::lit) == (is_steam_edition(root) ? 7 : 5));
        std::size_t followed = 0;
        for (std::size_t kind = 0; kind < table.emitters.size(); ++kind) {
            CAPTURE(kind);
            const auto& emitter = table.emitters[kind];
            followed += emitter.next ? 1 : 0;
            for (const auto texture : emitter.textures) {
                CHECK(frames_of_texture[texture] > 0);
            }
            if (emitter.next) {
                CHECK(*emitter.next != kind);
            }
            REQUIRE(emitters.make(kind, {0.0F, 500.0F, 0.0F}));
            CHECK(emitter.max_particles <= 4096);
            CHECK(emitter.interval >= 0.0F);
            CHECK(emitter.phase_seconds[0] + emitter.phase_seconds[1] + emitter.phase_seconds[2] > 0.0F);
            CHECK(emitter.size > 0);
            // One of the three ways to leave the emitter at most.
            CHECK(std::popcount(emitter.flags & (emitter_flag::cone | emitter_flag::ring | emitter_flag::sphere)) <=
                  1);
        }
        CHECK(followed == 4);

        // An emitter of every kind, run for two seconds and drawn.
        std::vector<odl::effects::Billboard> of_every_kind;
        for (int step = 0; step < 120; ++step) {
            emitters.step({});
        }
        emitters.billboards(of_every_kind, {0.0F, 500.0F, -4000.0F});
        CHECK(of_every_kind.size() > 1000);
        for (const auto& billboard : of_every_kind) {
            REQUIRE(billboard.texture < frames_of_texture.size());
            REQUIRE(billboard.frame < frames_of_texture[billboard.texture]);
            REQUIRE(std::isfinite(billboard.centre.x + billboard.centre.y + billboard.centre.z));
            REQUIRE(billboard.half_width > 0.0F);
        }

        // Launches every effect that can be launched into a wall and runs it until it ends.
        EffectSystem effects(table, frames_of_texture);
        const auto wall = [](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
            if (from.z > 6000.0F || to.z <= 6000.0F) {
                return std::nullopt;
            }
            const float share = (6000.0F - from.z) / (to.z - from.z);
            return Vec3{std::lerp(from.x, to.x, share), std::lerp(from.y, to.y, share), 6000.0F};
        };
        std::set<std::uint16_t> textures_drawn;
        std::set<std::uint16_t> kinds_made;
        std::size_t most_particles = 0;
        std::vector<odl::effects::Billboard> billboards;
        for (const auto kind :
             {LitKind::FireMissile, LitKind::Bolt, LitKind::ShadowMissile, LitKind::Orb, LitKind::Swirl}) {
            effects.launch(kind, {0.0F, 500.0F, 0.0F}, {0.0F, 500.0F, 3000.0F});
        }
        const auto anything_left = [&]() { return !effects.alive().empty() || !effects.emitters().alive().empty(); };
        for (int frame = 0; frame < 60 * 12 && anything_left(); ++frame) {
            effects.advance(1.0F / 60.0F, wall, {0.0F, 500.0F, 0.0F});
            billboards.clear();
            effects.billboards(billboards, {0.0F, 500.0F, 0.0F});
            for (const auto& billboard : billboards) {
                REQUIRE(billboard.texture < frames_of_texture.size());
                REQUIRE(billboard.frame < frames_of_texture[billboard.texture]);
                CHECK(billboard.opacity >= 0.0F);
                CHECK(billboard.opacity <= 1.0F);
                CHECK(billboard.half_width > 0.0F);
                textures_drawn.insert(billboard.texture);
            }
            for (const auto& emitter : effects.emitters().alive()) {
                kinds_made.insert(emitter.kind);
            }
            most_particles = std::max(most_particles, effects.emitters().particle_count());
        }
        CHECK(effects.alive().empty());
        CHECK(effects.emitters().alive().empty());
        CHECK(kinds_made.size() == 12);
        CHECK(textures_drawn.size() >= 12);
        CHECK(most_particles > 200);
        CHECK(most_particles < 4096);

        // Every kind of effect that the code runs, flown into the wall and drawn for five seconds: at a
        // creature under water that stands before the wall, and on the socket of its shield.
        EffectSystem every(table, frames_of_texture);
        constexpr std::uint32_t creature = 9;
        constexpr std::uint8_t shield_socket = 3;
        constexpr std::array<float, 16> on_the_shield{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, -2900, 1300, 1};
        odl::effects::Surroundings around;
        around.body_of = [](std::uint32_t number) {
            return number == creature
                       ? std::optional(odl::effects::Body{{0.0F, 400.0F, 3000.0F}, 512.0F, 1648.0F, 512.0F})
                       : std::nullopt;
        };
        around.socket_of = [&](std::uint32_t, std::uint8_t socket) {
            return socket == shield_socket ? std::optional(on_the_shield) : std::nullopt;
        };
        around.water_over = [](const Vec3&) { return std::optional(9000.0F); };
        std::size_t launched = 0;
        for (unsigned number = 0; number < 256; ++number) {
            const odl::effects::EffectKind kind{static_cast<std::uint8_t>(number)};
            launched += every.launch(kind, {0.0F, 500.0F, 0.0F}, {0.0F, 500.0F, 3000.0F},
                                     {creature, creature, shield_socket})
                            ? 1
                            : 0;
        }
        CHECK(launched == 120);
        std::set<std::uint16_t> models_drawn;
        std::vector<odl::effects::EffectModel> models;
        textures_drawn.clear();
        kinds_made.clear();
        // Beside the line they are launched along: a beam is not drawn for a camera on it.
        const Vec3 beside{300.0F, 800.0F, 0.0F};
        std::vector<odl::effects::Lightning> lightning;
        for (int frame = 0; frame < 60 * 5; ++frame) {
            every.advance(1.0F / 60.0F, wall, beside, around);
            billboards.clear();
            every.billboards(billboards, beside);
            every.lightning(lightning);
            every.models(models, beside);
            for (const auto& billboard : billboards) {
                REQUIRE(billboard.texture < frames_of_texture.size());
                // Texture 0 is no texture: a plain colour.
                REQUIRE((billboard.texture == 0 || billboard.frame < frames_of_texture[billboard.texture]));
                REQUIRE(billboard.opacity >= 0.0F);
                REQUIRE(billboard.opacity <= 1.0F);
                REQUIRE(billboard.half_width > 0.0F);
                textures_drawn.insert(billboard.texture);
            }
            for (const auto& emitter : every.emitters().alive()) {
                kinds_made.insert(emitter.kind);
            }
        }
        for (const auto& model : models) {
            REQUIRE(model.opacity >= 0.0F);
            REQUIRE(model.opacity <= 1.0F);
            models_drawn.insert(model.number);
        }
        // All models except the pointer and the two that no kind of effect shows.
        CHECK(models_drawn.size() == 27);
        // The four shields by their socket, and the vines turned on.
        CHECK(std::ranges::any_of(models, [&](const auto& model) { return model.transform == on_the_shield; }));
        CHECK(std::ranges::any_of(models, [](const auto& model) { return model.turned && model.turned->on; }));
        // None of the textures and of the kinds of emitter that the code names is missing.
        CHECK(kinds_made.size() == 32);
        CHECK(textures_drawn.size() == 62);
        // Three bolts for 2.4 seconds.
        CHECK(lightning.size() >= 3 * 143);
        CHECK(lightning.size() <= 3 * 144);
        CHECK(frames_of_texture[odl::effects::lightning_texture] == 1);
    }
}

TEST_CASE("game data: the two releases have the same kinds of particle emitter, but for two that the Steam release "
          "lights") {
    using odl::data::EffectTable;
    const auto installs = install_dirs();
    if (installs.size() != 2) {
        return;
    }
    const bool steam_first = is_steam_edition(installs[0]);
    const auto collectors =
        EffectTable::parse(read_file(imported_from(installs[steam_first ? 1 : 0]) / EffectTable::file_name));
    auto steam = EffectTable::parse(read_file(imported_from(installs[steam_first ? 0 : 1]) / EffectTable::file_name));
    REQUIRE(steam.emitters.size() == collectors.emitters.size());
    std::size_t lit_only_there = 0;
    for (std::size_t kind = 0; kind < steam.emitters.size(); ++kind) {
        constexpr std::uint32_t lit = 0x200000;
        if (steam.emitters[kind].flags == (collectors.emitters[kind].flags | lit) &&
            (collectors.emitters[kind].flags & lit) == 0) {
            ++lit_only_there;
            steam.emitters[kind].flags &= ~lit;
        }
    }
    CHECK(lit_only_there == 2);
    CHECK(steam.emitters == collectors.emitters);
    // The Steam release has one more texture, after all those of the Collector's Edition.
    REQUIRE(steam.textures.size() == collectors.textures.size() + 1);
    CHECK(!steam.textures.back().empty());
    steam.textures.pop_back();
    CHECK(steam.textures == collectors.textures);
}

namespace {

// What the engine loads of an install, and what it reports on the way.
struct LoadedGame {
    explicit LoadedGame(const fs::path& root)
        : install(root, [this](const std::string& message) { reports.push_back(message); }),
          tables(odl::assets::Tables::read(install, imported_from(root))) {}

    std::vector<std::string> reports;
    odl::assets::Install install;
    odl::assets::Tables tables;
};

} // namespace

RELEASE_TEST_CASE("game data: every level loads as each segment has it, with the segment's objects, and by its name") {
    for (const auto& root : install_dirs<Release>()) {
        LoadedGame game(root);
        const odl::assets::LevelLibrary levels(game.install, &game.tables);
        const auto& segments = game.tables.segments.segments;
        std::size_t with_other_objects = 0;
        std::size_t without_files = 0;
        std::size_t wearing_something = 0;
        std::set<std::string> placed_names;
        for (std::size_t segment = 0; segment < segments.size(); ++segment) {
            for (std::size_t number = 1; number <= segments[segment].levels.size(); ++number) {
                const auto& placed = segments[segment].levels[number - 1];
                CAPTURE(segment);
                CAPTURE(number);
                const odl::assets::LevelPlace place{segment, number};
                if (!game.install.find(placed.name + ".bsp")) {
                    ++without_files;
                    CHECK_THROWS_AS(levels.load(place), std::runtime_error);
                    continue;
                }
                const auto level = levels.load(place);
                CHECK(lower(level.name) == lower(placed.name));
                CHECK(level.place == place);
                CHECK(level.x == 1024.0 * placed.x);
                CHECK(level.z == 1024.0 * placed.z);
                CHECK(level.settings);
                CHECK(level.textures.size() != 0);
                CHECK(level.doors.size() == odl::level::doors_of(level.bsp).size());
                CHECK(level.has_lightmaps ==
                      (game.install.find(placed.name + ".lf") && game.install.find(placed.name + ".ls")));
                CHECK(level.water.has_value() == (level.mesh.water_faces != 0));
                if (level.water) {
                    const auto expected = game.install.read("waterart/" + level.settings->water_texture);
                    CHECK(level.water->reflection == odl::formats::read_bmp_with_alpha(expected));
                }
                if (game.install.find(placed.name + ".lgt")) {
                    const auto of = [&](const char* extension) { return game.install.read(placed.name + extension); };
                    const auto lights = LevelLights::parse(of(".lgt"), of(".rgb"), of(".int"));
                    CHECK(level.lights == odl::level::point_lights(lights));
                }

                std::map<LevelObjects::Kind, std::size_t> in_file;
                const auto file = game.install.read(placed.objects + ".bol");
                for (const auto& object : LevelObjects::parse(file).objects) {
                    ++in_file[object.kind];
                }
                CHECK(level.props.refused == 0);
                CHECK(level.props.props.size() + level.props.without_model == in_file[LevelObjects::Kind::Prop]);
                const auto& items = level.items;
                CHECK(items.items.size() + items.refused + items.without_model == in_file[LevelObjects::Kind::Item]);
                CHECK(level.creatures.creatures.size() <= in_file[LevelObjects::Kind::Monster]);

                for (const auto& creature : level.creatures.creatures) {
                    wearing_something += creature.gear.empty() ? 0 : 1;
                    const auto kind = MonsterRecord::parse(game.tables.monsters->record(creature.kind));
                    const auto script = odl::assets::character_script(game.install, game.tables, creature, kind);
                    CHECK(script.has_value() == (kind.npc != 0 && odl::simulation::acts(creature)));
                }
                with_other_objects += lower(placed.objects) != lower(placed.name) ? 1 : 0;
                placed_names.insert(lower(placed.name));
            }
        }
        CHECK(with_other_objects == 15);
        CHECK(wearing_something > 0);
        CHECK(without_files == (is_steam_edition(root) ? 0 : 1));
        for (std::size_t index = 0; index < levels.names().size(); ++index) {
            CAPTURE(levels.names()[index]);
            const auto level = levels.load(index);
            CHECK(level.name == levels.names()[index]);
            CHECK(level.place.has_value() == placed_names.contains(lower(level.name)));
        }
        CHECK(game.reports.empty());
    }
}

RELEASE_TEST_CASE("game data: the tables are those of one import, and go without the files that a game lacks") {
    for (const auto& root : install_dirs<Release>()) {
        const LoadedGame game(root);
        const auto& tables = game.tables;
        CHECK(game.reports.empty());
        CHECK(tables.prop_kinds);
        CHECK(tables.monsters);
        CHECK(tables.scripts);
        CHECK(tables.treasures);
        CHECK(tables.treasure_lists);
        for (const auto& source :
             {tables.actions.source, tables.attachments.source, tables.bodies.source, tables.body_textures.source,
              tables.effects.source, tables.item_models.source, tables.items.source, tables.prop_lights.source,
              tables.segments.source, tables.sky_models.source, tables.sprite_kinds.source,
              tables.texture_rules.source}) {
            CHECK(source == tables.models.source);
        }

        const TemporaryDirectory executable_alone;
        const auto executable = odl::importer::find_game_executable(root);
        fs::copy_file(executable, executable_alone.path / executable.filename());
        std::vector<std::string> reports;
        const odl::assets::Install install(executable_alone.path,
                                           [&](const std::string& message) { reports.push_back(message); });
        const auto lacking = odl::assets::Tables::read(install, imported_from(root));
        CHECK(lacking.models.source == tables.models.source);
        CHECK(!lacking.prop_kinds);
        CHECK(!lacking.monsters);
        CHECK(!lacking.scripts);
        CHECK(!lacking.treasures);
        CHECK(!lacking.treasure_lists);
        CHECK(reports.size() == 5);
    }
}

RELEASE_TEST_CASE("game data: the scene tables load, and the textures of the sky, the water, the ground and the "
                  "effects") {
    for (const auto& root : install_dirs<Release>()) {
        LoadedGame game(root);
        const auto textures = odl::assets::sky_textures(game.install);
        CHECK(textures.moon.width != 0);
        for (std::size_t kind = 0; kind < 2; ++kind) {
            CHECK(textures.clouds[kind].width != 0);
            CHECK(textures.red_sky_clouds[kind].width != 0);
        }
        CHECK(odl::assets::water_textures(game.install, ""));
        CHECK(odl::assets::ground_noise(game.install).width != 0);
        CHECK(!odl::assets::road_textures(game.install).empty());
        CHECK_NOTHROW(odl::assets::overworld_files(game.install));

        const odl::assets::EffectTextures effects(game.install, game.tables.effects);
        std::size_t loaded = 0;
        for (std::size_t number = 0; number < effects.frame_counts().size(); ++number) {
            if (const auto count = effects.frame_counts()[number]; count != 0) {
                CAPTURE(number);
                CHECK(effects.load(number).size() == count);
                ++loaded;
            }
        }
        CHECK(loaded > 50);
        CHECK(game.reports.empty());

        const auto& segments = game.tables.segments.segments;
        for (std::size_t segment = 0; segment < segments.size(); ++segment) {
            const auto number = (segment < 10 ? "0" : "") + std::to_string(segment);
            CAPTURE(segment);
            const auto name = "d6boun" + number + ".dat";
            CHECK(odl::assets::scene_logic(game.install, segment).has_value() ==
                  (game.install.find(name) || game.install.find("scenedata/" + name)));
        }
        CHECK(odl::assets::scene_logic(game.install, 0).has_value());
    }
}

RELEASE_TEST_CASE("game data: the models that many parts of the world have are counted") {
    for (const auto& root : install_dirs<Release>()) {
        const LoadedGame game(root);
        const auto in_parts = [&](std::size_t least) {
            return odl::assets::frequent_models(game.install, game.tables, least);
        };
        const auto [every_prop, every_body_type] = in_parts(1);
        const odl::assets::LevelLibrary levels(game.install, &game.tables);
        const auto inn = levels.load(levels.find("Inn21"));
        CHECK(!inn.props.props.empty());
        CHECK(std::ranges::all_of(inn.props.props, [&](const auto& prop) {
            return every_prop.contains(prop.model) && (!prop.second_model || every_prop.contains(*prop.second_model));
        }));
        CHECK(!inn.creatures.creatures.empty());
        CHECK(std::ranges::all_of(inn.creatures.creatures,
                                  [&](const auto& creature) { return every_body_type.contains(creature.body_type); }));

        const auto frequent = in_parts(5);
        CHECK(!frequent.body_types.empty());
        CHECK(frequent.props.size() < every_prop.size());
        CHECK(std::ranges::includes(every_prop, frequent.props));
        const auto is_frequent = [&](std::uint32_t flag) {
            for (std::size_t kind = 1; kind <= game.tables.prop_kinds->count(); ++kind) {
                const auto prop = PropRecord::parse(game.tables.prop_kinds->record(kind));
                if ((prop.flags & flag) != 0 && prop.model > 0 &&
                    frequent.props.contains(static_cast<std::size_t>(prop.model))) {
                    return true;
                }
            }
            return false;
        };
        CHECK(is_frequent(PropRecord::Container));
        CHECK(is_frequent(PropRecord::Breakable));
        CHECK(in_parts(100000).props.empty());
    }
}

RELEASE_TEST_CASE("game data: the body types of party members stay in memory with all their animations") {
    for (const auto& root : install_dirs<Release>()) {
        const LoadedGame game(root);
        const odl::assets::ModelLibrary from_files(game.install, game.tables);
        odl::assets::ModelLibrary resident(game.install, game.tables);
        resident.load_resident();
        const auto kept = [&](const std::string& name) {
            const auto file = resident.file_of(name);
            return !file || resident.is_resident(*file);
        };
        const auto& bodies = game.tables.bodies;
        for (std::size_t race = 0; race <= 7; ++race) {
            for (const bool woman : {false, true}) {
                const auto number = odl::data::party_body_type(race, woman);
                CAPTURE(number);
                const auto& body_type = bodies.body_type(number);
                CHECK(resident.is_resident(resident.file_of(body_type.model.file).value()));
                for (std::uint8_t style = 0; style < odl::data::BodyTable::style_count; ++style) {
                    CHECK(std::ranges::all_of(bodies.animations(body_type, style),
                                              [&](const auto& animation) { return kept(animation.file); }));
                }
            }
        }
        CHECK(std::ranges::all_of(game.tables.effects.models, [&](const auto& model) { return kept(model.file); }));
        for (const auto prop : odl::assets::frequent_models(game.install, game.tables, 5).props) {
            CHECK(kept(game.tables.models.model(prop).file));
        }
        CHECK(!resident.is_resident(resident.file_of(game.tables.item_models.find(1)->file).value()));

        const auto read = from_files.load_body(30).value();
        const auto shared = resident.load_body(30).value();
        CHECK(shared.textures == read.textures);
        CHECK(shared.meshes.size() == read.meshes.size());
        const auto of_files = from_files.body_animations(30, 1, read.models.front()).animations;
        const auto of_memory = resident.body_animations(30, 1, shared.models.front()).animations;
        CHECK(!of_files.empty());
        CHECK(std::ranges::equal(of_files, of_memory, [](const auto& a, const auto& b) {
            return a.first == b.first && a.second.duration == b.second.duration;
        }));
    }
}

RELEASE_TEST_CASE("game data: the models of the tables that the game has files for load, and those of the sky") {
    for (const auto& root : install_dirs<Release>()) {
        LoadedGame game(root);
        const odl::assets::ModelLibrary library(game.install, game.tables);
        const auto has_file = [&](const std::string& name) { return library.file_of(name).has_value(); };

        // Whether `is_right` holds for every number below `count`, asked from several threads at once.
        const auto all_right = [](std::size_t count, const auto& is_right) {
            constexpr std::size_t threads = 6;
            std::vector<std::future<bool>> parts;
            for (std::size_t first = 0; first < threads; ++first) {
                parts.push_back(std::async(std::launch::async, [=, &is_right] {
                    bool right = true;
                    for (auto number = first; number < count; number += threads) {
                        right = is_right(number) && right;
                    }
                    return right;
                }));
            }
            return std::ranges::all_of(parts, [](auto& part) { return part.get(); });
        };
        const auto& models = game.tables.models.models;
        CHECK(all_right(models.size(), [&](std::size_t number) {
            return library.load_model(number).has_value() == has_file(models[number].file);
        }));
        const auto& body_types = game.tables.bodies.body_types;
        CHECK(all_right(body_types.size(), [&](std::size_t body_type) {
            return library.load_body(body_type).has_value() == has_file(body_types[body_type].model.file);
        }));
        const auto sky = library.load_sky_models();
        CHECK(sky.of_file.size() == game.tables.sky_models.files.size());
        CHECK(std::ranges::all_of(sky.of_file, [&](const auto& index) { return index && *index < sky.models.size(); }));
        CHECK(sky.models.empty() == !is_steam_edition(root));
    }
}
