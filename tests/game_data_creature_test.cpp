#include "game_data.h"
#include "installs.h"

#include "engine/data/action_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/encounter_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/npc_script.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/terrain_files.h"
#include "engine/rules/creature_moves.h"
#include "engine/rules/encounters.h"
#include "engine/rules/inventory.h"
#include "engine/rules/kill_quests.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/npc_script.h"
#include "engine/simulation/collision.h"
#include "engine/simulation/creature_animation.h"
#include "engine/level/creatures.h"
#include "engine/level/doors.h"
#include "engine/level/floor.h"
#include "engine/level/gear.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/player_movement.h"
#include "engine/level/props.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/simulation.h"
#include "engine/simulation/walking.h"
#include "engine/model/drawable.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/scenery.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <utility>
#include <vector>

using namespace odl::formats;

namespace {

// Whether a step took a creature further into a creature or a prop than it was.
bool steps_into(const odl::simulation::Obstacles& obstacles, std::uint32_t number, const odl::simulation::Body& body,
                const odl::formats::Vec3& from, const odl::formats::Vec3& to) {
    const auto near = obstacles.around(number, body, to, odl::simulation::Walk::max_step_height, 0.0F);
    return std::ranges::any_of(near, [&](const odl::simulation::Obstacle& obstacle) {
        const float distance = obstacle.distance_to(to);
        return distance < obstacle.radius + body.radius - 8.0F && distance < obstacle.distance_to(from) - 1.5F;
    });
}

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

RELEASE_TEST_CASE("game data: a player character gets about in every level, and never into its walls") {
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
        std::size_t rolls = 0;
        std::size_t climbs = 0;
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
                odl::simulation::PlayerMovement player(start, static_cast<float>(random() % 1024),
                                                       odl::simulation::target_at(start).body);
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
                        steering.agility.athletics = 4;
                        if (wish % 3 == 1) {
                            steering.rolls = static_cast<odl::simulation::Roll>(wish % 4 % 3);
                            ++rolls;
                        }
                        steering.turn = static_cast<float>(random() % 400) - 200.0F;
                        jumps += steering.jumps;
                    }
                    const auto before = player.feet();
                    const bool was_climbing = player.climb().has_value();
                    player.update(1.0F / 30.0F, steering, paths);
                    climbs += was_climbing && !player.climb();
                    steering.turn = 0.0F;
                    steering.jumps = false;
                    steering.rolls.reset();
                    const auto feet = player.feet();
                    // Here and there the hull has a crack beside a wall. One that falls out of the level is
                    // put back where it stood.
                    if (feet.y - before.y > 32768.0F) {
                        ++put_back;
                        continue;
                    }
                    longest_step = std::max(longest_step, std::hypot(feet.x - before.x, feet.z - before.z));
                    farthest = std::max(farthest, length(feet - start));
                    falls += player.landed_after().value_or(0.0F) > 512.0F;
                    swims += player.swims();
                    const auto at = feet * (1.0F / world_units_per_level_unit);
                    in_a_wall = in_a_wall || odl::level::sweep(bsp, at, at).share == 0.0F;
                }
                const auto end = player.feet() * (1.0F / world_units_per_level_unit);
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
        CHECK(rolls > 1000);
        CHECK(climbs > 5);
        CHECK(put_back <= 3);
    }
}

RELEASE_TEST_CASE("game data: no door of a level shuts on a player character that stands in its way") {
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
                simulation.set_player({30, start, 0.0F, actions});
                simulation.open_doors(false);
                double now = 0.0;
                bool shut_on_it = false;
                for (int i = 0; i < 300; ++i) {
                    now += 1.0 / 30.0;
                    simulation.update(1.0F / 30.0F, now, std::nullopt);
                    const auto feet = simulation.player()->movement.feet() * (1.0F / world_units_per_level_unit);
                    shut_on_it = shut_on_it ||
                                 odl::level::sweep(bsp, feet, feet, simulation.doors().placements()).share == 0.0F;
                }
                CHECK(!shut_on_it);
                pushed += length(simulation.player()->movement.feet() - start) > 1.0F;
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
    using odl::simulation::NpcScript;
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
                std::optional<NpcScript> script;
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

RELEASE_TEST_CASE("game data: a bat flies about every level and a fish swims about its water, and neither gets into a "
                  "wall") {
    using odl::formats::Vec3;
    using odl::simulation::Liquid;
    using odl::simulation::Medium;
    constexpr std::size_t bat = 387;
    constexpr std::size_t fish = 692;
    constexpr float units = odl::level::world_units_per_level_unit;
    constexpr float frame = 1.0F / 30.0F;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        SolidPropsOfLevels solid_props(root);
        std::map<std::size_t, int> made;
        int in_a_wall = 0;
        int out_of_the_water = 0;
        int too_low = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            odl::simulation::Obstacles obstacles;
            obstacles.set_props(0, solid_props.of(LevelObjects::parse(read_companion(path, "bol")), bsp));
            const odl::simulation::Paths paths(bsp, navigation, obstacles);
            for (const auto number : {bat, fish}) {
                const auto kind = MonsterRecord::parse(monsters.record(number));
                const auto medium = number == bat ? Medium::Land : Medium::Water;
                const auto from = paths.nearest({}, medium);
                std::minstd_rand random;
                const auto to = from ? paths.wander_destination(*from, medium, random) : std::nullopt;
                if (!to || to == from || !paths.route(*from, *to, medium)) {
                    continue;
                }
                const auto& waypoint = paths.position(*from);
                odl::level::Creature creature;
                creature.position = {waypoint.x, paths.standing_height(waypoint), waypoint.z};
                odl::simulation::ActingCreature acting(creature, kind, 300.0F);
                odl::simulation::WorldFlags flags;
                const float height = acting.body_height();
                float farthest = 0.0F;
                for (float now = 0.0F; now < 20.0F; now += frame) {
                    acting.update(frame, {paths, 1, flags, random, std::nullopt});
                    const auto at = acting.position();
                    farthest = std::max(farthest, std::hypot(at.x - waypoint.x, at.z - waypoint.z));
                    in_a_wall +=
                        odl::level::in_open_space(bsp, Vec3{at.x, at.y + height, at.z} * (1.0F / units)) ? 0 : 1;
                    if (number == fish) {
                        out_of_the_water += paths.liquid_at(at) == Liquid::Water ? 0 : 1;
                    } else if (now > 1.0F) {
                        const auto ground = odl::simulation::ground_below(paths, at, 64.0F);
                        const bool under_a_ceiling =
                            odl::simulation::headroom(paths, acting.body(), at, 128.0F) < 128.0F;
                        too_low += ground && !under_a_ceiling && at.y - *ground < 512.0F ? 1 : 0;
                    }
                }
                ++made[number];
                CHECK(farthest > 1024.0F);
            }
        }
        CHECK(made[bat] > 30);
        CHECK(made[fish] > 4);
        CHECK(in_a_wall == 0);
        CHECK(out_of_the_water == 0);
        // For a moment where the floor rises.
        CHECK(too_low < 60);
    }
}

RELEASE_TEST_CASE("game data: every creature that an event spawns at a spot, or a spawner, has room for it there") {
    using odl::data::EncounterTable;
    using odl::data::SegmentTable;
    using odl::simulation::SceneEvents;
    using odl::simulation::Simulation;
    constexpr std::size_t demon_gate_wall = 506;
    constexpr std::int16_t starts_it = 1;
    constexpr float frame = 1.0F / 30.0F;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto declarations = game_file(root, R"(events\.dcl)");
        const auto code = find_file_ignoring_case(declarations.parent_path(), "EVENTS.COD");
        REQUIRE(code.has_value());
        const auto scripts = EventScripts::parse(read_file(declarations), read_file(*code));
        const auto& imported = imported_from(root);
        const auto segments = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto places = EncounterTable::parse(read_file(imported / EncounterTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto terrain = TerrainFiles::find(root);
        REQUIRE(terrain);
        const auto placements = TerrainFiles(*terrain).placements();
        SolidPropsOfLevels solid_props(root);

        struct Level {
            LevelBsp bsp;
            LevelNavigation navigation;
            std::vector<odl::simulation::SolidProp> props;
        };

        std::size_t made = 0;
        std::size_t out_of_gate_walls = 0;
        std::size_t without_a_level = 0;
        std::vector<std::pair<std::int32_t, std::size_t>> without_room;
        for (std::int32_t segment = 0; segment < 64; ++segment) {
            CAPTURE(segment);
            const auto& levels = segments.segments.at(static_cast<std::size_t>(segment)).levels;
            std::map<std::int32_t, Level> loaded;
            const auto scene = load_scene_slot(declarations.parent_path(), segment);
            for (std::size_t i = 0; i < scene.triggers.triggers.size(); ++i) {
                CAPTURE(i);
                auto trigger = scene.triggers.triggers[i];
                const auto* event = scripts.find(trigger.event);
                const auto makes = [](const auto& instruction) {
                    return instruction.opcode == EventScripts::SpawnCreature ||
                           instruction.opcode == EventScripts::StartSpawner;
                };
                if (event == nullptr || std::ranges::none_of(event->instructions, makes)) {
                    continue;
                }
                const auto& instruction = *std::ranges::find_if(event->instructions, makes);
                const bool is_a_spawner = instruction.opcode == EventScripts::StartSpawner;
                const auto operand = [&](std::size_t number) {
                    return trigger.arguments.at(instruction.arguments.at(number));
                };
                const auto level = operand(is_a_spawner ? 5 : 4);

                trigger.active = true;
                trigger.state = starts_it;
                trigger.condition = SceneTriggers::Condition::Rising;
                odl::simulation::SceneTables alone;
                alone.triggers.triggers = {trigger};
                odl::simulation::WorldFlags flags;
                SceneEvents events(segment, alone, scripts, flags);
                flags.set(segment, starts_it, 1);
                if (is_a_spawner) {
                    flags.set(segment, operand(16), 1);
                }
                const bool on_the_overworld = level == SceneBounds::terrain;
                if (!on_the_overworld && static_cast<std::size_t>(level) > levels.size()) {
                    ++without_a_level;
                    continue;
                }
                std::optional<Simulation> simulation;
                if (on_the_overworld) {
                    simulation.emplace([](const Vec3&, const auto&) { return 0.0F; }, nullptr, flags, &events);
                } else {
                    auto& [bsp, navigation, props] = loaded[level];
                    if (bsp.models.empty()) {
                        const auto path =
                            game_file(root, levels[static_cast<std::size_t>(level) - 1].name + R"(\.bsp)");
                        bsp = LevelBsp::parse(read_file(path));
                        navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
                        props = solid_props.of(LevelObjects::parse(read_companion(path, "bol")), bsp);
                    }
                    simulation.emplace(bsp, navigation, odl::level::MovingDoors(),
                                       static_cast<std::uint32_t>(level), flags, &events);
                    simulation->obstacles().set_props(0, props);
                }
                simulation->set_spawning({&places,
                                          &monsters,
                                          odl::rules::Encounters(false),
                                          static_cast<std::uint8_t>(segment),
                                          on_the_overworld,
                                          {}});
                if (is_a_spawner && on_the_overworld && operand(12) > 0) {
                    const auto wall = std::ranges::find(placements, operand(12), &TerrainPlacement::id);
                    REQUIRE(wall != placements.end());
                    CHECK(wall->kind == TerrainPlacement::Kind::Prop);
                    CHECK(wall->number == demon_gate_wall);
                    odl::simulation::ModelledProp prop;
                    const odl::model::Drawable drawable;
                    const odl::model::AnimationSet animations;
                    prop.prop.object = static_cast<std::uint32_t>(wall->id);
                    prop.prop.kind = demon_gate_wall;
                    prop.prop.position = wall->position;
                    prop.model = {&drawable, &animations, std::nullopt};
                    simulation->add_prop(prop, 0.0);
                    ++out_of_gate_walls;
                }

                std::vector<odl::level::Spawn> spawns;
                for (float now = 0.0F; now < 6.0F && spawns.empty(); now += frame) {
                    simulation->update(frame, double{now}, std::nullopt);
                    spawns = simulation->take_spawns();
                }
                if (spawns.empty()) {
                    without_room.emplace_back(segment, i + 1);
                    continue;
                }
                CHECK(spawns.size() == 1);
                CHECK(spawns[0].monster == operand(is_a_spawner ? 1 : 0));
                ++made;
            }
        }
        CHECK(made == 97);
        // The beds of the barracks are too near, in the original as well.
        CHECK(without_room == std::vector<std::pair<std::int32_t, std::size_t>>{{49, 128}});
        // Segment 39, which the game does not load.
        CHECK(without_a_level == 1);
        CHECK(out_of_gate_walls == 32);
    }
}

RELEASE_TEST_CASE("game data: a monster that an event spawns for a quest settles that quest as it dies") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto scene = load_scene_slot(game_file(root, R"(events\.dcl)").parent_path(), 0);
        const auto& triggers = scene.triggers.triggers;
        std::size_t checked = 0;
        for (const auto& trigger : triggers) {
            if (!trigger.active || trigger.event != "@IFNOTSTATEONQUESTCALLEVENT") {
                continue;
            }
            const auto flag = trigger.arguments[0];
            const auto quest = trigger.arguments[2];
            CAPTURE(quest);
            CHECK(trigger.arguments[3] == 1);
            const auto& makes = triggers.at(static_cast<std::size_t>(trigger.arguments[4]) - 1);
            REQUIRE(makes.event == "@MAKEMONSTER");
            const auto monster = static_cast<std::uint16_t>(makes.arguments[0]);
            // Quest 40 is done once the painting that this one stole is back.
            constexpr std::uint16_t thief = 675;
            if (monster == thief) {
                continue;
            }
            // The only one whose flag stays set.
            constexpr std::uint16_t mog = 807;
            const auto settled = odl::rules::kill_quests_of(monster, steam);
            CHECK(settled.flag == (monster == mog ? std::nullopt : std::optional(flag)));
            CHECK(std::ranges::count(settled.quests, quest) == 1);
            ++checked;
        }
        CHECK(checked == (steam ? 36 : 29));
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
            // All that the player can do without a word: be in every area, kill whoever has to be, and use every
            // switch, with its key, and every prop with a trap.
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
                    odl::data::Character character;
                    character.give(one.key);
                    running.operate(one.object, &character);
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
        // The others wait for a flag that only the talk of an NPC sets.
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
                std::optional<odl::simulation::NpcScript> script;
                if (kind.npc != 0) {
                    script.emplace(odl::formats::disassemble_npc_script(scripts.bytecode(kind.npc)),
                                   static_cast<std::int32_t>(creature.instance), kind.npc);
                }
                odl::simulation::ActingCreature acting(creature, kind, 300.0F, std::move(script));
                // Somewhere near, in its sight.
                std::optional<odl::simulation::Target> player;
                const auto someone = odl::simulation::body_of(MonsterRecord{});
                for (int turn = 0; turn < 16 && !player; ++turn) {
                    const float angle = static_cast<float>(turn) * std::numbers::pi_v<float> / 8.0F;
                    const auto& from = creature.position;
                    const auto feet = paths.footing(
                        {from.x + 1500.0F * std::sin(angle), from.y, from.z + 1500.0F * std::cos(angle)});
                    if (feet && paths.sees(from, acting.body().height, *feet, someone.height)) {
                        player = {*feet, someone};
                    }
                }
                std::minstd_rand random;
                odl::simulation::WorldFlags flags;
                const auto live = [&](float seconds, const std::optional<odl::simulation::Target>& with) {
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
                    CHECK(!live(2.0F, player));
                    acting.wake();
                } else if (live(4.0F, player)) {
                    ++come_out;
                    CHECK(creature.hides);
                } else if (acting.speak(); live(4.0F, player)) {
                    ++get_up;
                    CHECK(kind.npc != 0);
                } else {
                    ++sleep_on;
                    continue;
                }
                if (player && kind.npc == 0 && kind.speed != 0) {
                    live(10.0F, player);
                    CHECK(acting.behaviour().has_target);
                    CHECK(!acting.hidden());
                    const auto at = acting.position();
                    const float left = std::hypot(at.x - player->feet.x, at.z - player->feet.z);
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

RELEASE_TEST_CASE("game data: the scripts of the overworld's NPCs send them round its water, its props and each "
                  "other, and none wanders") {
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
            odl::simulation::NpcScript script(odl::formats::disassemble_npc_script(scripts.bytecode(kind.npc)),
                                              static_cast<std::int32_t>(creature.instance));
            std::minstd_rand random(creature.number);
            auto alone = script;
            odl::simulation::Behaviour behaviour;
            for (int step = 0; step < 30; ++step) {
                alone.update(1.0F / 30.0F, {behaviour, flags, random, [](float) { return false; }, std::nullopt});
            }
            const bool wanders =
                behaviour.mode == odl::simulation::Behaviour::goes_about && !alone.orders().destination;
            CHECK(!wanders);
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
                                  {paths, odl::simulation::overworld_level, flags, one.random, std::nullopt});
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

RELEASE_TEST_CASE("game data: the bodies of the player have the animations of a shot and of a throw, and every bow "
                  "and weapon to throw of a player has something to fly") {
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto actions = ActionTable::parse(read_file(imported / ActionTable::file_name));

        // The body type and the weapon stance, as body type x 10 + stance.
        std::set<std::size_t> without_the_animation;
        for (std::size_t race = 0; race <= 7; ++race) {
            for (const bool is_female : {false, true}) {
                const auto number = odl::data::player_body_type(race, is_female);
                for (std::uint8_t style = 0; style < BodyTable::style_count; ++style) {
                    const auto had = bodies.animations(bodies.body_type(number), style);
                    for (const bool thrown : {false, true}) {
                        const auto wanted = odl::simulation::animations_of(
                            {odl::rules::shot_of_a_player(thrown).action}, number, actions);
                        const bool has_it = !wanted.empty() && std::ranges::all_of(wanted, [&](std::uint8_t one) {
                            return std::ranges::any_of(had, [&](const auto& has) { return has.number == one; });
                        });
                        if (!has_it) {
                            without_the_animation.insert(number * 10 + style);
                        }
                    }
                }
            }
        }
        CHECK(without_the_animation.empty());

        std::set<std::size_t> bows;
        std::set<std::size_t> thrown_weapons;
        std::set<std::size_t> with_nothing_to_fly;
        for (std::size_t id = 1; id <= items.count(); ++id) {
            const auto& weapon = items.item(id);
            if (weapon.category != ItemRecord::Weapon || (weapon.kind != 1 && weapon.kind != 2) ||
                weapon.has(ItemRecord::CannotBePickedUp)) {
                continue;
            }
            (weapon.kind == 1 ? thrown_weapons : bows).insert(id);
            odl::data::Character character;
            character.carried = {{static_cast<std::int32_t>(id), 1, true}};
            character.ranged_in_hand = true;
            const auto missile = odl::rules::missile_in_hand(character, items);
            if (missile == 0 || item_models.find(items.item(missile).world_model) == nullptr ||
                (items.item(missile).category == ItemRecord::Ammunition) != (weapon.kind == 2)) {
                with_nothing_to_fly.insert(id);
            }
        }
        CHECK(bows.size() > 10);
        CHECK(thrown_weapons.size() > 5);
        CHECK(with_nothing_to_fly.empty());
    }
}

RELEASE_TEST_CASE(
    "game data: the bodies of the player have the animation of every move of an attack, for each weapon stance") {
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto actions = ActionTable::parse(read_file(imported / ActionTable::file_name));

        // The body type and the weapon stance, as body type x 10 + stance.
        std::set<std::size_t> without_the_animation;
        for (std::size_t race = 0; race <= 7; ++race) {
            for (const bool is_female : {false, true}) {
                const auto number = odl::data::player_body_type(race, is_female);
                for (std::uint8_t stance = 0; stance < BodyTable::style_count; ++stance) {
                    const auto had = bodies.animations(bodies.body_type(number), stance);
                    for (const auto action : odl::rules::attack_actions(odl::rules::PlayerAttacker{
                             .steam_version = is_steam_edition(root), .weapon_stance = stance})) {
                        const auto wanted = odl::simulation::animations_of({action}, number, actions);
                        const bool has_it = !wanted.empty() && std::ranges::all_of(wanted, [&](std::uint8_t one) {
                            return std::ranges::any_of(had, [&](const auto& has) { return has.number == one; });
                        });
                        if (!has_it) {
                            without_the_animation.insert(number * 10 + stance);
                        }
                    }
                }
            }
        }
        CHECK(without_the_animation.empty());
    }
}

RELEASE_TEST_CASE("game data: a player that steps to a side stands on a foot that goes to the other side") {
    namespace action = odl::level::creature_action;
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto actions = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto folder = game_file(root, "PCHM_move_climbing.gr2").parent_path();
        for (const bool is_female : {false, true}) {
            odl::level::Creature player;
            player.body_type = odl::data::player_body_type(0, is_female);
            const auto& body = bodies.body_type(player.body_type);
            const auto file = find_file_ignoring_case(folder, odl::data::ModelTable::opened_file(body.model.file));
            REQUIRE(file);
            const auto drawable = untextured_drawable(*file);
            const auto animations =
                odl::model::AnimationSet::of(body.model, drawable.models.front(), scenes_of(folder));
            const auto transform = odl::level::transform_of(player, bodies);
            const auto foot = [&](const odl::model::Pose& pose, const char* bone) {
                const auto at = drawable.bone_position(pose, bone);
                REQUIRE(at);
                return odl::model::transform_point(transform, *at);
            };
            // How far the lower foot goes to the right in the course of the animation.
            const auto planted_foot_goes = [&](std::size_t number) {
                const auto* animation = animations.find(actions.plays(number, player.body_type).at(0).animation.value());
                REQUIRE(animation != nullptr);
                constexpr int samples = 60;
                float gone = 0;
                auto before = drawable.pose(animation, 0.0F);
                for (int sample = 1; sample <= samples; ++sample) {
                    auto pose = drawable.pose(animation, animation->duration * static_cast<float>(sample) /
                                                             static_cast<float>(samples + 1));
                    const bool left_is_lower = foot(pose, "Bip01 L Foot").z < foot(pose, "Bip01 R Foot").z;
                    const auto* bone = left_is_lower ? "Bip01 L Foot" : "Bip01 R Foot";
                    gone += foot(pose, bone).x - foot(before, bone).x;
                    before = std::move(pose);
                }
                return gone;
            };
            CHECK(planted_foot_goes(action::step_left) > 100.0F);
            CHECK(planted_foot_goes(action::step_right) < -100.0F);
            CHECK(planted_foot_goes(action::guard_to_the_left) > 100.0F);
            CHECK(planted_foot_goes(action::guard_to_the_right) < -100.0F);
        }
    }
}

TEST_CASE("game data: a game of Steam has the monsters that the encounter tables of the Collector's Edition name, and "
          "not the other way round") {
    const auto collectors = install_dirs<CollectorsEdition>();
    const auto steam = install_dirs<SteamEdition>();
    if (collectors.empty() || steam.empty()) {
        return;
    }
    using odl::data::EncounterTable;
    using odl::formats::MonsterRecord;
    const auto monsters_in = [](const std::filesystem::path& root) {
        return odl::formats::RecordTable::parse(
            odl::formats::read_file(*odl::formats::find_file_ignoring_case(root, "D6MONS.DAT")), MonsterRecord::size);
    };
    const auto of_collectors = monsters_in(collectors.front());
    const auto of_steam = monsters_in(steam.front());
    // The numbers in the tables of an install that are not monsters of the same body type in both.
    const auto strangers = [&](const std::filesystem::path& root) {
        const auto places =
            EncounterTable::parse(odl::formats::read_file(imported_from(root) / EncounterTable::file_name));
        std::set<std::uint16_t> numbers;
        const auto look_at = [&](const auto& tables) {
            for (const auto& table : tables) {
                for (const auto& row : table) {
                    numbers.insert(row.begin(), row.end());
                }
            }
        };
        look_at(places.tables);
        look_at(places.water_tables);
        numbers.erase(0);
        std::erase_if(numbers, [&](std::uint16_t number) {
            return number <= of_collectors.count() && number <= of_steam.count() &&
                   MonsterRecord::parse(of_collectors.record(number)).body_type ==
                       MonsterRecord::parse(of_steam.record(number)).body_type;
        });
        return numbers;
    };
    CHECK(strangers(collectors.front()).empty());
    CHECK(strangers(steam.front()).contains(391));
}
