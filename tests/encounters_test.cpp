#include "byte_builder.h"
#include "encounter_code.h"
#include "walled_level.h"

#include "engine/rules/encounters.h"
#include "engine/simulation/simulation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace odl;
using formats::Dice;
using formats::MonsterRecord;
using formats::Vec3;
using rules::Encounters;

namespace {

constexpr float frame = 1.0F / 30.0F;
constexpr std::uint8_t overworld = 0;
constexpr std::uint8_t dungeon_kind = 15;
const data::SegmentEncounters usual{true, 5000, 5120, 60000, 30000};

struct Kind {
    std::int16_t body_type = 0;
    std::uint32_t flags = 0;
    Dice group{0, 0, 1};
    std::int16_t companion_chance = 0;
    std::array<std::int16_t, 2> companions{};
    std::int32_t radius = 300;
};

std::vector<std::byte> record_of(const Kind& kind) {
    ByteBuilder record;
    record.fixed_text("monster", 22).pad_to(0x98).i32(kind.radius).u32(64).pad_to(0xB0).i16(kind.body_type);
    record.pad_to(0x130).u32(kind.flags).pad_to(0x13C).u32(kind.group.count).u32(kind.group.sides);
    record.u32(kind.group.base).i16(kind.companion_chance).i16(kind.companions[0]).i16(kind.companions[1]);
    return record.pad_to(MonsterRecord::size).bytes;
}

MonsterRecord monster_of(const Kind& kind) { return MonsterRecord::parse(record_of(kind)); }

// Monsters numbered from 1.
formats::RecordTable monsters_of(const std::vector<Kind>& kinds) {
    ByteBuilder table;
    table.u32(static_cast<std::uint32_t>(kinds.size())).pad_to(MonsterRecord::size);
    for (const auto& kind : kinds) {
        const auto record = record_of(kind);
        table.bytes.insert(table.bytes.end(), record.begin(), record.end());
    }
    return formats::RecordTable::parse(table.bytes, MonsterRecord::size);
}

// The lowest and the highest of what `draw` gives in many tries.
std::pair<int, int> range_of(const std::function<int(std::minstd_rand&)>& draw) {
    std::minstd_rand random(7);
    std::pair range(draw(random), 0);
    range.second = range.first;
    for (int i = 0; i < 4000; ++i) {
        const int drawn = draw(random);
        range = {std::min(range.first, drawn), std::max(range.second, drawn)};
    }
    return range;
}

} // namespace

TEST_CASE("the encounter option adds to each number of a segment's timing") {
    CHECK(Encounters(false, 1).timing(usual) == usual);
    CHECK(Encounters(false, 0).timing(usual) == data::SegmentEncounters{true, 10000, 10240, 180000, 150000});
    CHECK(Encounters(true, 2).timing(usual) == data::SegmentEncounters{true, 3000, 2048, 0, -30000});
}

TEST_CASE("a check starts an encounter by the time since the rest, the creatures about and the player's level") {
    const Encounters rules(false);
    std::minstd_rand random(1);
    const auto starts = [&](std::uint8_t segment, bool with_terrain, const rules::Players& players, int about,
                            int fighting, float since_rest) {
        int times = 0;
        for (int i = 0; i < 5600; ++i) {
            times += rules.starts(segment, with_terrain, players, about, fighting, since_rest, random) ? 1 : 0;
        }
        return times;
    };
    const rules::Players seasoned{1, 5, 0};
    CHECK(starts(dungeon_kind, false, seasoned, 0, 0, 34.5F) == 5600);
    CHECK(starts(overworld, true, seasoned, 0, 0, 55.0F) == 5600);
    CHECK(starts(overworld, true, seasoned, 0, 0, 54.9F) < 5600);
    const int at_once = starts(overworld, true, seasoned, 0, 0, 0.0F);
    CHECK(at_once > 50);
    CHECK(at_once < 160);
    CHECK(starts(overworld, true, seasoned, Encounters::max_active, 0, 60.0F) == 0);
    const int during_fight = starts(overworld, true, seasoned, 2, 2, 60.0F);
    CHECK(during_fight > 300);
    CHECK(during_fight < 500);
    // The overworld spares a player of level 1 or 2 while more creatures fight than it has levels.
    CHECK(starts(overworld, true, {1, 2, 0}, 3, 3, 60.0F) == 0);
    CHECK(starts(dungeon_kind, false, {1, 2, 0}, 3, 3, 60.0F) > 0);
    CHECK(starts(overworld, true, {1, 2, 0}, 3, 0, 60.0F) == 5600);
}

TEST_CASE("an encounter draws its monster from the table of the place, or from one of the water") {
    const auto tables = test_encounters();
    const Encounters rules(false);
    std::minstd_rand random(3);
    std::array<int, 3> columns{};
    for (int i = 0; i < 3000; ++i) {
        const auto monster = rules.monster(tables, 1, overworld, false, random);
        REQUIRE(monster >= 100);
        REQUIRE(monster <= 152);
        ++columns[monster % 10];
    }
    CHECK(columns[0] > columns[1]);
    CHECK(columns[1] > columns[2]);
    CHECK(columns[2] > 200);
    CHECK(rules.monster(tables, 0, overworld, false, random) == 0);
    CHECK(rules.monster(tables, 3, overworld, false, random) == 0);
    for (int i = 0; i < 20; ++i) {
        CHECK(rules.monster(tables, 1, 44, true, random) % 10 == 0);
        CHECK(rules.monster(tables, 0, 49, true, random) % 10 <= 1);
    }
    CHECK(rules.distinguishes_water(overworld));
    CHECK(rules.distinguishes_water(49));
    CHECK_FALSE(rules.distinguishes_water(dungeon_kind));
    CHECK_FALSE(rules.distinguishes_water(1));
    CHECK(Encounters(true).distinguishes_water(1));
    const auto hides = monster_of({.flags = MonsterRecord::HidesUnderground});
    CHECK(rules.is_spawned_nearer(overworld, hides));
    CHECK_FALSE(rules.is_spawned_nearer(2, hides));
    CHECK(Encounters(true).is_spawned_nearer(2, hides));
    CHECK_FALSE(rules.is_spawned_nearer(overworld, monster_of({})));
}

TEST_CASE("the strength and the size of an encounter follow the player, the difficulty and the event") {
    const auto wolf = monster_of({});
    const auto rat = monster_of({.body_type = 21});
    const rules::Players seasoned{1, 5, 0};
    const auto strength = [&](const Encounters& rules, bool is_for_event) {
        return range_of([&](std::minstd_rand& random) {
            return rules.plan(dungeon_kind, seasoned, wolf, is_for_event, 0, random).strength;
        });
    };
    CHECK(strength(Encounters(false), false) == std::pair(0, 2));
    CHECK(strength(Encounters(false, 1, 0), false) == std::pair(0, 1));
    CHECK(strength(Encounters(false, 1, 2), false) == std::pair(1, 3));
    CHECK(strength(Encounters(true, 1, 3), false) == std::pair(2, 5));

    const auto limit = [&](std::uint8_t segment, const rules::Players& players, const MonsterRecord& first, int count) {
        return range_of([&](std::minstd_rand& random) {
            return Encounters(false).plan(segment, players, first, count > 0, count, random).limit;
        });
    };
    CHECK(limit(dungeon_kind, {1, 1, 0}, wolf, 0) == std::pair(12, 12));
    CHECK(limit(overworld, seasoned, rat, 0) == std::pair(12, 12));
    CHECK(limit(overworld, {1, 1, 0}, wolf, 0) == std::pair(1, 2));
    CHECK(limit(overworld, {1, 2, 1200}, wolf, 0) == std::pair(4, 5));
    CHECK(limit(overworld, {1, 1, 0}, rat, 0) == std::pair(2, 3));
    CHECK(limit(overworld, {1, 1, 0}, wolf, 6) == std::pair(6, 6));
    CHECK(limit(overworld, {3, 1, 0}, wolf, 6) == std::pair(6, 8));
    CHECK(limit(overworld, {3, 1, 0}, wolf, 1) == std::pair(1, 1));
    std::minstd_rand random(1);
    CHECK(Encounters(false).plan(overworld, seasoned, wolf, true, 6, random).counted);
    CHECK_FALSE(Encounters(false).plan(overworld, seasoned, wolf, true, 0, random).counted);
}

TEST_CASE("a group is as large as the monster's roll, and larger in a strong encounter") {
    const Encounters rules(false);
    const auto pack = monster_of({.group = {1, 3, 0}});
    const auto loner = monster_of({.group = {0, 0, 1}});
    const auto size = [&](const MonsterRecord& kind, int strength) {
        return range_of([&](std::minstd_rand& random) { return rules.group(kind, strength, 1, random); });
    };
    CHECK(size(pack, 0) == std::pair(1, 3));
    CHECK(size(pack, 1) == std::pair(1, 3));
    CHECK(size(pack, 2) == std::pair(2, 5));
    CHECK(size(pack, 3) == std::pair(2, 9));
    CHECK(size(loner, 3) == std::pair(1, 1));
}

TEST_CASE("another group comes with the monster's chance, more often while the encounter is behind its strength") {
    const Encounters rules(false);
    const auto often = [&](const Kind& kind, int strength, int groups) {
        std::minstd_rand random(5);
        std::set<std::uint16_t> came;
        int times = 0;
        for (int i = 0; i < 1000; ++i) {
            if (const auto next = rules.companion(monster_of(kind), strength, groups, random)) {
                ++times;
                came.insert(*next);
            }
        }
        return std::pair(times, came);
    };
    CHECK(often({.companion_chance = 0, .companions = {4, 5}}, 3, 1).first == 0);
    CHECK(often({.companion_chance = 100, .companions = {4, 5}}, 0, 3) ==
          std::pair(1000, std::set<std::uint16_t>{4, 5}));
    CHECK(often({.companion_chance = 100, .companions = {4, 0}}, 0, 3).second == std::set<std::uint16_t>{4});
    CHECK(often({.companion_chance = 30, .companions = {0, 0}}, 8, 1).second == std::set<std::uint16_t>{0});
    const int behind = often({.companion_chance = 30, .companions = {4, 0}}, 3, 1).first;
    const int ahead = often({.companion_chance = 30, .companions = {4, 0}}, 1, 3).first;
    CHECK(behind > 430);
    CHECK(behind < 570);
    CHECK(ahead > 50);
    CHECK(ahead < 150);
}

namespace {

constexpr Vec3 start{500000.0F, 0.0F, 500000.0F};
constexpr float away = 36864.0F;
constexpr float cell = 1280.0F;

// Every place has table 1, which has monster 1 alone, and the water has monster 2. The cells are taken in the order of
// their numbers.
data::EncounterTable places_of_monster_1() {
    data::EncounterTable places;
    for (std::size_t i = 0; i < places.cell_order.size(); ++i) {
        places.cell_order[i] = static_cast<std::uint8_t>(i);
    }
    places.overworld.fill(1);
    places.levels = {{dungeon_kind, std::nullopt, 1}};
    places.tables.resize(2);
    for (auto& row : places.tables[1]) {
        row.fill(1);
    }
    for (auto& table : places.water_tables) {
        for (auto& row : table) {
            row.fill(2);
        }
    }
    return places;
}

// The creatures of the first encounter within `seconds`.
std::vector<level::Spawn> spawned_within(simulation::Simulation& simulation, double& now, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds / frame); ++i) {
        now += frame;
        simulation.update(frame, now, std::nullopt);
        if (auto spawns = simulation.take_spawns(); !spawns.empty()) {
            return spawns;
        }
    }
    return {};
}

// A trigger that runs its event when the flag is set.
formats::SceneTriggers::Trigger when(std::int16_t flag, std::string event, std::initializer_list<std::int32_t> given) {
    formats::SceneTriggers::Trigger trigger;
    trigger.event = std::move(event);
    trigger.active = true;
    trigger.state = flag;
    trigger.condition = formats::SceneTriggers::Condition::Rising;
    trigger.repeat = formats::SceneRepeat::Always;
    std::ranges::copy(given, trigger.arguments.begin());
    return trigger;
}

// An overworld of flat ground, with water wherever `wet` says, and a player who looks along z.
struct Open {
    data::EncounterTable places = places_of_monster_1();
    formats::RecordTable monsters;
    data::ActionTable actions;
    data::ItemTable items;
    simulation::WorldFlags flags;
    // Each event does one thing with the arguments of its trigger.
    formats::EventScripts scripts{
        {{"spawn", {}, {}, {{formats::EventScripts::SpawnCreatures, false, {0, 1, 2, 3, 4, 5, 6, 7, 8}, {}}}},
         {"spawn one", {}, {}, {{formats::EventScripts::SpawnCreature, false, {0, 1, 2, 3, 4, 5, 6, 7}, {}}}},
         {"spawner", {}, {}, {{formats::EventScripts::StartSpawner, false,
                               {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18}, {}}}},
         {"encounters", {}, {}, {{formats::EventScripts::SetEncounters, false, {0, 1, 2}, {}}}}}};
    simulation::SceneEvents events;
    data::Character character;
    simulation::Simulation simulation;
    double now = 0.0;

    explicit Open(const std::vector<Kind>& kinds, std::function<bool(const Vec3&)> wet = {},
                  const data::SegmentEncounters& timing = usual, simulation::SceneTables tables = {},
                  std::uint8_t segment = overworld)
        : monsters(monsters_of(kinds)), events(segment, std::move(tables), scripts, flags),
          simulation([](const Vec3&, const simulation::Obstacles&) { return 0.0F; }, std::move(wet), flags, &events) {
        actions.actions.resize(200);
        character.level = 5;
        character.hit_points = 10;
        simulation.set_combat_rules(rules::CombatRules(false), items);
        simulation.set_spawning({&places, &monsters, Encounters(false), segment, true, timing});
        simulation.pause_encounters(false);
        simulation.set_player({30, start, 0.0F, actions});
        simulation.player()->character = &character;
    }

    std::vector<level::Spawn> spawned_within(float seconds) { return ::spawned_within(simulation, now, seconds); }

    simulation::Actor& add(const level::Spawn& spawn) {
        level::Creature creature;
        creature.kind = spawn.monster;
        creature.position = spawn.position;
        creature.heading = spawn.angles.y;
        creature.number = spawn.number;
        const auto kind = MonsterRecord::parse(monsters.record(spawn.monster));
        const auto actor = simulation.add_creature(creature, kind, std::nullopt, actions);
        return simulation.actors()[*actor];
    }
};

} // namespace

TEST_CASE("a random encounter of the overworld stands ahead of the player, faces it and has it as its target") {
    Open world({{.group = {0, 0, 3}}});
    const auto spawns = world.spawned_within(61.0F);
    REQUIRE(spawns.size() >= 3);
    CHECK(spawns.size() <= 5);
    std::set<std::uint32_t> numbers;
    for (const auto& spawn : spawns) {
        CHECK(spawn.monster == 1);
        CHECK(std::abs(spawn.position.x - start.x) <= 2.0F * cell);
        CHECK(std::abs(spawn.position.z - start.z - away) <= 2.0F * cell);
        CHECK(spawn.position.y == 0.0F);
        CHECK(spawn.angles.y == 512.0F);
        CHECK(spawn.flags == level::Hides);
        CHECK(spawn.number >= level::first_spawned_creature);
        numbers.insert(spawn.number);
    }
    CHECK(numbers.size() == spawns.size());
    CHECK(spawns[0].position.x == start.x - 2.0F * cell);
    CHECK(spawns[1].position.x == start.x - cell);
    CHECK(world.add(spawns[0]).life.behaviour().has_target);

    const auto state = world.simulation.state();
    REQUIRE(state.spawned.size() == 1);
    CHECK(state.spawned[0].monster == 1);
    CHECK(state.spawned[0].number == spawns[0].number);
    CHECK(state.spawned[0].flags == level::Hides);
    CHECK(state.spawned[0].state.behaviour.has_target);
}

TEST_CASE("no encounter starts where the segment has them off, in a box that keeps them away, or without a table") {
    auto off = usual;
    off.on = false;
    Open nowhere({Kind{}}, {}, off);
    CHECK(nowhere.spawned_within(120.0F).empty());

    Open in_quiet_box({Kind{}});
    in_quiet_box.places.quiet_boxes = {{overworld, std::nullopt, {480.0F, -9.0F, 480.0F}, {500.0F, 9.0F, 500.0F}}};
    CHECK(in_quiet_box.spawned_within(120.0F).empty());

    Open before_empty_box({Kind{}});
    before_empty_box.places.empty_boxes = {
        {overworld, std::nullopt, {480.0F, -9.0F, 520.0F}, {500.0F, 9.0F, 530.0F}}};
    CHECK(before_empty_box.spawned_within(120.0F).empty());

    Open without_table({Kind{}});
    without_table.places.overworld.fill(0);
    CHECK(without_table.spawned_within(120.0F).empty());
}

TEST_CASE("a monster that hides in the ground comes up near the player, and one of the water is put in water") {
    Open world({{.flags = MonsterRecord::HidesUnderground}});
    const auto near = world.spawned_within(61.0F);
    REQUIRE_FALSE(near.empty());
    CHECK(std::abs(near[0].position.z - start.z - 10240.0F) <= 2.0F * cell);

    // Water from just before the spot on: the cells on the land are passed over.
    const float shore = start.z + away - 1.5F * cell;
    Open by_sea({Kind{}, {.group = {0, 0, 9}}}, [&](const Vec3& place) { return place.z > shore; });
    const auto swimmers = by_sea.spawned_within(61.0F);
    REQUIRE(swimmers.size() >= 9);
    for (const auto& swimmer : swimmers) {
        CHECK(swimmer.monster == 2);
        CHECK(swimmer.position.z > shore);
    }
}

TEST_CASE("a creature spawned in mid-play is taken away far from the player, unless its kind stays, and is saved") {
    Open world({{.group = {0, 0, 3}}, {.flags = MonsterRecord::Stays}});
    auto spawns = world.spawned_within(61.0F);
    REQUIRE(spawns.size() >= 3);
    spawns[1].position.z = start.z + 99000.0F;
    spawns[2].position.z = start.z + 99000.0F;
    spawns[2].monster = 2;
    world.add(spawns[0]);
    world.add(spawns[1]);
    world.add(spawns[2]);
    world.simulation.update(frame, world.now + frame, std::nullopt);
    const auto actors = world.simulation.actors();
    CHECK_FALSE(actors[0].life.gone());
    CHECK(actors[1].life.gone());
    CHECK_FALSE(actors[2].life.gone());

    auto state = world.simulation.state();
    REQUIRE(state.spawned.size() == 2);
    state.spawned[0].state.hit_points = 1;
    Open again({{.group = {0, 0, 3}}, {.flags = MonsterRecord::Stays}});
    again.simulation.resume(state);
    const auto back = again.simulation.take_spawns();
    REQUIRE(back.size() == 2);
    CHECK(back[0].number == spawns[0].number);
    CHECK(back[0].monster == 1);
    CHECK(back[1].monster == 2);
    CHECK(back[1].position.z > start.z + 98000.0F);
    // The numbers of those spawned from now on follow the ones that were saved.
    const auto later = again.spawned_within(61.0F);
    REQUIRE_FALSE(later.empty());
    CHECK(later[0].number > back[1].number);
    again.add(back[0]);
    CHECK(again.simulation.state().spawned[0].state.hit_points == 1);
}

namespace {

// The walled level with the player west of its wall, in a segment without terrain: see `walled_level`.
struct Indoors {
    formats::LevelBsp bsp = walled_level();
    formats::LevelNavigation waypoints;
    data::EncounterTable places = places_of_monster_1();
    formats::RecordTable monsters = monsters_of({{.group = {0, 0, 2}}});
    data::ActionTable actions;
    data::ItemTable items;
    simulation::WorldFlags flags;
    data::Character character;
    std::optional<simulation::Simulation> simulation;
    double now = 0.0;

    explicit Indoors(const std::vector<WaypointAt>& at) : waypoints(waypoints_at(at)) {
        actions.actions.resize(200);
        character.level = 5;
        character.hit_points = 10;
        simulation.emplace(bsp, waypoints, level::MovingDoors(), 1, flags, nullptr);
        simulation->set_combat_rules(rules::CombatRules(false), items);
        simulation->set_spawning({&places, &monsters, Encounters(false), dungeon_kind, false, usual});
        simulation->pause_encounters(false);
        simulation->set_player({30, {-3200.0F, 0.0F, 0.0F}, 0.0F, actions});
        simulation->player()->character = &character;
    }
};

} // namespace

TEST_CASE("a random encounter of a level stands at a waypoint that the player does not see, and faces the player") {
    // Four waypoints lead round the end of the wall in the player's sight, and two more go on behind the wall.
    const std::vector<WaypointAt> in_sight{
        {{-200, 64, 0}, {1}}, {{-200, 64, 300}, {0, 2}}, {{0, 64, 300}, {1, 3}}, {{200, 64, 300}, {2}}};
    auto with_two_behind = in_sight;
    with_two_behind[3].links.push_back(4);
    with_two_behind.push_back({{200, 64, 0}, {3, 5}});
    with_two_behind.push_back({{200, 64, -300}, {4}});

    Indoors world(with_two_behind);
    const auto spawns = spawned_within(*world.simulation, world.now, 61.0F);
    REQUIRE(spawns.size() >= 2);
    const bool is_at_last = spawns[0].position.z < -6000.0F;
    for (const auto& spawn : spawns) {
        CHECK(spawn.position.x > 160.0F);
        CHECK(std::abs(spawn.position.y) <= 1.0F);
        CHECK(spawn.angles.y == doctest::Approx(is_at_last ? 872.9F : 768.0F).epsilon(0.001));
    }
    // The first stands in the first cell of the square around the waypoint.
    CHECK(spawns[0].position.x == 3200.0F - 2.0F * cell);
    CHECK(spawns[0].position.z == (is_at_last ? -4800.0F : 0.0F) - 2.0F * cell);

    Indoors all_in_sight(in_sight);
    CHECK(spawned_within(*all_in_sight.simulation, all_in_sight.now, 120.0F).empty());
}

TEST_CASE("an event spawns the creatures that it asks for around its spot, while no random encounter starts") {
    const auto asks = [](std::int16_t flag, std::int32_t monster, std::int32_t spawn_flags, std::int32_t count) {
        return when(flag, "spawn", {monster, 520000, 0, 500000, -1, spawn_flags, 0, count, 0});
    };
    simulation::SceneTables tables;
    tables.triggers.triggers = {asks(1, 2, level::HidesUntilWoken | level::HidesIndoors, 3), asks(2, -1, 0, 0),
                                asks(3, 0, 0, 3)};
    Open world({Kind{}, Kind{}}, {}, usual, tables);
    world.simulation.pause_encounters(true);
    CHECK(world.spawned_within(60.0F).empty());

    world.flags.set(overworld, 1, 1);
    const auto named = world.spawned_within(1.0F);
    REQUIRE(named.size() == 3);
    for (const auto& spawn : named) {
        CHECK(spawn.monster == 2);
        CHECK(std::abs(spawn.position.x - 520000.0F) <= 2.0F * cell);
        CHECK(std::abs(spawn.position.z - 500000.0F) <= 2.0F * cell);
        // They look the other way than the player.
        CHECK(spawn.angles.y == 512.0F);
        CHECK(spawn.flags == (level::HidesIndoors | level::Hides));
    }

    world.flags.set(overworld, 2, 1);
    const auto drawn = world.spawned_within(1.0F);
    REQUIRE(!drawn.empty());
    CHECK(drawn[0].monster == 1);

    world.flags.set(overworld, 3, 1);
    CHECK(world.spawned_within(1.0F).empty());
}

TEST_CASE("the monster of an ambush is spawned at the prop of its trap, as high as the prop or 160 units above") {
    constexpr std::uint32_t tomb = 7;
    constexpr std::uint32_t crate = 8;
    constexpr std::uint32_t unknown = 9;
    simulation::SceneTables tables;
    for (const auto& [object, monster, flags] : {std::tuple<std::uint32_t, std::int16_t, std::uint8_t>{tomb, 2, 1},
                                                 {crate, 1, 0},
                                                 {unknown, 3, 0}}) {
        tables.traps.traps.push_back({.object = {object},
                                      .effects = 1,
                                      .armed = true,
                                      .harmless_chance = 100,
                                      .ambush_chance = 100,
                                      .ambush_monster = monster,
                                      .flags = flags});
    }
    Open world({Kind{}, Kind{}}, {}, usual, tables);
    world.simulation.pause_encounters(true);
    const auto place = start + Vec3{0.0F, 40.0F, 2000.0F};
    const model::Drawable drawable;
    const model::AnimationSet animations;
    for (const auto object : {tomb, crate, unknown}) {
        simulation::ModelledProp prop;
        prop.prop.object = object;
        prop.prop.position = place;
        prop.prop.angles.y = 300.0F;
        prop.model = {&drawable, &animations, std::nullopt};
        world.simulation.add_prop(prop, world.now);
    }

    REQUIRE(world.simulation.use(tomb, world.now));
    CHECK_FALSE(world.simulation.take_attempt());
    const auto raised = world.simulation.take_spawns();
    REQUIRE(raised.size() == 1);
    CHECK(raised[0].monster == 2);
    CHECK(raised[0].position == place + Vec3{0.0F, 160.0F, 0.0F});
    CHECK(raised[0].angles.y == 300.0F);
    CHECK(raised[0].flags == (level::KeepsPosition | level::Hides));
    CHECK_FALSE(world.simulation.use(tomb, world.now));

    REQUIRE(world.simulation.use(crate, world.now));
    const auto level_with_prop = world.simulation.take_spawns();
    REQUIRE(level_with_prop.size() == 1);
    CHECK(level_with_prop[0].position == place);
    // It has the player as its target, as a creature of an encounter has.
    CHECK(world.add(level_with_prop[0]).life.behaviour().has_target);

    // The table of monsters has two.
    REQUIRE(world.simulation.use(unknown, world.now));
    CHECK(world.simulation.take_spawns().empty());
}

TEST_CASE("an event turns the random encounters of its segment on and off, and gives its places another table") {
    simulation::SceneTables tables;
    tables.triggers.triggers = {when(1, "encounters", {1, -1, -1}), when(2, "encounters", {-1, 2, -1}),
                                when(3, "encounters", {0, -1, -1})};
    auto off = usual;
    off.on = false;
    Open world({Kind{}, Kind{}}, {}, off, tables, dungeon_kind);
    world.places.tables.resize(3);
    for (auto& row : world.places.tables[2]) {
        row.fill(2);
    }
    CHECK(world.spawned_within(120.0F).empty());

    world.flags.set(dungeon_kind, 1, 1);
    const auto first = world.spawned_within(120.0F);
    REQUIRE(!first.empty());
    CHECK(first[0].monster == 1);

    world.flags.set(dungeon_kind, 2, 1);
    const auto new_table_spawns = world.spawned_within(300.0F);
    REQUIRE(!new_table_spawns.empty());
    CHECK(new_table_spawns[0].monster == 2);

    world.flags.set(dungeon_kind, 3, 1);
    CHECK(world.spawned_within(300.0F).empty());
}

TEST_CASE("an event spawns one creature exactly at its spot, or only where there is room for it") {
    constexpr std::int32_t exactly = simulation::SceneEvents::NewCreature::forced_position;
    const auto asks = [](std::int16_t flag, std::int32_t monster, std::int32_t x, std::int32_t radius,
                         std::int32_t spawn_flags) {
        return when(flag, "spawn one", {monster, x, 70, 500000, -1, 256, radius, spawn_flags});
    };
    simulation::SceneTables tables;
    tables.triggers.triggers = {asks(1, 2, 520000, 500, exactly | level::HidesUntilWoken),
                                asks(2, 1, 520000, 500, level::HidesUntilWoken | level::HidesIndoors),
                                asks(3, 1, 521000, 500, level::HidesUntilWoken | level::HidesIndoors),
                                asks(4, 1, 521000, 800, 0),
                                asks(5, 1, 530000, 500, level::KeepsPosition),
                                asks(6, 3, 540000, 500, 0)};
    Open world({Kind{}, Kind{}}, {}, usual, tables);
    world.places.empty_boxes = {{overworld, std::nullopt, {516.0F, -9.0F, 487.0F}, {519.0F, 9.0F, 490.0F}}};
    world.simulation.pause_encounters(true);
    const auto spawned_by = [&](std::int32_t flag) {
        world.flags.set(overworld, flag, 1);
        return world.spawned_within(0.1F);
    };

    const auto exact = spawned_by(1);
    REQUIRE(exact.size() == 1);
    CHECK(exact[0].monster == 2);
    CHECK(exact[0].position == Vec3{520000.0F, 0.0F, 500000.0F});
    CHECK(exact[0].angles.y == 256.0F);
    CHECK(exact[0].flags == (level::Hides | level::KeepsPosition));
    world.add(exact[0]);

    CHECK(spawned_by(2).empty());
    CHECK(spawned_by(4).empty());
    const auto beside_target = spawned_by(3);
    REQUIRE(beside_target.size() == 1);
    CHECK(beside_target[0].flags == (level::HidesIndoors | level::Hides));
    // In a box that keeps the encounters out, and of a kind that the table does not have.
    CHECK(spawned_by(5).empty());
    CHECK(spawned_by(6).empty());
}

namespace {

// What a spawner's trigger says, for one that has its spot at (520000, 500000) and waits while anybody is in area 1,
// 10,000 units around (560000, 500000).
struct SpawnerSettings {
    std::int32_t effect = -1;
    std::int32_t delay = 0;
    std::int32_t pause = 0;
    std::int32_t flag = 0;
    std::int32_t limit = 0;
    bool counts = false;
    std::int32_t prop = 0;
};

// Flag 1 starts the spawner.
simulation::SceneTables with_spawner(const SpawnerSettings& of) {
    constexpr auto forced_position = simulation::SceneEvents::NewCreature::forced_position;
    simulation::SceneTables tables;
    tables.triggers.triggers = {when(1, "spawner", {1, 1, 520000, 0, 500000, -1, 256, 500, forced_position, 0,
                                                    of.effect, 54, of.prop, 200, of.delay, of.pause, of.flag, of.limit,
                                                    of.counts ? 1 : 0})};
    formats::SceneBounds::Area area;
    area.level = formats::SceneBounds::terrain;
    area.min = {550000, -5000, 490000};
    area.max = {570000, 5000, 510000};
    tables.bounds.areas = {area};
    return tables;
}

struct WithASpawner : Open {
    explicit WithASpawner(const SpawnerSettings& of, const std::vector<Kind>& kinds = {Kind{}})
        : Open(kinds, {}, usual, with_spawner(of)) {
        simulation.pause_encounters(true);
    }
    void start_spawner() { flags.set(overworld, 1, 1); }
    // How many creatures it spawns within `seconds`, each of which dies at once unless they stay.
    int spawned_in(float seconds, bool keeps_spawns = false) {
        int count = 0;
        const double end = now + double{seconds};
        while (now < end) {
            for (const auto& spawn : spawned_within(1.5F * frame)) {
                auto& actor = add(spawn);
                if (!keeps_spawns) {
                    actor.life.die();
                }
                ++count;
            }
        }
        return count;
    }
};

} // namespace

TEST_CASE("the creatures of a spawner that counts come one after the other, and its flag is set once all are dead") {
    WithASpawner world({.delay = 1000, .pause = 2000, .flag = 5, .limit = 3, .counts = true});
    CHECK(world.spawned_within(5.0F).empty());
    world.start_spawner();
    CHECK(world.spawned_within(0.9F).empty());
    for (int i = 0; i < 3; ++i) {
        const auto spawns = world.spawned_within(i == 0 ? 0.3F : 3.2F);
        REQUIRE(spawns.size() == 1);
        CHECK(spawns[0].position == Vec3{520000.0F, 0.0F, 500000.0F});
        world.add(spawns[0]);
        CHECK(world.spawned_within(2.8F).empty());
    }
    CHECK(world.spawned_within(10.0F).empty());
    const auto actors = world.simulation.actors();
    REQUIRE(actors.size() == 3);
    actors[0].life.die();
    actors[2].life.die();
    CHECK(world.spawned_within(10.0F).empty());
    CHECK(world.flags.get(overworld, 5) == 0);
    CHECK(world.events.spawners().size() == 1);
    actors[1].life.die();
    CHECK(world.spawned_within(0.1F).empty());
    CHECK(world.flags.get(overworld, 5) == 1);
    CHECK(world.events.spawners().empty());
}

TEST_CASE("a spawner waits while anybody is in its area, and shows its effect before each creature") {
    constexpr std::int32_t effect = 40;
    WithASpawner world({.effect = effect, .delay = 1000, .flag = 5, .limit = 2, .counts = true});
    level::Creature creature;
    creature.position = {560000.0F, 0.0F, 500000.0F};
    creature.number = 7;
    const auto added = world.simulation.add_creature(creature, monster_of(Kind{}), std::nullopt, world.actions);
    REQUIRE(added);
    world.start_spawner();
    CHECK(world.spawned_within(5.0F).empty());
    CHECK(world.simulation.effect_launches().empty());
    world.simulation.actors()[*added].life.die();

    bool shown = false;
    for (int i = 0; i < 3 && !shown; ++i) {
        CHECK(world.spawned_within(1.5F * frame).empty());
        shown = !world.simulation.effect_launches().empty();
    }
    REQUIRE(shown);
    const auto& effect_shown = world.simulation.effect_launches()[0];
    CHECK(effect_shown.kind == effect);
    CHECK(effect_shown.from == Vec3{520000.0F, 0.0F, 500000.0F});
    CHECK(effect_shown.to == Vec3{520000.0F, 200.0F, 500000.0F});
    const auto heard = world.simulation.take_sounds();
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].number == 54);
    CHECK(heard[0].from == effect_shown.to);
    CHECK(world.spawned_within(1.1F).size() == 1);
}

TEST_CASE("a spawner that does not count runs while its flag is set, and has no more alive than its limit") {
    WithASpawner world({.pause = 1000, .flag = 5, .limit = 2});
    world.start_spawner();
    CHECK(world.spawned_in(3.0F) == 0);
    CHECK(world.events.spawners().empty());

    world.flags.set(overworld, 1, 0);
    world.spawned_within(0.1F);
    world.flags.set(overworld, 5, 1);
    world.start_spawner();
    CHECK(world.spawned_in(5.5F) >= 5);
    CHECK(world.spawned_in(10.0F, true) == 2);
    world.simulation.actors().back().life.die();
    CHECK(world.spawned_in(10.0F, true) == 1);
    world.simulation.actors().back().life.die();
    world.flags.set(overworld, 5, 0);
    CHECK(world.spawned_in(5.0F) == 0);
    CHECK(world.events.spawners().empty());
}

TEST_CASE("a spawner without a flag spawns the largest group of its monster, then a kind that comes along with it") {
    WithASpawner world({.pause = 100}, {{.group = {2, 3, 1}, .companion_chance = 100, .companions = {2, 2}},
                                        {.group = {0, 0, 4}}});
    world.start_spawner();
    std::vector<std::uint16_t> kinds;
    for (int i = 0; i < 20; ++i) {
        for (const auto& spawn : world.spawned_within(0.5F)) {
            kinds.push_back(spawn.monster);
        }
    }
    CHECK(kinds == std::vector<std::uint16_t>{1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2});
    CHECK(world.events.spawners().empty());
}

TEST_CASE("a spawner goes on in a saved game with the creatures that it has spawned") {
    const SpawnerSettings settings{.pause = 1000, .flag = 5, .limit = 2, .counts = true};
    WithASpawner world(settings);
    world.start_spawner();
    const auto first = world.spawned_within(1.0F);
    REQUIRE(first.size() == 1);
    world.add(first[0]);
    const auto segment_state = world.events.state();
    REQUIRE(segment_state.spawners.size() == 1);
    CHECK(segment_state.spawners[0].living == std::vector{first[0].number});
    const auto level_state = world.simulation.state();

    WithASpawner again(settings);
    simulation::SceneEvents resumed(overworld, with_spawner(settings), again.scripts, again.flags, &segment_state);
    CHECK(resumed.state().spawners == segment_state.spawners);
    std::swap(again.events, resumed);
    again.simulation.resume(level_state);
    const auto back = again.simulation.take_spawns();
    REQUIRE(back.size() == 1);
    again.add(back[0]).life.die();
    const auto second = again.spawned_within(2.0F);
    REQUIRE(second.size() == 1);
    CHECK(again.flags.get(overworld, 5) == 0);
    again.add(second[0]).life.die();
    CHECK(again.spawned_within(2.0F).empty());
    CHECK(again.flags.get(overworld, 5) == 1);
}

TEST_CASE("the time to the next random encounter goes on from one scene to the next") {
    simulation::Simulation::EncounterClock clock;
    Open quiet({Kind{}});
    quiet.places.quiet_boxes = {{overworld, std::nullopt, {480.0F, -9.0F, 480.0F}, {500.0F, 9.0F, 500.0F}}};
    quiet.simulation.set_encounter_clock(clock);
    CHECK(quiet.spawned_within(60.0F).empty());
    // After 56 seconds without one the next check starts an encounter for certain, and a check comes every 5 seconds.
    Open next({Kind{}});
    next.simulation.set_encounter_clock(clock);
    CHECK_FALSE(next.spawned_within(5.1F).empty());
}

TEST_CASE("no random encounter starts while a character talks with the player") {
    constexpr std::uint8_t talk = 0x48;
    constexpr std::uint8_t delay = 0x21;
    constexpr std::uint8_t end = formats::npc_opcode_end;
    Open world({Kind{}});
    level::Creature creature;
    creature.position = start + Vec3{0.0F, 0.0F, 1000.0F};
    creature.number = 7;
    // The character talks for 200 seconds from when the player is there.
    std::vector<formats::NpcInstruction> script{{0, 10, talk, {{formats::NpcOperand::Kind::Word, 1, 0, {}}}},
                                                {10, 10, delay, {{formats::NpcOperand::Kind::Word, 200000, 0, {}}}},
                                                {20, 10, talk, {{formats::NpcOperand::Kind::Word, 0, 0, {}}}},
                                                {30, 10, end, {}}};
    const auto added =
        world.simulation.add_creature(creature, monster_of(Kind{}), simulation::NpcScript(script, 0, 0), world.actions);
    REQUIRE(added);
    CHECK(world.spawned_within(190.0F).empty());
    CHECK(world.simulation.actors()[*added].life.script()->talks());
    CHECK(!world.spawned_within(120.0F).empty());
}

TEST_CASE("the time to a random encounter stands still while they are paused, and not while the creatures are held") {
    Open world({Kind{}});
    simulation::Simulation::EncounterClock clock{.wait = 10.0F, .rest = 0.0F, .since_rest = 100.0F, .walked = 0.0F};
    world.simulation.set_encounter_clock(clock);
    CHECK(world.spawned_within(5.0F).empty());
    const auto before = clock;
    world.simulation.pause_encounters(true);
    CHECK(world.spawned_within(100.0F).empty());
    CHECK(clock.wait == before.wait);
    CHECK(clock.since_rest == before.since_rest);
    world.simulation.pause_encounters(false);
    world.simulation.hold_creatures(true);
    CHECK(world.spawned_within(4.0F).empty());
    CHECK(!world.spawned_within(2.0F).empty());
}

TEST_CASE("the encounters go by other tables once they are given") {
    Open world({{.group = {0, 0, 1}}, {.group = {0, 0, 1}}, {.group = {0, 0, 1}}});
    auto others = world.places;
    for (auto& row : others.tables[1]) {
        row.fill(3);
    }
    world.simulation.set_encounter_rules(Encounters(true));
    auto spawns = world.spawned_within(61.0F);
    REQUIRE(!spawns.empty());
    CHECK(spawns.front().monster == 1);
    world.simulation.set_encounter_rules(Encounters(false), &others);
    spawns = world.spawned_within(600.0F);
    REQUIRE(!spawns.empty());
    CHECK(spawns.front().monster == 3);
}

TEST_CASE("an encounter makes each of its creatures stronger by tenths below its strength plus one, and a saved game "
          "keeps them") {
    std::optional<Open> world;
    std::vector<level::Spawn> spawns;
    std::vector<int> stronger;
    const auto all_drew_0 = [&] { return std::ranges::count(stronger, 0) == std::ssize(stronger); };
    // About one encounter in a hundred draws 0 for all of its creatures.
    for (int i = 0; i < 20 && all_drew_0(); ++i) {
        // A hard encounter has a strength of 1 at the least, and the monster a strike of 0.
        world.emplace(std::vector<Kind>{{.group = {0, 0, 5}}});
        world->simulation.set_encounter_rules(Encounters(false, 1, 2));
        spawns = world->spawned_within(61.0F);
        REQUIRE(spawns.size() >= 5);
        stronger.clear();
        for (const auto& spawn : spawns) {
            stronger.push_back(world->add(spawn).fighter().strike);
            CHECK(stronger.back() >= 0);
            CHECK(stronger.back() <= 3);
        }
    }
    CHECK_FALSE(all_drew_0());

    const auto state = world->simulation.state();
    REQUIRE(state.spawned.size() == spawns.size());
    Open again({{.group = {0, 0, 5}}});
    again.simulation.resume(state);
    const auto back = again.simulation.take_spawns();
    REQUIRE(back.size() == spawns.size());
    for (std::size_t i = 0; i < back.size(); ++i) {
        CHECK(state.spawned[i].stronger == stronger[i]);
        CHECK(again.add(back[i]).fighter().strike == stronger[i]);
    }
}
