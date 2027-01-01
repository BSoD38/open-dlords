#include "game_data.h"
#include "installs.h"

#include "engine/data/model_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/string_table.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"
#include "engine/model/drawable.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/world_flags.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl::formats;

namespace {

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

RELEASE_TEST_CASE("game data: the switches of a puzzle open its door once all of them are as they should be") {
    using odl::simulation::SceneEvents;
    struct Puzzle {
        std::int32_t segment;
        std::vector<std::uint32_t> props;
        std::uint32_t door;
    };
    const std::vector<Puzzle> puzzles{
        {9, {100009, 100010, 100011, 100012}, 100027},
        {47, {100051, 100052}, 100008},
        // The second and the fourth of four switches, whose flags have to read 0101.
        {49, {100025, 100027}, 100048},
        {50, {200005, 200006, 200007, 200008}, 200007},
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto declarations = game_file(root, R"(events\.dcl)");
        const auto code = find_file_ignoring_case(declarations.parent_path(), "EVENTS.COD");
        REQUIRE(code.has_value());
        const auto scripts = EventScripts::parse(read_file(declarations), read_file(*code));
        for (const auto& puzzle : puzzles) {
            CAPTURE(puzzle.segment);
            const SceneObjectId door{puzzle.door};
            odl::simulation::WorldFlags flags;
            SceneEvents events(puzzle.segment, load_scene_slot(declarations.parent_path(), puzzle.segment), scripts,
                               flags);
            odl::data::Character character;
            for (const auto& one : load_scene_slot(declarations.parent_path(), puzzle.segment).switches.switches) {
                if (one.key > 0) {
                    character.give(one.key);
                }
            }
            const auto opens = [&] {
                events.update(0.0F, static_cast<std::int32_t>(door.level()), {}, [](SceneObjectId) { return false; });
                return std::ranges::any_of(events.take_outcome(door.level()).doors,
                                           [&](const auto& sent) { return sent.door == door && sent.open; });
            };
            CHECK(!opens());
            for (const auto prop : puzzle.props) {
                CAPTURE(prop);
                CHECK(events.operate({prop}, &character));
                CHECK(opens() == (prop == puzzle.props.back()));
            }
        }
    }
}

RELEASE_TEST_CASE("game data: every prop that an event or a switch puts an item on has the bone that holds it") {
    using odl::data::ModelTable;
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto declarations = game_file(root, R"(events\.dcl)");
        const auto code = find_file_ignoring_case(declarations.parent_path(), "EVENTS.COD");
        REQUIRE(code.has_value());
        const auto scripts = EventScripts::parse(read_file(declarations), read_file(*code));
        const auto& imported = imported_from(root);
        const auto segments = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto models = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        const auto terrain = TerrainFiles::find(root);
        REQUIRE(terrain);
        const auto placements = TerrainFiles(*terrain).placements();
        const auto kind_of = [&](std::size_t segment, SceneObjectId id) -> std::optional<std::size_t> {
            if (id.level() == 0) {
                const auto placed = std::ranges::find(placements, id.value, &TerrainPlacement::id);
                return placed != placements.end() && placed->kind == TerrainPlacement::Kind::Prop
                           ? std::optional<std::size_t>(placed->number)
                           : std::nullopt;
            }
            const auto& level = segments.segments[segment].levels.at(id.level() - 1);
            const auto path = game_file(root, level.name + R"(\.bsp)");
            const auto objects = LevelObjects::parse(read_companion(path, "bol")).objects;
            const auto& object = objects.at(id.record() - 1);
            return object.kind == LevelObjects::Kind::Prop ? std::optional<std::size_t>(object.number) : std::nullopt;
        };

        std::map<std::size_t, bool> holds_items;
        std::size_t by_events = 0;
        std::size_t by_switches = 0;
        for (std::size_t segment = 0; segment < segments.segments.size(); ++segment) {
            CAPTURE(segment);
            const auto scene = load_scene_slot(declarations.parent_path(), static_cast<int>(segment));
            std::set<std::uint32_t> holders;
            for (const auto& trigger : scene.triggers.triggers) {
                const auto* event = scripts.find(trigger.event);
                REQUIRE(event != nullptr);
                for (const auto& instruction : event->instructions) {
                    if (instruction.opcode == EventScripts::AttachItem) {
                        holders.insert(static_cast<std::uint32_t>(trigger.arguments.at(instruction.arguments.at(1))));
                        ++by_events;
                    }
                }
            }
            for (const auto& one : scene.switches.switches) {
                if (!one.level_part && one.key > 0 && (one.flags & SceneSwitches::HoldsKey) != 0) {
                    holders.insert(one.object.value);
                    ++by_switches;
                }
            }
            for (const auto value : holders) {
                CAPTURE(value);
                const SceneObjectId id{value};
                const auto kind = kind_of(segment, id);
                REQUIRE(kind.has_value());
                const auto model = static_cast<std::size_t>(PropRecord::parse(kinds.record(*kind)).model);
                const auto [found, is_new] = holds_items.try_emplace(model);
                if (is_new) {
                    found->second = prop_drawable(*folder, models, model).bone_of("GemBase").has_value();
                }
                CHECK(found->second);
            }
        }
        CHECK(by_events == 15);
        CHECK(by_switches == 31);
    }
}

RELEASE_TEST_CASE("game data: the imported segment table gives the levels that the scene tables count on") {
    using odl::data::SceneRules;
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto passages = SceneRules::parse(read_file(imported / SceneRules::file_name)).passages;
        const auto prop_kinds = load_table(root, R"(d6prop\.dat)", PropRecord::size);
        const auto level_directory = game_file(root, R"(.*\.bsp)").parent_path();
        const auto scene_directory = game_file(root, R"(events\.dcl)").parent_path();

        std::size_t level_total = 0;
        std::size_t named_objects = 0;
        std::size_t passages_of_levels = 0;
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
            for (const auto& [segment, prop, string] : passages) {
                if (segment == number) {
                    CAPTURE(prop.value);
                    REQUIRE(objects.has(prop, LevelObjects::Kind::Prop));
                    const auto kind = objects.levels[prop.level() - 1].objects[prop.record() - 1].number;
                    CHECK((PropRecord::parse(prop_kinds.record(kind)).flags & PropRecord::Usable) != 0);
                    ++passages_of_levels;
                }
            }
        }
        CHECK(level_total == 54);
        CHECK(named_objects == (is_steam_edition(root) ? 723 : 721));
        CHECK(passages_of_levels == 67);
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
            CHECK(segment.encounters.distance >= 3072);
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
                // The overworld places the player by entry number alone.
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
        CHECK(rules.ladders.size() == 22);
        CHECK(std::ranges::count(rules.ladders, 0, &odl::data::Ladder::segment) == 10);

        const auto strings = StringTable::parse(read_file(game_file(root, R"(d6string\.dat)")));
        const auto kinds = load_table(root, R"(d6prop\.dat)", PropRecord::size);
        const auto terrain = TerrainFiles::find(root);
        REQUIRE(terrain.has_value());
        const auto placements = TerrainFiles(*terrain).placements();
        CHECK(rules.passages.size() == 90);
        std::set<std::uint32_t> named(rules.other_strings_of_passages.begin(), rules.other_strings_of_passages.end());
        for (const auto& passage : rules.passages) {
            CAPTURE(passage.prop.value);
            named.insert(passage.string);
            if (passage.segment == 0) {
                const auto placed = std::ranges::find(placements, static_cast<std::int32_t>(passage.prop.value),
                                                      &TerrainPlacement::id);
                REQUIRE(placed != placements.end());
                REQUIRE(placed->kind == TerrainPlacement::Kind::Prop);
                const auto kind = PropRecord::parse(kinds.record(static_cast<std::size_t>(placed->number)));
                CHECK((kind.flags & PropRecord::Usable) != 0);
            }
        }
        CHECK(named.size() == 96);
        CHECK(std::ranges::all_of(named, [&](std::uint32_t string) { return strings.find(string) != nullptr; }));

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
