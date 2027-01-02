#include "game_data.h"
#include "installs.h"
#include "temporary_directory.h"

#include "engine/assets/effect_textures.h"
#include "engine/assets/frequent_models.h"
#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/sound_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/overworld.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/tables.h"
#include "engine/assets/textures.h"
#include "engine/data/action_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/effect_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/image.h"
#include "engine/importer/import.h"
#include "engine/simulation/actor.h"
#include "engine/level/creatures.h"
#include "engine/level/doors.h"
#include "engine/level/gear.h"
#include "engine/level/items.h"
#include "engine/level/level_mesh.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/level/water.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/sky/sky.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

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
                    const auto script = odl::assets::npc_script(game.install, game.tables, creature, kind);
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
        CHECK(tables.characters);
        CHECK(tables.scripts);
        CHECK(tables.treasures);
        CHECK(tables.treasure_lists);
        CHECK(tables.monster_sounds);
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
        CHECK(!lacking.characters);
        CHECK(!lacking.scripts);
        CHECK(!lacking.treasures);
        CHECK(!lacking.treasure_lists);
        CHECK(!lacking.monster_sounds);
        CHECK(reports.size() == 7);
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

RELEASE_TEST_CASE("game data: every sound effect is decoded") {
    for (const auto& root : install_dirs<Release>()) {
        std::vector<std::string> reports;
        const odl::assets::Install install(root, [&](const std::string& message) { reports.push_back(message); });
        const odl::assets::SoundLibrary sounds(install);
        CHECK(reports == std::vector<std::string>{});
        int found = 0;
        for (int number = 0; number < 742; ++number) {
            found += sounds.find(number) != nullptr ? 1 : 0;
        }
        CHECK(found == 691);
    }
}

RELEASE_TEST_CASE("game data: the models that many parts of the world have are counted") {
    for (const auto& root : install_dirs<Release>()) {
        const LoadedGame game(root);
        const auto in_parts = [&](std::size_t min_parts) {
            return odl::assets::frequent_models(game.install, game.tables, min_parts);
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

RELEASE_TEST_CASE("game data: the body types of player characters stay in memory with all their animations and "
                  "their hair") {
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
            for (const bool is_female : {false, true}) {
                const auto number = odl::data::player_body_type(race, is_female);
                CAPTURE(number);
                const auto& body_type = bodies.body_type(number);
                CHECK(resident.is_resident(resident.file_of(body_type.model.file).value()));
                for (std::uint8_t style = 0; style < odl::data::BodyTable::style_count; ++style) {
                    CHECK(std::ranges::all_of(bodies.animations(body_type, style),
                                              [&](const auto& animation) { return kept(animation.file); }));
                }
                const auto hair = odl::level::hair_of(static_cast<std::int32_t>(number), {}, 0, game.tables.gear());
                CHECK((!hair || kept(game.tables.item_models.find(hair->model)->file)));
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
        odl::assets::ModelLibrary keeping(game.install, game.tables);
        keeping.keep_all_files();
        for (int i = 0; i < 2; ++i) {
            CHECK(keeping.load_body(30).value().textures == read.textures);
        }
        CHECK(shared.meshes.size() == read.meshes.size());
        const auto file_animations = from_files.body_animations(30, 1, read.models.front()).animations;
        const auto resident_animations = resident.body_animations(30, 1, shared.models.front()).animations;
        CHECK(!file_animations.empty());
        CHECK(std::ranges::equal(file_animations, resident_animations, [](const auto& a, const auto& b) {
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
        CHECK(sky.model_by_file.size() == game.tables.sky_models.files.size());
        CHECK(std::ranges::all_of(sky.model_by_file,
                                  [&](const auto& index) { return index && *index < sky.models.size(); }));
        CHECK(sky.models.empty() == !is_steam_edition(root));
    }
}
