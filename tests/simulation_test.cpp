#include "character_rules_data.h"
#include "script_builder.h"
#include "treasure_data.h"
#include "walled_level.h"

#include "engine/level/floor.h"
#include "engine/model/world_transform.h"
#include "engine/rules/inventory.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/prop_animation.h"
#include "engine/simulation/simulation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using formats::EventScripts;
using formats::PropRecord;
using formats::Vec3;
using model::Playback;
using simulation::Notice;
namespace action = level::creature_action;
namespace animation = simulation::prop_animation;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float frame = 1.0F / 30.0F;
constexpr std::int32_t segment = 5;
constexpr std::uint32_t this_level = 2;
// Instructions of a script.
constexpr std::uint8_t sets_greeting_range = 0x3D;
constexpr std::uint8_t experience_opcode = 0x43;
constexpr std::uint8_t plays_animation = 0x5E;

// A wall of two triangles that stands on the ground, 1000 wide and 1000 high, bound to one bone.
model::Drawable wall() {
    model::Drawable drawable;
    drawable.models.push_back({"wall", {{"bone", std::nullopt, {}, model::identity}}});
    model::Mesh mesh;
    mesh.name = "wall";
    mesh.bones = {0};
    for (const auto& place : std::initializer_list<Vec3>{{0, 0, 0}, {1000, 0, 0}, {1000, 0, 1000}, {0, 0, 1000}}) {
        mesh.vertices.push_back({place, {}, {}});
    }
    mesh.indices = {0, 1, 2, 0, 2, 3};
    drawable.meshes.push_back(std::move(mesh));
    return drawable;
}

// Lies level, 1,000 units out to each side.
model::Drawable platform() {
    auto drawable = wall();
    auto& vertices = drawable.meshes.front().vertices;
    vertices.clear();
    for (const auto& place :
         std::initializer_list<Vec3>{{-1000, -1000, 0}, {1000, -1000, 0}, {1000, 1000, 0}, {-1000, 1000, 0}}) {
        vertices.push_back({place, {}, {}});
    }
    return drawable;
}

// A one-second animation that moves the bone along x through `places`.
model::Animation slide(const std::vector<float>& places) {
    model::Animation made;
    made.duration = 1.0F;
    formats::Gr2Scene::Curve position;
    position.degree = 1;
    for (const float place : places) {
        position.knots.push_back(static_cast<float>(position.knots.size()) / static_cast<float>(places.size() - 1));
        position.control_points.insert(position.control_points.end(), {place, 0.0F, 0.0F});
    }
    made.tracks.push_back(formats::Gr2Scene::TransformTrack{"bone", std::move(position), {}, {}});
    return made;
}

model::AnimationSet sliding(std::initializer_list<std::uint8_t> numbers) {
    model::AnimationSet set;
    for (const auto number : numbers) {
        set.animations[number] = number == animation::turning_on    ? slide({0, 3000})
                                 : number == animation::on          ? slide({3000, 3000})
                                 : number == animation::turning_off ? slide({3000, 0})
                                                                    : slide({0, 0});
    }
    set.first = animation::off;
    return set;
}

data::ActionTable table_of_actions() {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    data::ActionTable table;
    table.actions.resize(100);
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::walk].plays = {{PlaybackMode::Loop, 1, 1, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::run].plays = {{PlaybackMode::Loop, 2, 2, std::nullopt, 0.5F, 0.0F}};
    table.actions[action::combat_walk].plays = {{PlaybackMode::Loop, 40, 41, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::get_up].plays = {{PlaybackMode::Once, 78, 78, std::nullopt, 0.0F, 0.0F}};
    return table;
}

level::Creature creature_at(float x, float z, std::uint32_t object) {
    level::Creature creature;
    creature.position = {x * units, level::plane_rest_distance * units, z * units};
    creature.number = 100 + object;
    creature.object = object;
    return creature;
}

formats::MonsterRecord monster() {
    formats::MonsterRecord kind;
    kind.speed = 64;
    return kind;
}

model::AnimationSet lasting_second(std::initializer_list<std::uint8_t> numbers) {
    model::AnimationSet set;
    for (const auto number : numbers) {
        set.animations[number].duration = 1.0F;
    }
    return set;
}

std::uint8_t played_by(const model::Playback* playback) {
    REQUIRE(playback != nullptr);
    const auto* base = playback->find(Playback::Role::Base);
    REQUIRE(base != nullptr);
    return base->number;
}

struct World {
    formats::LevelBsp bsp = walled_level();
    formats::LevelNavigation waypoints = round_wall();
    simulation::SceneTables tables;
    EventScripts scripts;
    simulation::WorldFlags flags;
    std::optional<simulation::SceneEvents> events;
    data::ActionTable actions = table_of_actions();
    model::Drawable drawable = wall();
    model::AnimationSet animations = sliding({animation::off, animation::turning_on, animation::on});
    std::optional<simulation::Simulation> simulation;
    std::optional<simulation::Target> player;
    double now = 0.0;

    World() {
        scripts.events.push_back({"wake", {}, {}, {{EventScripts::WakeCreatures, false, {0, 1, 2, 3}, std::nullopt}}});
    }
    World(const World&) = delete;

    void waking(std::int16_t state, std::int32_t creature) {
        formats::SceneTriggers::Trigger trigger;
        trigger.event = "wake";
        trigger.active = true;
        trigger.state = state;
        trigger.arguments[0] = creature;
        tables.triggers.triggers.push_back(trigger);
    }
    // Runs one instruction with these arguments when the flag changes.
    void on_change(std::int16_t state, EventScripts::Opcode opcode, const std::vector<std::int32_t>& arguments) {
        EventScripts::Instruction instruction{opcode, false, {}, std::nullopt};
        formats::SceneTriggers::Trigger trigger;
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            instruction.arguments.push_back(static_cast<std::uint16_t>(i));
            trigger.arguments[i] = arguments[i];
        }
        trigger.event = std::to_string(scripts.events.size());
        trigger.active = true;
        trigger.state = state;
        scripts.events.push_back({trigger.event, {}, {}, {instruction}});
        tables.triggers.triggers.push_back(trigger);
    }
    void add_switch(std::uint32_t object, std::int16_t state, std::uint8_t prop_flags) {
        formats::SceneSwitches::Switch made;
        made.object = {this_level * 100000 + object};
        made.target = state;
        made.enabled = true;
        made.flags = prop_flags;
        tables.switches.switches.push_back(made);
    }
    void add_trap(std::uint32_t object, std::int16_t state) {
        formats::SceneTraps::Trap trap;
        trap.object = {this_level * 100000 + object};
        trap.state = state;
        trap.armed = true;
        tables.traps.traps.push_back(trap);
    }
    void start(level::MovingDoors doors = {}) {
        events.emplace(segment, tables, scripts, flags);
        simulation.emplace(bsp, waypoints, std::move(doors), this_level, flags, &*events);
    }
    simulation::Actor& add(const level::Creature& creature, std::optional<ScriptBuilder> script = std::nullopt,
                           std::uint32_t speed = 64) {
        auto kind = monster();
        kind.speed = speed;
        const auto added = simulation->add_creature(
            creature, kind, script ? std::optional(simulation::NpcScript(script->code, 0, 0)) : std::nullopt, actions);
        REQUIRE(added);
        return simulation->actors()[*added];
    }
    simulation::ModelledProp prop(std::uint32_t object, std::uint32_t prop_flags = 0) const {
        simulation::ModelledProp made;
        made.prop.object = object;
        made.kind.flags = prop_flags;
        made.model = {&drawable, &animations, std::nullopt};
        return made;
    }
    void live(float seconds, float at_once = frame) {
        for (float left = seconds; left > at_once / 2; left -= at_once) {
            now += double{at_once};
            simulation->update(at_once, now, player);
        }
    }
};

// The x where the only wall among the obstacles begins, for a creature that walks along z = 0.
std::optional<float> wall_begins(simulation::Obstacles& obstacles) {
    for (float x = -1000.0F; x < 6000.0F; x += 100.0F) {
        if (!obstacles.around(1, {50.0F, 1600.0F}, {x, 0, 0}, 100.0F, 0.0F).empty()) {
            return x;
        }
    }
    return std::nullopt;
}

} // namespace

TEST_CASE("the simulation has the creatures that act, and the others stand in no way or in the way") {
    World world;
    world.start();
    auto dead = creature_at(-200, 0, 1);
    dead.dead = true;
    auto hiding = creature_at(-1000, 0, 3);
    hiding.hides = true;
    hiding.dormant = true;
    // Its kind is not drawn, and it acts as any other creature.
    auto unseen = creature_at(-2500, 0, 2);
    unseen.unseen = true;
    auto& simulation = *world.simulation;
    CHECK(!simulation.add_creature(dead, monster(), std::nullopt, world.actions));
    CHECK(simulation.add_creature(hiding, monster(), std::nullopt, world.actions) == 0);
    CHECK(simulation.add_creature(creature_at(-1500, 0, 4), monster(), std::nullopt, world.actions) == 1);
    CHECK(simulation.add_creature(unseen, monster(), std::nullopt, world.actions) == 2);
    REQUIRE(simulation.actors().size() == 3);

    const auto is_blocked_at = [&](float x) {
        return !simulation.obstacles().around(1, {50.0F, 1600.0F}, creature_at(x, 0, 0).position, 100.0F, 0.0F).empty();
    };
    CHECK(!is_blocked_at(-200));
    CHECK(!is_blocked_at(-1000));
    CHECK(is_blocked_at(-1500));
    CHECK(is_blocked_at(-2500));

    SUBCASE("one that comes out of the ground is in the way from then on") {
        CHECK(!simulation.actors()[0].is_seen());
        simulation.actors()[0].life.wake();
        world.live(5.0F);
        const auto& risen = simulation.actors()[0];
        CHECK(risen.is_seen());
        CHECK(risen.moved);
        CHECK(!simulation.obstacles().around(1, {50.0F, 1600.0F}, risen.creature.position, 100.0F, 0.0F).empty());
    }
}

TEST_CASE("the animations of a creature are those of all that it may do") {
    World world;
    world.start();
    CHECK(world.add(creature_at(-2000, 0, 1)).animations() == std::set<std::uint8_t>{0, 1, 2, 9, 40, 41});
    auto lies = creature_at(-1000, 0, 2);
    lies.action = action::get_up;
    CHECK(world.add(lies).animations().contains(78));
    const auto script = ScriptBuilder().then(plays_animation, {78});
    CHECK(world.add(creature_at(-1000, 100, 3), script).animations().contains(78));
}

TEST_CASE("a creature plays what it does, once its model is there") {
    World world;
    world.start();
    const auto set = lasting_second({0, 1, 2, 78});

    SUBCASE("nothing while it stands") {
        auto& actor = world.add(creature_at(-2000, 0, 1), std::nullopt, 0);
        CHECK(actor.playing() == nullptr);
        actor.start(set, 300.0F, world.now);
        world.live(1.0F);
        CHECK(actor.playing() == nullptr);
        CHECK(!actor.moved);
    }
    SUBCASE("the action it is placed with, already eased in") {
        auto runs = creature_at(-2000, 0, 1);
        runs.action = action::run;
        auto& actor = world.add(runs, std::nullopt, 0);
        actor.start(set, 300.0F, 5.0);
        CHECK(played_by(actor.playing()) == 2);
        CHECK(actor.playing()->find(Playback::Role::Base)->eased(5.0) == 1.0F);
    }
    SUBCASE("what its script says, and then it stands") {
        auto& actor = world.add(creature_at(-2000, 0, 1), ScriptBuilder().then(plays_animation, {78}), 0);
        actor.start(set, 300.0F, world.now);
        world.live(0.5F);
        CHECK(played_by(actor.playing()) == 78);
        world.live(1.0F);
        CHECK(played_by(actor.playing()) == 0);
    }
    SUBCASE("its death, with which it lets go of what it holds over its body") {
        using PlaybackMode = data::ActionTable::PlaybackMode;
        constexpr std::size_t block = 30;
        world.actions.actions[block].plays = {{PlaybackMode::OverlayLoop, 25, 25, std::nullopt, 0.0F, 0.0F}};
        world.actions.actions[action::die].plays = {{PlaybackMode::Once, 50, 50, std::uint8_t{55}, 0.0F, 0.0F}};
        const auto held = lasting_second({0, 25, 50, 55});
        auto& actor = world.add(creature_at(-2000, 0, 1), ScriptBuilder().then(plays_animation, {block}), 0);
        actor.start(held, 300.0F, world.now);
        world.live(0.5F);
        REQUIRE(actor.playing()->find(Playback::Role::OverlayLoop) != nullptr);
        actor.life.die();
        world.live(0.5F);
        CHECK(actor.playing()->find(Playback::Role::OverlayLoop) == nullptr);
        CHECK(actor.playing()->find(Playback::Role::Leaving) == nullptr);
        CHECK(played_by(actor.playing()) == 50);
    }
    SUBCASE("the pose of each hold, and its death even while it is frozen") {
        using PlaybackMode = data::ActionTable::PlaybackMode;
        world.actions.actions.resize(rules::action::asleep + 1);
        world.actions.actions[rules::action::paralysed].plays = {
            {PlaybackMode::Loop, 230, 230, std::nullopt, 0.0F, 0.0F}};
        world.actions.actions[rules::action::asleep].plays = {{PlaybackMode::Loop, 54, 54, std::nullopt, 0.0F, 0.0F}};
        world.actions.actions[action::die].plays = {{PlaybackMode::Once, 50, 50, std::uint8_t{55}, 0.0F, 0.0F}};
        const auto poses = lasting_second({0, 50, 54, 55, 230});
        auto& actor = world.add(creature_at(-2000, 0, 1), std::nullopt, 0);
        actor.start(poses, 300.0F, world.now);
        auto& on = actor.life.status_effects;
        on.rooted = 5.0F;
        on.hold_action = rules::action::paralysed;
        world.live(0.5F);
        CHECK(played_by(actor.playing()) == 230);
        on.rooted = 3600.0F;
        on.hold_action = rules::action::asleep;
        world.live(0.5F);
        CHECK(played_by(actor.playing()) == 54);
        on.conditions[static_cast<std::size_t>(data::Condition::Frozen)] = 5.0F;
        world.live(0.5F);
        actor.life.die();
        world.live(1.5F);
        CHECK(played_by(actor.playing()) == 55);
    }
    SUBCASE("getting up, which wakes it once that is done") {
        auto lies = creature_at(-2000, 0, 1);
        lies.dormant = true;
        // It gets up when somebody is within 4 cells.
        ScriptBuilder script;
        script.then(0x21, {500}).then(0x2C, {0, 4}).when(ScriptBuilder::call(0x16), 1, -1).go_to(0);
        script.then(plays_animation, {78});
        auto& actor = world.add(lies, script);
        actor.start(set, 300.0F, world.now);
        world.live(2.0F);
        CHECK(actor.playing() == nullptr);
        world.player = simulation::target_at(creature_at(-2000, 100, 0).position);
        SUBCASE("in short frames") {
            world.live(1.0F);
            CHECK(played_by(actor.playing()) == 78);
            CHECK(actor.life.behaviour().mode == simulation::Behaviour::dormant);
            world.live(1.0F);
        }
        SUBCASE("in a long one") { world.live(3.0F, 3.0F); }
        CHECK(actor.life.behaviour().mode != simulation::Behaviour::dormant);
    }
}

TEST_CASE("an NPC's script finds another creature of its level") {
    World world;
    world.start();
    auto captain = creature_at(-1900, 0, 2);
    captain.kind = 416;
    world.add(captain);
    constexpr std::uint8_t finds_target = 0x2C;
    auto& actor = world.add(creature_at(-2000, 0, 1), ScriptBuilder().then(finds_target, {416, 4}));
    world.live(0.1F);
    CHECK(actor.life.behaviour().target == captain.number);
    // The creature neither keeps away from a player character for that nor takes one for its target.
    world.player = simulation::target_at(creature_at(-2000, 100, 0).position);
    world.live(1.0F);
    CHECK(!actor.life.behaviour().has_target);
}

TEST_CASE("a creature whose body type has no combat walk walks up to its target, and stands there as in a fight") {
    const auto played_on_way = [](const model::AnimationSet& set) {
        World world;
        world.start();
        auto sleeps = creature_at(-2000, 0, 1);
        sleeps.dormant = true;
        auto& actor = world.add(sleeps);
        actor.start(set, 300.0F, world.now);
        world.player = simulation::target_at(creature_at(-2000, 200, 0).position);
        actor.life.wake();
        std::set<std::uint8_t> played;
        for (int i = 0; i < 180; ++i) {
            world.live(frame);
            if (actor.playing() != nullptr) {
                played.insert(played_by(actor.playing()));
            }
        }
        CHECK(actor.life.fights());
        CHECK(played_by(actor.playing()) == 9);
        return played;
    };
    CHECK(played_on_way(lasting_second({0, 1, 9})) == std::set<std::uint8_t>{1, 9});
    CHECK(played_on_way(lasting_second({0, 1, 9, 40})) == std::set<std::uint8_t>{40, 9});
}

TEST_CASE("a creature of the Steam release stops 64 units farther from whom it attacks") {
    const auto stops_at = [](bool steam_version) {
        World world;
        world.start();
        const data::ItemTable no_items;
        world.simulation->set_combat_rules(rules::CombatRules(steam_version), no_items);
        world.player = simulation::target_at(creature_at(-2000, 200, 0).position);
        auto made = creature_at(-2000, 200, 1);
        made.position.z -= 1700.0F;
        made.reach = 1536.0F;
        constexpr std::uint32_t slow = 2;
        const auto& actor = world.add(made, std::nullopt, slow);
        world.live(5.0F);
        REQUIRE(actor.life.fights());
        return world.player->feet.z - actor.life.position().z;
    };
    const float in_collectors = stops_at(false);
    CHECK(in_collectors == doctest::Approx(1536.0F).epsilon(0.005));
    CHECK(stops_at(true) - in_collectors == doctest::Approx(64.0F).epsilon(0.1));
}

TEST_CASE("the attacks of a creature cost the player hit points and stagger it, and the last of them kills it") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t result = 10;
    World world;
    world.actions.actions.resize(action::stagger_heavy + 1);
    for (const std::size_t number : {std::size_t{result}, action::stagger_heavy, action::die}) {
        const auto animation = static_cast<std::uint8_t>(number);
        world.actions.actions[number].plays = {{PlaybackMode::Once, animation, animation, std::nullopt, 0.0F, 0.0F}};
    }
    world.start();
    const data::ItemTable no_items;
    world.simulation->set_combat_rules(rules::CombatRules(false), no_items);
    const auto animations = lasting_second({0, 1, 9, result, 12, 139});
    world.simulation->set_player({30, creature_at(-2000, 200, 0).position, 0.0F, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);

    auto kind = monster();
    kind.attack = 100;
    kind.chances.strike = 100;
    kind.delay = 500;
    data::ItemRecord club;
    club.damage = {0, 0, 30};
    auto made = creature_at(-2000, 0, 1);
    made.reach = 1536.0F;
    const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions, &club);
    REQUIRE(added);
    auto& actor = world.simulation->actors()[*added];
    CHECK(actor.animations().contains(result));
    actor.start(animations, 300.0F, world.now);

    // A player without a character is attacked, and loses nothing.
    world.live(5.0F);
    CHECK(!player.dead());

    data::Character character;
    character.hit_points = 120;
    player.character = &character;
    std::vector<double> struck;
    int choice_frames = 0;
    std::set<std::uint8_t> played;
    const auto place = player.movement.feet();
    while (!player.dead()) {
        const auto before = character.hit_points;
        world.live(frame);
        REQUIRE(world.now < 30.0);
        choice_frames += world.simulation->fighting().is_player_targeted ? 1 : 0;
        const auto blood = world.simulation->effect_launches();
        REQUIRE(blood.size() == (character.hit_points != before ? 1 : 0));
        if (character.hit_points != before) {
            // The club does 30, and a creature up to 1 less to a player.
            CHECK((before - character.hit_points >= 29 || player.dead()));
            CHECK(before - character.hit_points <= 30);
            struck.push_back(world.now);
            // Three quarters up its body, and 212 units in front of it: it looks along the z axis.
            const auto up_body =
                player.movement.feet() + formats::Vec3{0.0F, 0.75F * player.movement.body().height, 0.0F};
            CHECK(blood.front().kind == 107);
            CHECK(blood.front().creature == level::player_number);
            CHECK(blood.front().from == up_body);
            CHECK(blood.front().to.x == doctest::Approx(up_body.x));
            CHECK(blood.front().to.y == up_body.y);
            CHECK(blood.front().to.z == doctest::Approx(up_body.z + 212.0F));
        }
        played.insert(played_by(&player.playing()));
    }
    CHECK(character.hit_points == 0);
    REQUIRE(struck.size() >= 4);
    CHECK(choice_frames >= static_cast<int>(struck.size()));
    for (std::size_t i = 1; i < struck.size(); ++i) {
        // At least half a second plus the attack delay of its kind.
        CHECK(struck[i] - struck[i - 1] >= 1.0 - double{frame});
    }
    // Damage that can be divided by 3 four times before it reaches 0 makes the player stagger.
    CHECK(played.contains(139));

    // Each hit has thrown it back, the last one too.
    CHECK(player.movement.feet().x == doctest::Approx(place.x).epsilon(0.001));
    CHECK(player.movement.feet().z > place.z + 4000.0F);

    // Nobody attacks a dead player, and steering does not move it.
    simulation::Steering steering;
    steering.forward = true;
    world.simulation->set_steering(steering);
    world.live(frame);
    CHECK(played_by(&player.playing()) == 12);
    world.live(2.0F);
    CHECK(!world.simulation->fighting().is_player_targeted);
    const auto lies_at = player.movement.feet();
    world.live(3.0F);
    CHECK(player.movement.feet() == lies_at);
    CHECK(!actor.life.fights());
    CHECK(character.hit_points == 0);
}

TEST_CASE("a player with a shield takes no damage from the attacks that its raised guard blocks, and stands as in a "
          "fight before one who fights it") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t result = 10;
    constexpr float heading_to_target = 512.0F;
    World world;
    world.actions.actions.resize(action::stagger_heavy + 1);
    world.actions.actions[result].plays = {{PlaybackMode::Once, result, result, std::nullopt, 0.0F, 0.0F}};
    world.actions.actions[action::guard].plays = {{PlaybackMode::Loop, 21, 21, std::nullopt, 0.0F, 0.0F}};
    world.actions.actions[action::stagger_heavy].plays = {{PlaybackMode::Once, 139, 139, std::nullopt, 0.0F, 0.0F}};
    world.start();
    data::ItemTable items;
    items.items.resize(1);
    items.items[0].category = data::ItemRecord::Shield;
    items.items[0].armour = 1;
    // Uses the rules of the Steam release, where the guard stays up while the button is held.
    world.simulation->set_combat_rules(rules::CombatRules(true), items);
    const auto animations = lasting_second({0, 1, 9, result, 21, 139});
    world.simulation->set_player({30, creature_at(-2000, 200, 0).position, heading_to_target, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);
    data::Character character;
    character.hit_points = 10000;
    character.carried.push_back({1, 1, true});
    player.character = &character;

    auto kind = monster();
    kind.attack = 100;
    kind.chances.strike = 100;
    kind.delay = 500;
    data::ItemRecord club;
    club.damage = {0, 0, 30};
    auto made = creature_at(-2000, 0, 1);
    made.reach = 1536.0F;
    const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions, &club);
    REQUIRE(added);
    world.simulation->actors()[*added].start(animations, 300.0F, world.now);

    // Only a creature that the player faces counts as an enemy.
    world.live(2.0F * frame);
    CHECK(played_by(&player.playing()) == 9);
    player.movement.face(0.0F);
    world.live(2.0F * frame);
    CHECK(played_by(&player.playing()) == 0);

    // The guard blocks what comes from within an eighth of a turn of where the player faces.
    simulation::Steering steering;
    steering.blocks = true;
    world.simulation->set_steering(steering);
    for (const float turned : {0.0F, 100.0F, -100.0F}) {
        player.movement.face(heading_to_target + turned);
        world.live(4.0F);
        CHECK(player.guards());
        CHECK(played_by(&player.playing()) == 21);
        CHECK(character.hit_points == 10000);
    }
    const auto guard = [&](float arc) {
        const auto& from = world.simulation->actors()[*added].creature.position;
        return world.simulation->surroundings().guard_of(level::player_number, from, arc);
    };
    CHECK(guard(160.0F) == effects::Guard::Stops);
    CHECK(guard(50.0F) == effects::Guard::None);
    items.items[0].flags = data::ItemRecord::ReflectsProjectiles;
    CHECK(guard(160.0F) == effects::Guard::SendsBack);
    items.items[0].flags = 0;
    player.movement.face(heading_to_target + 200.0F);
    world.live(4.0F);
    CHECK(character.hit_points < 10000);

    // Without a shield the guard stops nothing.
    character.carried.clear();
    player.movement.face(heading_to_target);
    world.simulation->set_steering({});
    world.live(3.0F);
    const auto before = character.hit_points;
    world.simulation->set_steering(steering);
    world.live(4.0F);
    CHECK(character.hit_points < before);
}

TEST_CASE("a thief takes gold of the player character, and holds it as a pile") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint16_t smallest_pile = 81;
    World world;
    world.actions.actions.resize(action::steal + 1);
    world.actions.actions[action::steal].plays = {{PlaybackMode::Once, 90, 90, std::nullopt, 0.0F, 0.0F}};
    world.start();
    data::ItemTable items;
    items.items.resize(smallest_pile);
    world.simulation->set_combat_rules(rules::CombatRules(false), items);
    const auto animations = lasting_second({0, 1, 9, 10, 90});
    world.simulation->set_player({30, creature_at(-2000, 200, 0).position, 512.0F, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);
    data::Character character;
    character.hit_points = 10000;
    character.gold = 8;
    player.character = &character;

    auto kind = monster();
    kind.chances.strike = 100;
    kind.chances.steal = 100;
    const data::ItemRecord harmless;
    auto made = creature_at(-2000, 0, 1);
    made.reach = 1536.0F;
    const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions, &harmless);
    REQUIRE(added);
    auto& thief = world.simulation->actors()[*added];
    thief.start(animations, 300.0F, world.now);
    CHECK(thief.animations().contains(90));
    for (int second = 0; second < 30 && character.gold > 0; ++second) {
        world.live(1.0F);
    }
    CHECK(character.gold == 0);
    CHECK(world.simulation->take_notices() ==
          std::vector<Notice>{{.kind = Notice::Kind::Stolen, .amount = 8, .thief = made.kind}});
    CHECK(thief.holds == std::vector<std::uint16_t>{smallest_pile});
    CHECK(character.hit_points == 10000);
    // It lives on with the pile: it is no body to search.
    world.live(3.0F);
    CHECK(!thief.life.dead());
    CHECK(!thief.can_be_searched());
    CHECK(world.simulation->take_notices().empty());
}

TEST_CASE("the attacks with a creature's second weapon do the damage of that weapon") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t result = 10;
    const auto damage_from_reach = [&](std::int16_t reach) {
        World world;
        world.actions.actions.resize(action::stagger_heavy + 1);
        world.actions.actions[result].plays = {{PlaybackMode::Once, result, result, std::nullopt, 0.0F, 0.0F}};
        world.start();
        data::ItemTable items;
        items.items.resize(1);
        items.items[0].category = data::ItemRecord::Weapon;
        items.items[0].damage = {0, 0, 30};
        items.items[0].reach = reach;
        world.simulation->set_combat_rules(rules::CombatRules(false), items);
        const auto animations = lasting_second({0, 1, 9, result});
        world.simulation->set_player({30, creature_at(-2000, 200, 0).position, 512.0F, world.actions});
        auto& player = *world.simulation->player();
        player.start(animations, world.now);
        data::Character character;
        character.hit_points = 10000;
        player.character = &character;

        auto kind = monster();
        kind.attack = 100;
        kind.chances.strike = 100;
        const data::ItemRecord harmless;
        auto made = creature_at(-2000, 0, 1);
        made.reach = 1536.0F;
        made.second_weapon = 1;
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions, &harmless);
        REQUIRE(added);
        world.simulation->actors()[*added].start(animations, 300.0F, world.now);
        world.live(30.0F);
        return 10000 - character.hit_points;
    };
    CHECK(damage_from_reach(1536) > 0);
    CHECK(damage_from_reach(0) == 0);
}

TEST_CASE(
    "a hit that a shield or armour stops throws sparks, and one of a big creature staggers the player lightly all "
    "the same and lose its guard by the rules of the Collector's Edition") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t result = 10;
    constexpr std::uint8_t sparks = 109;
    constexpr std::uint8_t light_staggers = 138;
    constexpr std::size_t man = 30;
    constexpr std::size_t giant = 8;
    struct Fought {
        std::vector<simulation::Simulation::EffectLaunch> effects;
        bool winced = false;
        bool lost_guard = false;
        formats::Vec3 player_feet;
        formats::Vec3 creatures_feet;
        float creatures_height = 0;
        float thrown_back = 0;
    };
    const auto fight = [&](bool steam, std::size_t body_type, std::int16_t shield, std::int16_t armour,
                           std::uint16_t strike_effect = 0) {
        World world;
        world.actions.actions.resize(action::stagger_heavy + 1);
        world.actions.actions[result].plays = {{PlaybackMode::Once, result, result, std::nullopt, 0.0F, 0.0F}};
        world.actions.actions[action::stagger_light].plays = {
            {PlaybackMode::Overlay, light_staggers, light_staggers, std::nullopt, 0.0F, 0.0F}};
        world.start();
        data::ItemTable items;
        items.items.resize(2);
        items.items[0].category = data::ItemRecord::Shield;
        items.items[0].armour = shield;
        items.items[1].category = data::ItemRecord::Armour;
        items.items[1].armour = armour;
        world.simulation->set_combat_rules(rules::CombatRules(steam), items);
        const auto animations = lasting_second({0, 1, 9, result, light_staggers});
        world.simulation->set_player({man, creature_at(-2000, 200, 0).position, 512.0F, world.actions});
        auto& player = *world.simulation->player();
        player.start(animations, world.now);
        data::Character character;
        character.hit_points = 10000;
        character.carried = {{1, 1, true}, {2, 1, true}};
        player.character = &character;
        auto kind = monster();
        kind.attack = 100;
        kind.chances.strike = 100;
        data::ItemRecord club;
        club.damage = {0, 0, 3};
        if (strike_effect != 0) {
            club.flags = data::ItemRecord::HasStrikeEffect;
            club.strike_effect = strike_effect;
        }
        auto made = creature_at(-2000, 0, 1);
        made.reach = 1536.0F;
        made.body_type = body_type;
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions, &club);
        REQUIRE(added);
        const auto& actor = world.simulation->actors()[*added];
        world.simulation->actors()[*added].start(animations, 300.0F, world.now);

        Fought fought;
        simulation::Steering steering;
        steering.blocks = shield > 0;
        for (int i = 0; i < 300 && fought.effects.empty(); ++i) {
            // After the guard drops by itself, raising it takes a new press.
            steering.blocks = shield > 0 && (player.guards() || i % 2 == 0);
            world.simulation->set_steering(steering);
            const bool guarded = player.guards();
            world.live(frame);
            const auto effects = world.simulation->effect_launches();
            fought.effects.assign(effects.begin(), effects.end());
            fought.lost_guard = guarded && !player.guards();
        }
        fought.player_feet = player.movement.feet();
        fought.creatures_feet = actor.creature.position;
        fought.creatures_height = actor.life.body_height();
        world.live(frame);
        fought.winced = player.playing().find(Playback::Role::Overlay) != nullptr;
        fought.thrown_back = player.movement.feet().z - fought.player_feet.z;
        CHECK(character.hit_points == 10000);
        return fought;
    };
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        for (const std::size_t body_type : {man, giant}) {
            CAPTURE(body_type);
            const auto blocked = fight(steam, body_type, 1, 0);
            REQUIRE(blocked.effects.size() == 1);
            const auto& shield_effect = blocked.effects.front();
            CHECK(shield_effect.kind == sparks);
            CHECK(!shield_effect.creature);
            REQUIRE(shield_effect.shield);
            CHECK(shield_effect.shield->creature == level::player_number);
            CHECK(shield_effect.shield->socket == level::PlayerShield);
            CHECK(shield_effect.shield->hit_origin ==
                  blocked.creatures_feet + formats::Vec3{0.0F, 0.75F * blocked.creatures_height, 0.0F});
            CHECK(blocked.winced == (body_type == giant && !steam));
            CHECK(blocked.lost_guard == (body_type == giant && !steam));
            CHECK((blocked.thrown_back > 50.0F) == (body_type == giant));
        }
    }
    // A weapon with a strike effect shows it as well, on the player and 512 units towards the creature.
    const auto with_effect = fight(false, man, 0, 1000, 58);
    REQUIRE(with_effect.effects.size() == 2);
    CHECK(with_effect.effects.front().kind == sparks);
    const auto& on_player = with_effect.effects.back();
    CHECK(on_player.kind == 122);
    CHECK(on_player.creature == level::player_number);
    const auto chest = with_effect.player_feet + formats::Vec3{0.0F, 0.75F * 1648.0F, 0.0F};
    CHECK(on_player.from.y == doctest::Approx(chest.y));
    CHECK(on_player.to.y == doctest::Approx(chest.y));
    CHECK(on_player.to.z == doctest::Approx(chest.z - 512.0F));
    for (const std::size_t body_type : {man, giant}) {
        CAPTURE(body_type);
        const auto stopped = fight(false, body_type, 0, 1000);
        REQUIRE(stopped.effects.size() == 1);
        const auto& point_in_front = stopped.effects.front();
        CHECK(point_in_front.kind == sparks);
        CHECK(!point_in_front.shield);
        CHECK(point_in_front.from == point_in_front.to);
        // 380 units from the player towards the creature, which is down the z axis, and as high as its chest.
        const auto at = stopped.player_feet + formats::Vec3{0.0F, 0.75F * stopped.creatures_height, -380.0F};
        CHECK(point_in_front.to.x == doctest::Approx(at.x));
        CHECK(point_in_front.to.y == doctest::Approx(at.y));
        CHECK(point_in_front.to.z == doctest::Approx(at.z));
        CHECK(stopped.winced == (body_type == giant));
        CHECK((stopped.thrown_back > 50.0F) == (body_type == giant));
    }
}

TEST_CASE("a creature with a shield raises it against a player that attacks, and takes no damage from the attacks at "
          "it") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t raised = 13;
    constexpr std::uint8_t hand_socket = 3;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        World world;
        world.actions.actions[action::guard].plays = {{PlaybackMode::Loop, raised, raised, std::nullopt, 0.0F, 0.0F}};
        world.start();
        data::ItemTable items;
        auto& fist = items.items.emplace_back();
        fist.reach = 1536;
        fist.damage = {0, 0, 1};
        world.simulation->set_combat_rules(rules::CombatRules(steam), items);
        const auto animations = lasting_second({0, 1, 9, 11, raised});
        auto place = creature_at(-2000, 0, 0).position;
        place.z += 1200.0F;
        world.simulation->set_player({30, place, 512.0F, world.actions});
        world.simulation->player()->start(animations, world.now);
        data::Character character;
        character.hit_points = 20;
        character.attributes[data::Dexterity] = 60;
        world.simulation->player()->character = &character;

        auto kind = monster();
        kind.speed = 0;
        kind.hit_points = {0, 0, 30000};
        kind.chances.raise_shield = 100;
        const auto add = [&](std::uint32_t object, float x, int shield) {
            auto made = creature_at(x, 0, object);
            made.kind = 500;
            made.shield = shield;
            made.shield_socket = hand_socket;
            const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
            REQUIRE(added);
            return *added;
        };
        const auto shielded = add(1, -2000, 4);
        const auto without = add(2, 2500, 0);
        CHECK(world.simulation->actors()[shielded].animations().contains(raised));
        CHECK(!world.simulation->actors()[without].animations().contains(raised));
        world.simulation->actors()[shielded].start(animations, 300.0F, world.now);

        int shield_effect_count = 0;
        bool played = false;
        for (int i = 0; i < 3000; ++i) {
            simulation::Steering steering;
            steering.strikes = true;
            world.simulation->set_steering(steering);
            const bool was_up = world.simulation->actors()[shielded].life.guards();
            world.live(frame);
            for (const auto& effect : world.simulation->effect_launches()) {
                if (effect.kind != 109) {
                    CHECK(!was_up);
                    continue;
                }
                // Nothing else stops an attack here.
                CHECK(was_up);
                REQUIRE(effect.shield);
                CHECK(effect.shield->creature == 101);
                CHECK(effect.shield->socket == hand_socket);
                ++shield_effect_count;
            }
            const auto* playing = world.simulation->actors()[shielded].playing();
            played = played || (playing != nullptr && played_by(playing) == raised);
        }
        CHECK(shield_effect_count > 10);
        CHECK(played);
    }
}

TEST_CASE("the shield of a creature wears from the player's attacks, and in the Collector's Edition it breaks") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t raised = 13;
    enum : std::uint16_t { fist = 1, buckler, sword };
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        World world;
        world.actions.actions[action::guard].plays = {{PlaybackMode::Loop, raised, raised, std::nullopt, 0.0F, 0.0F}};
        data::ItemTable items;
        items.items.resize(sword);
        items.items[fist - 1].reach = 1536;
        items.items[fist - 1].damage = {0, 0, 20};
        items.items[buckler - 1].category = data::ItemRecord::Shield;
        items.items[buckler - 1].armour = 1;
        items.items[buckler - 1].durability = 40;
        const auto animations = lasting_second({0, 1, 9, 11, raised});
        data::Character character;
        character.hit_points = 20;
        character.attributes[data::Dexterity] = 60;
        auto kind = monster();
        kind.speed = 0;
        kind.hit_points = {0, 0, 30000};
        kind.chances.raise_shield = 100;
        const auto begin = [&](const data::LevelState* state) -> simulation::Actor& {
            world.start();
            world.simulation->set_combat_rules(rules::CombatRules(steam), items);
            if (state != nullptr) {
                world.simulation->resume(*state);
            }
            auto place = creature_at(-2000, 0, 0).position;
            place.z += 1200.0F;
            world.simulation->set_player({30, place, 512.0F, world.actions});
            world.simulation->player()->start(animations, world.now);
            world.simulation->player()->character = &character;
            auto made = creature_at(-2000, 0, 1);
            made.kind = 500;
            made.shield = 1;
            made.shield_socket = 3;
            made.worn = {sword, buckler};
            made.gear = {{sword, 7, std::uint8_t{0}}, {buckler, 8, std::uint8_t{3}}};
            const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
            REQUIRE(added);
            auto& actor = world.simulation->actors()[*added];
            actor.start(animations, 300.0F, world.now);
            return actor;
        };
        auto* actor = &begin(nullptr);
        const auto condition = [&] { return actor->state().shield_condition; };
        CHECK(!condition());
        CHECK(!world.simulation->has_lost(*actor, 8));
        const auto strike_until = [&](const auto& done) {
            for (int i = 0; i < 20000 && !done(); ++i) {
                simulation::Steering steering;
                steering.strikes = true;
                world.simulation->set_steering(steering);
                world.live(frame);
            }
            REQUIRE(done());
        };
        strike_until([&] { return condition().has_value(); });
        const auto worn = world.simulation->state();
        strike_until([&] { return condition() == 0; });
        CHECK(world.simulation->has_lost(*actor, 8) == !steam);
        CHECK(!world.simulation->has_lost(*actor, 7));
        CHECK((actor->fighter().shield > 0) == steam);
        CHECK(actor->creature.worn == (steam ? std::vector<std::uint16_t>{sword, buckler}
                                             : std::vector<std::uint16_t>{sword}));

        // The shield is still worn, or broken, when the player comes back.
        const auto broken = world.simulation->state();
        actor = &begin(&worn);
        CHECK(condition() == worn.creatures[0].shield_condition);
        actor = &begin(&broken);
        CHECK(condition() == 0);
        CHECK(world.simulation->has_lost(*actor, 8) == !steam);
    }
}

TEST_CASE("the weapons of a creature wear from its attacks in the Steam release, until they do no damage") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    constexpr std::uint8_t result = 10;
    constexpr std::int32_t unhurt = 1'000'000;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        World world;
        world.actions.actions.resize(action::stagger_heavy + 1);
        world.actions.actions[result].plays = {{PlaybackMode::Once, result, result, std::nullopt, 0.0F, 0.0F}};
        data::ItemTable items;
        items.items.resize(1);
        items.items[0].category = data::ItemRecord::Weapon;
        items.items[0].damage = {0, 0, 30};
        items.items[0].reach = 1536;
        items.items[0].durability = 6;
        const auto animations = lasting_second({0, 1, 9, result});
        data::Character character;
        const auto begin = [&](const data::LevelState* state) -> simulation::Actor& {
            world.start();
            world.simulation->set_combat_rules(rules::CombatRules(steam), items);
            if (state != nullptr) {
                world.simulation->resume(*state);
            }
            world.simulation->set_player({30, creature_at(-2000, 200, 0).position, 512.0F, world.actions});
            character.hit_points = unhurt;
            world.simulation->player()->start(animations, world.now);
            world.simulation->player()->character = &character;
            auto kind = monster();
            kind.attack = 100;
            kind.chances.strike = 100;
            auto made = creature_at(-2000, 0, 1);
            made.reach = 1536.0F;
            made.second_weapon = 1;
            const auto added =
                world.simulation->add_creature(made, kind, std::nullopt, world.actions, &items.items.front());
            REQUIRE(added);
            auto& actor = world.simulation->actors()[*added];
            actor.start(animations, 300.0F, world.now);
            return actor;
        };
        const auto* actor = &begin(nullptr);
        world.live(60.0F);
        CHECK(character.hit_points < unhurt);
        const auto worn = world.simulation->state();
        CHECK(worn.creatures[0].weapon_condition.has_value() == steam);
        if (!steam) {
            CHECK(!worn.creatures[0].second_weapon_condition);
            continue;
        }

        // They are as worn when the player comes back.
        actor = &begin(&worn);
        CHECK(actor->state().weapon_condition == worn.creatures[0].weapon_condition);
        CHECK(actor->weapon().left < 100.0F);
        for (int i = 0; i < 100 && (actor->weapon().left > 0.0F || actor->weapon(true).left > 0.0F); ++i) {
            world.live(10.0F);
        }
        CHECK(actor->weapon().left == 0.0F);
        CHECK(actor->weapon(true).left == 0.0F);
        const auto broken = world.simulation->state();
        begin(&broken);
        world.live(30.0F);
        CHECK(character.hit_points == unhurt);
    }
}

TEST_CASE("the shield of the player wears from the attacks that it blocks, until it breaks") {
    World world;
    world.start();
    data::ItemTable items;
    items.items.resize(1);
    items.items[0].category = data::ItemRecord::Shield;
    items.items[0].armour = 1;
    // Enough that no single hit can break it.
    items.items[0].durability = 100;
    world.simulation->set_combat_rules(rules::CombatRules(false), items);
    const auto animations = lasting_second({0, 1, 9, 11, 13});
    auto place = creature_at(-2000, 0, 0).position;
    place.z += 1200.0F;
    world.simulation->set_player({30, place, 512.0F, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);
    data::Character character;
    character.hit_points = 1'000'000;
    character.carried = {{1, 1, true}};
    player.character = &character;
    auto kind = monster();
    kind.attack = 100;
    kind.chances.strike = 100;
    data::ItemRecord club;
    club.damage = {0, 0, 20};
    auto made = creature_at(-2000, 0, 1);
    made.reach = 1536.0F;
    const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions, &club);
    REQUIRE(added);
    world.simulation->actors()[*added].start(animations, 300.0F, world.now);
    bool was_worn = false;
    for (int i = 0; i < 20000 && !character.carried.empty(); ++i) {
        simulation::Steering steering;
        steering.blocks = player.guards() || i % 2 == 0;
        world.simulation->set_steering(steering);
        world.live(frame);
        was_worn = was_worn || (!character.carried.empty() && character.carried[0].condition);
    }
    CHECK(was_worn);
    CHECK(character.carried.empty());
}

TEST_CASE("the player drinks one potion at a time, and makes no melee attack with a ranged weapon in hand") {
    enum : std::uint16_t { potion = 1, bow, fist };
    World world;
    world.start();
    data::ItemTable items;
    items.items.resize(fist);
    items.items[potion - 1].category = data::ItemRecord::Potion;
    items.items[potion - 1].use_effect = data::ItemRecord::RestoreHealth;
    items.items[potion - 1].use_parameter = 1;
    items.items[potion - 1].cooldown_ms = 4000;
    items.items[bow - 1].category = data::ItemRecord::Weapon;
    items.items[bow - 1].kind = 2;
    CHECK(!world.simulation->use_item(0));
    world.simulation->set_combat_rules(rules::CombatRules(true), items);
    const data::SpellTable spells;
    const data::CharacterRules characters;
    world.simulation->set_spell_rules(spells, characters);
    CHECK(!world.simulation->use_item(0));
    const auto animations = lasting_second({0, 1, 9, 11, 62});
    world.simulation->set_player({30, creature_at(-2000, 0, 0).position, 512.0F, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);
    CHECK(!world.simulation->use_item(0));
    data::Character character;
    character.hit_points = 1;
    character.attributes[data::Vitality] = 60;
    character.carried = {{potion, 3, false}, {bow, 1, true}};
    player.character = &character;
    CHECK(!world.simulation->use_item(1));
    CHECK(!world.simulation->use_item(2));
    REQUIRE(world.simulation->use_item(0));
    const auto heard = world.simulation->take_sounds();
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].number == 52);
    CHECK(heard[0].creature == level::player_number);
    CHECK(character.hit_points > 1);
    CHECK(character.carried[0].amount == 2);
    // It is busy for 1.8 seconds, and the potions have to wait for 4.
    CHECK(!world.simulation->use_item(0));
    world.live(3.0F);
    CHECK(player.can_use_items());
    CHECK(!world.simulation->use_item(0));
    world.live(1.1F);
    CHECK(character.carried[0].cooldown == 0.0F);
    CHECK(world.simulation->use_item(0));

    world.live(2.0F);
    simulation::Steering strikes;
    strikes.strikes = true;
    character.ranged_in_hand = true;
    world.simulation->set_steering(strikes);
    world.live(frame);
    CHECK(player.can_use_items());
    character.ranged_in_hand = false;
    world.simulation->set_steering(strikes);
    world.live(frame);
    CHECK(!player.can_use_items());
}

TEST_CASE("the use of an item ends sneaking and being unseen in the Steam version alone") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        World world;
        world.start();
        data::ItemTable items;
        auto& potion = items.items.emplace_back();
        potion.category = data::ItemRecord::Potion;
        potion.use_effect = data::ItemRecord::RestoreHealth;
        potion.use_parameter = 1;
        world.simulation->set_combat_rules(rules::CombatRules(steam), items);
        const data::SpellTable spells;
        const data::CharacterRules characters;
        world.simulation->set_spell_rules(spells, characters);
        const auto animations = lasting_second({0, 1, 9, 11, 62});
        world.simulation->set_player({30, creature_at(-2000, 0, 0).position, 512.0F, world.actions});
        world.simulation->player()->start(animations, world.now);
        data::Character character;
        character.hit_points = 1;
        character.carried = {{1, 1, false}};
        character.status_effects.statuses = {{data::Status::Sneaking, 60.0F}, {data::Status::Unseen, 60.0F}};
        world.simulation->player()->character = &character;
        REQUIRE(world.simulation->use_item(0));
        CHECK(character.status_effects.statuses.empty() == steam);
    }
}

TEST_CASE("the horn calls one creature in two segments, once and while a flag is set, and only sounds otherwise") {
    constexpr std::uint8_t glow = 128;
    constexpr std::uint32_t npc = 1;
    data::ItemTable items;
    items.items.emplace_back().invoke = data::ItemRecord::as_horn;
    struct Place {
        std::int32_t segment;
        std::int32_t ready;
        std::int32_t called;
        std::int32_t script;
        bool calls = true;
        bool npc_is_there = true;
    };
    for (const auto& at : {Place{6, 11, 13, 52}, Place{0, 33, 32, 104}, Place{0, 33, 32, 104, true, false},
                           Place{segment, 33, 32, 104, false}}) {
        CAPTURE(at.segment);
        CAPTURE(at.npc_is_there);
        World world;
        world.events.emplace(at.segment, world.tables, world.scripts, world.flags);
        world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors{}, this_level, world.flags,
                                 &*world.events);
        auto& simulation = *world.simulation;
        simulation.set_combat_rules(rules::CombatRules(false), items);
        simulation.set_player({30, creature_at(-2000, 0, 0).position, 512.0F, world.actions});
        auto& player = *simulation.player();
        const auto animations = lasting_second({0, 1, 9, 11});
        player.start(animations, world.now);
        data::Character character;
        character.hit_points = 10;
        character.carried = {{1, 1, false}};
        player.character = &character;
        const auto added = simulation.add_creature(
            creature_at(-1000, 0, npc), monster(),
            simulation::NpcScript({}, 0, at.npc_is_there ? at.script : at.script + 1), world.actions);
        REQUIRE(added);
        const auto& life = simulation.actors()[*added].life;

        const auto blow = [&] {
            const auto mouth = player.movement.feet() + Vec3{0, 0.75F * player.movement.body().height, 0};
            simulation.take_sounds();
            REQUIRE(simulation.use_item(0));
            const auto heard = simulation.take_sounds();
            REQUIRE(heard.size() == 1);
            CHECK(heard[0].number == 9);
            CHECK(heard[0].from == mouth);
            CHECK(!heard[0].creature);
            world.live(frame);
            const auto launched = simulation.effect_launches();
            const auto flown = std::ranges::find(launched, glow, &simulation::Simulation::EffectLaunch::kind);
            REQUIRE(flown != launched.end());
            CHECK(flown->from == mouth);
            CHECK(flown->source == level::player_number);
            return *flown;
        };

        CHECK(!blow().creature);
        CHECK(world.flags.get(at.segment, at.called) == 0);
        CHECK(!player.can_use_items());

        world.live(2.0F);
        world.flags.set(at.segment, at.ready, 1);
        const auto chest = life.position() + Vec3{0, 0.75F * life.body_height(), 0};
        const auto called = blow();
        CHECK(world.flags.get(at.segment, at.called) == (at.calls ? 1 : 0));
        CHECK(player.can_use_items() == at.calls);
        if (at.calls && at.npc_is_there) {
            CHECK(called.creature == 100 + npc);
            CHECK(called.to == chest);
        } else {
            CHECK(!called.creature);
        }

        world.live(2.0F);
        CHECK(!blow().creature);
        CHECK(!player.can_use_items());
    }
}

TEST_CASE("flag 11 of segment 12 gives the player the award of a relic, which is worth more each time and nothing "
          "from the fifth on") {
    using Sound = simulation::Simulation::SoundStart;
    using Effect = simulation::Simulation::EffectLaunch;
    constexpr std::int32_t shrine = 12;
    constexpr std::int32_t award_due = 11;
    const auto character_rules = test_character_rules();
    const data::ItemTable items;
    struct Place {
        std::int32_t segment;
        bool steam;
    };
    for (const auto& at : {Place{shrine, false}, Place{shrine, true}, Place{segment, false}}) {
        CAPTURE(at.segment);
        CAPTURE(at.steam);
        World world;
        world.events.emplace(at.segment, world.tables, world.scripts, world.flags);
        world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors{}, this_level, world.flags,
                                 &*world.events);
        auto& simulation = *world.simulation;
        simulation.set_combat_rules(rules::CombatRules(at.steam), items);
        simulation.set_growth_rules(rules::Growth(at.steam, character_rules));
        simulation.set_player({30, creature_at(-2000, 0, 0).position, 512.0F, world.actions});
        auto& player = *simulation.player();
        const auto animations = lasting_second({0, 1, 9, 11});
        player.start(animations, world.now);
        data::Character character;
        character.hit_points = 10;
        character.attributes = {10, 11, 12, 13, 14, 15};
        player.character = &character;
        if (at.segment != shrine) {
            world.flags.set(shrine, award_due, 1);
            world.flags.set(at.segment, award_due, 1);
            world.live(frame);
            CHECK(world.flags.get(shrine, award_due) == 1);
            CHECK(world.flags.get(at.segment, award_due) == 1);
            CHECK(character.relic_awards == 0);
            continue;
        }

        std::int32_t paid = 0;
        for (int number = 1; number <= 6; ++number) {
            CAPTURE(number);
            const bool gives = number <= 4;
            world.flags.set(shrine, award_due, 1);
            simulation.take_sounds();
            world.live(frame);
            CHECK(world.flags.get(shrine, award_due) == 0);
            CHECK(character.relic_awards == number);
            paid += gives ? 25000 * number : 0;
            CHECK((at.steam ? character.bank : character.points) == paid);
            CHECK((at.steam ? character.points : character.bank) == 0);
            CHECK(character.experience == 0);
            CHECK(character.attributes[data::Strength] == 10 + 3 * std::min(number, 4));
            CHECK(character.attributes[data::Honor] == 15 + 3 * std::min(number, 4));
            const auto feet = player.movement.drawn_feet();
            const auto heard = simulation.take_sounds();
            const auto cue = std::ranges::find(heard, gives ? 34 : 38, &Sound::number);
            REQUIRE(cue != heard.end());
            CHECK(std::ranges::count(heard, gives ? 38 : 34, &Sound::number) == 0);
            CHECK(cue->from == feet);
            CHECK(!cue->creature);
            world.live(frame);
            const auto launched = simulation.effect_launches();
            const auto shown = std::ranges::find(launched, gives ? 96 : 125, &Effect::kind);
            REQUIRE(shown != launched.end());
            CHECK(std::ranges::count(launched, gives ? 125 : 96, &Effect::kind) == 0);
            const auto chest = feet + Vec3{0, 0.75F * player.movement.body().height, 0};
            CHECK(shown->from == chest);
            CHECK(shown->to == chest);
            CHECK(shown->creature == level::player_number);
        }
    }
}

TEST_CASE("a creature that nothing hurts throws sparks from the player's hits, and one that cannot be hit throws "
          "none") {
    constexpr std::uint8_t cannot_be_hurt = 0x45;
    constexpr std::uint8_t set_bit = 0x69;
    constexpr std::int32_t cannot_be_hit = 2;
    for (const bool struck : {true, false}) {
        CAPTURE(struck);
        World world;
        world.start();
        data::ItemTable items;
        auto& fist = items.items.emplace_back();
        fist.reach = 1536;
        fist.damage = {0, 0, 4};
        world.simulation->set_combat_rules(rules::CombatRules(true), items);
        auto place = creature_at(-2000, 0, 0).position;
        place.z += 1200.0F;
        world.simulation->set_player({30, place, 512.0F, world.actions});
        data::Character character;
        character.hit_points = 20;
        world.simulation->player()->character = &character;
        auto kind = monster();
        kind.speed = 0;
        kind.hit_points = {0, 0, 1};
        auto script = ScriptBuilder().then(cannot_be_hurt, {1});
        if (!struck) {
            script.then(set_bit, {cannot_be_hit, 1});
        }
        const auto added = world.simulation->add_creature(creature_at(-2000, 0, 1), kind,
                                                          simulation::NpcScript(script.code, 0), world.actions);
        REQUIRE(added);
        int thrown = 0;
        for (int i = 0; i < 90; ++i) {
            simulation::Steering steering;
            steering.strikes = true;
            world.simulation->set_steering(steering);
            world.live(frame);
            for (const auto& effect : world.simulation->effect_launches()) {
                CHECK(effect.kind == 109);
                ++thrown;
            }
        }
        CHECK((thrown > 0) == struck);
        CHECK(!world.simulation->actors()[*added].life.dead());
    }
}

TEST_CASE("only item 214 hurts the NPC of script 44, and a strike with item 215 on the NPC of script 46 sets flag 125 "
          "of the segment") {
    constexpr std::uint8_t cannot_be_hurt = 0x45;
    constexpr std::int32_t rod_has_struck = 125;
    struct Strikes {
        std::int32_t script;
        std::int32_t item;
        bool hurts;
        bool sets_flag;
    };
    for (const bool steam : {false, true}) {
        for (const auto& strikes : {Strikes{44, 214, true, false}, Strikes{44, 215, false, false},
                                    Strikes{46, 214, true, false}, Strikes{46, 215, true, true}}) {
            CAPTURE(steam);
            CAPTURE(strikes.script);
            CAPTURE(strikes.item);
            World world;
            world.start();
            data::ItemTable items;
            items.items.resize(215);
            for (auto& item : items.items) {
                item.category = data::ItemRecord::Weapon;
                item.reach = 1536;
                item.damage = {0, 0, 50};
            }
            world.simulation->set_combat_rules(rules::CombatRules(steam), items);
            auto place = creature_at(-2000, 0, 0).position;
            place.z += 1200.0F;
            world.simulation->set_player({30, place, 512.0F, world.actions});
            data::Character character;
            character.hit_points = 20;
            character.attributes[data::Dexterity] = 200;
            character.carried = {{.item = strikes.item, .worn = true}};
            world.simulation->player()->character = &character;
            auto kind = monster();
            kind.speed = 0;
            kind.hit_points = {0, 0, 5000};
            const auto script = ScriptBuilder().then(cannot_be_hurt, {strikes.script == 44 ? 1 : 0});
            const auto added =
                world.simulation->add_creature(creature_at(-2000, 0, 1), kind,
                                               simulation::NpcScript(script.code, 0, strikes.script), world.actions);
            REQUIRE(added);
            for (int i = 0; i < 300; ++i) {
                simulation::Steering steering;
                steering.strikes = true;
                world.simulation->set_steering(steering);
                world.live(frame);
            }
            const auto& struck = world.simulation->actors()[*added];
            CHECK((struck.hit_points() < struck.max_hit_points()) == strikes.hurts);
            CHECK(world.flags.get(segment, rod_has_struck) == (strikes.sets_flag ? 1 : 0));
        }
    }
}

TEST_CASE("a strike with a weapon that is made against the type of its target does twice the damage") {
    constexpr std::uint8_t cannot_be_hurt = 0x45;
    constexpr std::uint16_t type = 6;
    constexpr std::uint16_t against_type = 1U << type;
    constexpr std::uint16_t against_another = 1U << (type + 1U);
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto least_damage = [&](std::uint16_t effective_against) {
            World world;
            world.start();
            data::ItemTable items;
            auto& sword = items.items.emplace_back();
            sword.category = data::ItemRecord::Weapon;
            sword.reach = 1536;
            sword.damage = {0, 0, 50};
            sword.effective_against = effective_against;
            world.simulation->set_combat_rules(rules::CombatRules(steam), items);
            auto place = creature_at(-2000, 0, 0).position;
            place.z += 1200.0F;
            world.simulation->set_player({30, place, 512.0F, world.actions});
            data::Character character;
            character.hit_points = 20;
            character.attributes[data::Dexterity] = 200;
            character.carried = {{.item = 1, .worn = true}};
            world.simulation->player()->character = &character;
            auto kind = monster();
            kind.speed = 0;
            kind.type = type;
            kind.hit_points = {0, 0, 5000};
            const auto script = ScriptBuilder().then(cannot_be_hurt, {0});
            const auto added = world.simulation->add_creature(creature_at(-2000, 0, 1), kind,
                                                              simulation::NpcScript(script.code, 0), world.actions);
            REQUIRE(added);
            std::int32_t least = 0;
            for (int i = 0; i < 300; ++i) {
                simulation::Steering steering;
                steering.strikes = true;
                world.simulation->set_steering(steering);
                world.live(frame);
                for (const auto& report : world.simulation->take_hit_reports()) {
                    if (report.kind == simulation::HitReport::Kind::Damage && !report.critical) {
                        least = least == 0 ? report.amount : std::min(least, report.amount);
                    }
                }
            }
            return least;
        };
        const auto plain = least_damage(against_another);
        REQUIRE(plain > 0);
        // The armour of the Steam version takes up to one point off either.
        const auto doubled = least_damage(against_type);
        CHECK(doubled >= 2 * plain - 1);
        CHECK(doubled <= 2 * plain + 2);
    }
}

TEST_CASE("an NPC that its script makes solid is in the way of others, and it faces where its script turns it") {
    constexpr std::uint8_t delays = 0x21;
    constexpr std::uint8_t collides = 0x78;
    constexpr std::uint8_t turns = 0x71;
    World world;
    world.start();
    auto kind = monster();
    kind.speed = 0;
    kind.flags = formats::MonsterRecord::Passable;
    const auto script = ScriptBuilder()
                            .then(delays, {1000})
                            .then(collides, {1})
                            .then(turns, {300})
                            .then(delays, {1000})
                            .then(collides, {0});
    const auto added = world.simulation->add_creature(creature_at(-2000, 0, 1), kind,
                                                      simulation::NpcScript(script.code, 0), world.actions);
    REQUIRE(added);
    const auto& actor = world.simulation->actors()[*added];
    const auto stands = [&] {
        return !world.simulation->obstacles()
                    .around(1, {50.0F, 1600.0F}, creature_at(-2000, 0, 0).position, 100.0F, 0.0F)
                    .empty();
    };
    world.live(0.5F);
    CHECK(actor.life.body().radius == 0.0F);
    CHECK(!stands());
    world.live(1.0F);
    CHECK(actor.life.body().radius > 0.0F);
    CHECK(stands());
    CHECK(actor.life.heading() == 300.0F);
    world.live(1.0F);
    CHECK(actor.life.body().radius == 0.0F);
    CHECK(!stands());
}

TEST_CASE("an NPC's script gives it hit points back, a few or all that it lacks") {
    constexpr std::uint8_t delays = 0x21;
    constexpr std::uint8_t changes_stat = 0x1C;
    constexpr std::int32_t itself = -2;
    constexpr std::int32_t hit_points = 1;
    World world;
    world.start();
    auto kind = monster();
    kind.speed = 0;
    kind.hit_points = {0, 0, 100};
    const auto script = ScriptBuilder()
                            .then(delays, {1000})
                            .then(changes_stat, {itself, hit_points, 5})
                            .then(delays, {1000})
                            .then(changes_stat, {itself, hit_points, 0});
    const auto added = world.simulation->add_creature(creature_at(-2000, 0, 1), kind,
                                                      simulation::NpcScript(script.code, 0), world.actions);
    REQUIRE(added);
    auto& actor = world.simulation->actors()[*added];
    const auto whole = actor.max_hit_points();
    REQUIRE(actor.be_hurt(60, false) == 60);
    world.live(0.5F);
    CHECK(actor.hit_points() == whole - 60);
    world.live(1.0F);
    CHECK(actor.hit_points() == whole - 55);
    world.live(1.0F);
    CHECK(actor.hit_points() == whole);
}

TEST_CASE("the attacks of the player hit the creature ahead until it is dead, which earns experience") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    World world;
    for (const std::size_t number : {action::stagger_medium, action::die}) {
        const auto animation = static_cast<std::uint8_t>(number);
        world.actions.actions[number].plays = {{PlaybackMode::Once, animation, animation, std::nullopt, 0.0F, 0.0F}};
    }
    world.start();
    data::ItemTable items;
    auto& fist = items.items.emplace_back();
    fist.reach = 1536;
    fist.damage = {0, 0, 4};
    world.simulation->set_combat_rules(rules::CombatRules(false), items);
    const auto character_rules = test_character_rules();
    world.simulation->set_growth_rules(rules::Growth(false, character_rules));
    const auto animations = lasting_second({0, 1, 9, 11, 12});
    auto place = creature_at(-2000, 0, 0).position;
    place.z += 1200.0F;
    // It looks down the z axis.
    world.simulation->set_player({30, place, 512.0F, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);
    data::Character character;
    character.hit_points = 20;
    character.attributes[data::Strength] = 25;
    character.attributes[data::Dexterity] = 60;
    character.attributes[data::Agility] = 20;

    auto kind = monster();
    kind.speed = 0;
    kind.experience = 70;
    kind.hit_points = {0, 0, 10};
    kind.blood = 1;
    // Attacks do not knock back this kind, so that it stays in reach.
    constexpr std::uint16_t immovable_kind = 500;
    const auto add = [&](const level::Creature& made) {
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
        REQUIRE(added);
        world.simulation->actors()[*added].start(animations, 300.0F, world.now);
        return *added;
    };
    auto firm = creature_at(-2000, 0, 1);
    firm.kind = immovable_kind;
    const auto ahead = add(firm);
    auto made = creature_at(-2000, 0, 2);
    made.position.z += 2400.0F;
    kind.hit_points = {0, 0, 1};
    const auto behind = add(made);
    const auto& actors = world.simulation->actors();

    const auto strike_for = [&](float seconds) {
        for (float left = seconds; left > frame / 2 && !actors[ahead].life.dead(); left -= frame) {
            simulation::Steering steering;
            steering.strikes = true;
            world.simulation->set_steering(steering);
            world.live(frame);
        }
    };
    // A player without a character hits nobody.
    strike_for(3.0F);
    CHECK(!actors[ahead].life.dead());

    player.character = &character;
    const double from = world.now;
    std::set<std::uint8_t> played;
    std::vector<simulation::Simulation::EffectLaunch> bled;
    while (!actors[ahead].life.dead()) {
        strike_for(frame);
        played.insert(played_by(actors[ahead].playing()));
        const auto effects = world.simulation->effect_launches();
        bled.insert(bled.end(), effects.begin(), effects.end());
        REQUIRE(world.now - from < 30.0);
    }
    CHECK(world.simulation->fighting().death);
    // Each hit takes 4 of the 10 hit points. The third hit lands after the attack delay of the second swing: 0.8
    // seconds for the first swing, 0.61 for one with this Agility, and 0.65 until it lands.
    CHECK(world.now - from >= 2.06 - 2.0 * double{frame});
    CHECK(played.contains(11));
    // Each hit shows the blood of the creature's kind, between the creature and the player. By the last hit the
    // creature has turned to the player.
    REQUIRE(bled.size() == 3);
    const auto& last = bled.back();
    const auto feet = actors[ahead].creature.position;
    CHECK(last.kind == 108);
    CHECK(last.creature == actors[ahead].creature.number);
    CHECK(last.from == feet + formats::Vec3{0.0F, 0.75F * actors[ahead].life.body_height(), 0.0F});
    CHECK(last.to.y == last.from.y);
    CHECK(last.to.x == doctest::Approx(last.from.x).epsilon(0.001));
    CHECK(last.to.z == doctest::Approx(last.from.z + 212.0F).epsilon(0.001));
    CHECK(character.experience == 70);
    CHECK(character.points == 70);
    CHECK(character.hit_points == 20);
    CHECK(!actors[behind].life.dead());

    // An equipped melee weapon replaces the fists: here one hit takes all 10 hit points.
    auto& sword = items.items.emplace_back();
    sword.category = data::ItemRecord::Weapon;
    sword.reach = 1536;
    sword.damage = {0, 0, 10};
    sword.flags = data::ItemRecord::HasStrikeEffect;
    sword.strike_effect = 85;
    sword.skill = 2;
    character.skills[2] = 1;
    character.carried.push_back({2, 1, true});
    kind.hit_points = {0, 0, 10};
    const auto next = add(creature_at(-2000, 0, 3));
    const double armed_from = world.now;
    std::set<int> shown;
    while (!world.simulation->actors()[next].life.dead()) {
        simulation::Steering steering;
        steering.strikes = true;
        world.simulation->set_steering(steering);
        world.live(frame);
        for (const auto& effect : world.simulation->effect_launches()) {
            CHECK(effect.creature == world.simulation->actors()[next].creature.number);
            shown.insert(effect.kind);
        }
        REQUIRE(world.now - armed_from < 5.0);
    }
    CHECK(world.now - armed_from < 1.6);
    CHECK(shown == std::set<int>{108, 125});
    CHECK(character.experience == 140);
    CHECK(world.simulation->take_notices() ==
          std::vector<Notice>{{.kind = Notice::Kind::Experience, .amount = 140}});
    // The hit gave 1 to 5 points of experience in the skill of the sword. The fists have no skill.
    REQUIRE(character.skill_experience.size() == 1);
    CHECK(character.skill_experience.at(2) >= 1);
    CHECK(character.skill_experience.at(2) <= 5);
    // The killing hit knocks the creature back, away from the player. The distance is half of the amount by which its
    // speed of 3072, plus 128 for each hit point, exceeds 480, the speed at which it stops.
    CHECK(world.simulation->actors()[ahead].creature.position == firm.position);
    world.live(2.0F);
    const auto lies_at = world.simulation->actors()[next].creature.position;
    CHECK(lies_at.x == doctest::Approx(firm.position.x).epsilon(0.001));
    CHECK(firm.position.z - lies_at.z == doctest::Approx((3072.0F + 1280.0F - 480.0F) / 2.0F).epsilon(0.03));
}

TEST_CASE("the second weapon of a pair deals the second hit of a move, a sweep meets what is in its arc, and a "
          "kick gives experience in Kung Fu") {
    World world;
    world.start();
    // 1 the empty hand, 2 and 3 two daggers.
    data::ItemTable items;
    items.items.resize(3);
    for (auto& item : items.items) {
        item.reach = 1536;
    }
    items.items[0].damage = {0, 0, 4};
    for (const std::size_t dagger : {1U, 2U}) {
        items.items[dagger].category = data::ItemRecord::Weapon;
        items.items[dagger].flags = data::ItemRecord::ShownOnCharacter;
        items.items[dagger].skill = 2;
    }
    items.items[1].damage = {0, 0, 3};
    items.items[2].damage = {0, 0, 5};
    const rules::CombatRules combat_rules(false);
    world.simulation->set_combat_rules(combat_rules, items);
    const auto character_rules = test_character_rules();
    world.simulation->set_growth_rules(rules::Growth(false, character_rules));
    const auto animations = lasting_second({0, 1, 9, 11, 12});
    data::Character character;
    character.hit_points = 1000;
    character.attributes[data::Strength] = 25;
    character.attributes[data::Dexterity] = 60;
    character.attributes[data::Agility] = 20;
    // The player looks down the z axis.
    constexpr float heading = 512.0F;
    auto place = creature_at(-2000, 0, 0).position;
    place.z += 1200.0F;

    // Attacks do not knock back this kind, so that it stays where it is.
    constexpr std::uint16_t immovable_kind = 500;
    auto kind = monster();
    kind.speed = 0;
    kind.hit_points = {0, 0, 10000};
    // A creature 1000 units from the player, `aside` units of angle from where the player looks.
    const auto add = [&](float aside, std::uint32_t object) {
        const float angle = (heading + aside) / 1024.0F * 2.0F * std::numbers::pi_v<float>;
        auto made = creature_at(-2000, 0, object);
        made.position = place + Vec3{std::sin(angle), 0.0F, std::cos(angle)} * 1000.0F;
        made.kind = immovable_kind;
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
        REQUIRE(added);
        world.simulation->actors()[*added].start(animations, 300.0F, world.now);
        return *added;
    };
    // What each creature loses in an update in which it loses anything, over `seconds` of clicking.
    const auto lost_over = [&](float seconds) {
        const auto& actors = world.simulation->actors();
        std::vector<std::set<int>> lost(actors.size());
        for (float left = seconds; left > frame / 2; left -= frame) {
            std::vector<std::int32_t> had;
            for (const auto& actor : actors) {
                had.push_back(actor.state().hit_points);
            }
            simulation::Steering steering;
            steering.strikes = true;
            world.simulation->set_steering(steering);
            world.live(frame);
            for (std::size_t i = 0; i < actors.size(); ++i) {
                if (const int loss = had[i] - actors[i].state().hit_points; loss > 0) {
                    lost[i].insert(loss);
                }
            }
        }
        return lost;
    };

    SUBCASE("a pair of daggers") {
        character.carried = {{2, 1, true}, {3, 1, true}};
        character.skills[2] = 5;
        const auto stance = rules::weapon_stance(character, items, combat_rules.skills().kung_fu);
        REQUIRE(stance == 3);
        world.simulation->set_player({30, place, heading, world.actions, stance});
        world.simulation->player()->start(animations, world.now);
        world.simulation->player()->character = &character;
        const auto ahead = add(0.0F, 1);
        const auto to_one_side = add(200.0F, 2);
        const auto to_other = add(-200.0F, 3);

        const auto lost = lost_over(15.0F);
        // The first dagger does 3 and the second 5. The move that ends the combo does twice that: it hits the
        // creature ahead with both, then sweeps the first dagger to one side and the second to the other.
        CHECK(lost[ahead].contains(3));
        CHECK(lost[ahead].contains(5));
        CHECK(lost[to_one_side] == std::set<int>{6});
        CHECK(lost[to_other] == std::set<int>{10});
    }
    SUBCASE("bare hands with Kung Fu") {
        character.skills[1] = 1;
        const auto stance = rules::weapon_stance(character, items, combat_rules.skills().kung_fu);
        REQUIRE(stance == 6);
        world.simulation->set_player({30, place, heading, world.actions, stance});
        world.simulation->player()->start(animations, world.now);
        world.simulation->player()->character = &character;
        const auto ahead = add(0.0F, 1);

        const auto lost = lost_over(6.0F);
        // A fist does 4, and Kung Fu of 1 adds 1 or 2 to each punch and kick.
        REQUIRE(!lost[ahead].empty());
        CHECK(*lost[ahead].begin() >= 5);
        REQUIRE(character.skill_experience.size() == 1);
        CHECK(character.skill_experience.contains(1));
    }
}

TEST_CASE("with the fix a melee hit that meets no creature breaks the prop in front") {
    World world;
    world.start();
    data::ItemTable items;
    items.items.resize(rules::empty_hand);
    items.items[rules::empty_hand - 1].reach = 1536;
    const rules::CombatRules combat_rules(false);
    world.simulation->set_combat_rules(combat_rules, items);
    const auto animations = lasting_second({0, 1, 9, 11, 12});
    data::Character character;
    character.hit_points = 1000;
    character.attributes[data::Dexterity] = 60;
    constexpr float heading = 512.0F;
    auto place = creature_at(-2000, 0, 0).position;
    place.z += 1200.0F;
    world.simulation->set_player({30, place, heading, world.actions});
    world.simulation->player()->start(animations, world.now);
    world.simulation->player()->character = &character;

    const auto pieces = wall();
    const auto add_crate = [&](std::uint32_t object, float aside, float away) {
        const float angle = (heading + aside) / 1024.0F * 2.0F * std::numbers::pi_v<float>;
        auto crate = world.prop(object, PropRecord::Breakable);
        crate.prop.position = place + Vec3{std::sin(angle), 0.0F, std::cos(angle)} * away;
        crate.kind.radius = 648.0F;
        crate.kind.height = 392.0F;
        crate.second_model = simulation::PropModel{&pieces, &world.animations, std::nullopt};
        world.simulation->add_props(std::vector{crate});
    };
    const auto broken_by_swing = [&] {
        simulation::Steering steering;
        steering.strikes = true;
        world.simulation->set_steering(steering);
        world.live(3.0F);
        return world.simulation->state().broken;
    };
    constexpr std::uint32_t crate = 1;

    SUBCASE("the nearest one in the arc, one for each hit") {
        constexpr std::uint32_t farther = 2;
        constexpr std::uint32_t behind = 3;
        add_crate(crate, 100.0F, 1200.0F);
        add_crate(farther, 0.0F, 2100.0F);
        add_crate(behind, 400.0F, 1000.0F);
        CHECK(broken_by_swing().empty());
        world.simulation->set_attacks_break_props(true);
        CHECK(broken_by_swing() == std::vector{crate});
        CHECK(broken_by_swing() == std::vector{crate, farther});
        CHECK(broken_by_swing() == std::vector{crate, farther});
    }
    SUBCASE("none out of reach") {
        world.simulation->set_attacks_break_props(true);
        add_crate(crate, 0.0F, 2600.0F);
        CHECK(broken_by_swing().empty());
    }
    SUBCASE("none when it hits a creature") {
        world.simulation->set_attacks_break_props(true);
        add_crate(crate, 0.0F, 1200.0F);
        auto kind = monster();
        kind.speed = 0;
        kind.hit_points = {0, 0, 10000};
        auto creature = creature_at(-2000, 0, 7);
        creature.position = place + Vec3{0.0F, 0.0F, -1000.0F};
        REQUIRE(world.simulation->add_creature(creature, kind, std::nullopt, world.actions));
        CHECK(broken_by_swing().empty());
    }
}

TEST_CASE("the radius of a creature's model is what it cuts corners by") {
    const auto place_with = [](float radius) {
        World world;
        world.start();
        auto& actor = world.add(creature_at(-200, 0, 1));
        const auto set = lasting_second({0, 1});
        actor.start(set, radius, world.now);
        world.live(6.0F);
        return actor.creature.position;
    };
    CHECK(place_with(100.0F) != place_with(1500.0F));
}

TEST_CASE("a creature has moved until somebody has seen to it, also when it turns or vanishes") {
    World world;
    world.start();
    auto& actor = world.add(creature_at(-200, 0, 1), ScriptBuilder().then(0x21, {3000}).then(0x22, {0}), 0);
    world.live(0.1F);
    CHECK(!actor.moved);
    actor.moved = true;
    world.live(0.1F);
    CHECK(actor.moved);
    actor.moved = false;
    const auto place = creature_at(-200, 0, 0).position;
    const auto stands = [&] {
        return !world.simulation->obstacles().around(1, {50.0F, 1600.0F}, place, 100.0F, 0.0F).empty();
    };
    CHECK(stands());
    world.live(3.5F);
    CHECK(actor.life.gone());
    CHECK(!actor.is_seen());
    CHECK(actor.moved);
    CHECK(!stands());

    auto& turns = world.add(creature_at(-1000, 0, 2), ScriptBuilder().then(0x5A, {256}), 0);
    world.live(1.0F);
    CHECK(turns.creature.position == creature_at(-1000, 0, 0).position);
    CHECK(turns.moved);
}

TEST_CASE("the areas of a level have the player character and the creatures that are not gone") {
    using formats::SceneBounds;
    World world;
    const auto feet = creature_at(-200, 0, 0).position;
    SceneBounds::Area area;
    area.level = static_cast<std::int16_t>(this_level);
    area.active = true;
    area.state = 3;
    // The middle of a creature is in it, its feet are not.
    area.min = feet + Vec3{-100.0F, 500.0F, -100.0F};
    area.max = feet + Vec3{100.0F, 1500.0F, 100.0F};
    area.watch = SceneBounds::Watch::NamedCreature;
    area.creature = {this_level * 100000 + 7};
    world.tables.bounds.areas.push_back(area);
    area.watch = SceneBounds::Watch::Player;
    area.state = 4;
    world.tables.bounds.areas.push_back(area);
    formats::SceneSpecials::Special special;
    special.kind = formats::SceneSpecials::Kind::CreaturesGone;
    special.active = true;
    special.values = {static_cast<std::int32_t>(this_level * 100000 + 7), 0, 0, 0};
    special.state = 5;
    world.tables.specials.specials = {special};
    world.start();
    const auto flag = [&](std::int16_t number) { return world.flags.get(segment, number); };

    world.add(creature_at(-200, 0, 7), ScriptBuilder().then(0x21, {1000}).then(0x22, {0}), 0);
    world.live(0.1F);
    CHECK(flag(3) == 1);
    CHECK(flag(4) == 0);
    CHECK(flag(5) == 0);
    world.player = simulation::target_at(feet);
    world.live(1.5F);
    CHECK(flag(3) == 0);
    CHECK(flag(4) == 1);
    CHECK(flag(5) == 1);
}

TEST_CASE("creatures go by the waypoints at the doors once those are open all the way") {
    World world;
    world.bsp.models.resize(2);
    world.bsp.models[1].head_nodes.fill(formats::LevelBsp::ClipNode::empty);
    world.waypoints = waypoints_at({{{-200, 64, 0}, {1}, 0x01}, {{-200, 64, 200}, {0}}});
    // It takes 2.8 s to open.
    const level::Door door{1, 0, level::Door::Kind::Sliding, 1, 320.0F, {}};
    world.start(level::MovingDoors(world.bsp, {door}, 0.0F));
    auto& simulation = *world.simulation;
    const auto& actor = world.add(creature_at(-200, 0, 1));
    const auto height = [&] { return simulation.obstacles().doors()[1].translation.y; };
    CHECK(height() == 0.0F);
    world.live(2.0F);
    CHECK(!simulation.has_moved_doors());
    simulation.open_doors(true);
    world.live(2.0F);
    CHECK(simulation.has_moved_doors());
    CHECK(height() > 200.0F);
    CHECK(height() < 320.0F);
    CHECK(actor.creature.position == creature_at(-200, 0, 0).position);
    world.live(4.0F);
    CHECK(height() == 320.0F);
    CHECK(actor.creature.position != creature_at(-200, 0, 0).position);
}

TEST_CASE("an event opens one door of a level and leaves the other, and creatures go by its waypoint then") {
    World world;
    world.bsp.models.resize(3);
    world.bsp.models[1].head_nodes.fill(formats::LevelBsp::ClipNode::empty);
    world.bsp.models[2].head_nodes.fill(formats::LevelBsp::ClipNode::empty);
    world.waypoints = waypoints_at({{{-200, 64, 0}, {1}, 0x01}, {{-200, 64, 200}, {0}}});
    world.scripts.events.push_back({"open",
                                    {},
                                    {},
                                    {{EventScripts::OpenDoor, true, {0, 1, 2, 3}, std::nullopt},
                                     {EventScripts::SetState, false, {4, 5}, std::nullopt}}});
    formats::SceneTriggers::Trigger trigger;
    trigger.event = "open";
    trigger.active = true;
    trigger.state = 9;
    // The door of id 4 at a speed of 8, which takes 1.4 s, and the first waypoint.
    trigger.arguments = {static_cast<std::int32_t>(this_level * 100000 + 4), 8, 100, 0, 7, 1};
    world.tables.triggers.triggers.push_back(trigger);
    const level::Door left{1, 3, level::Door::Kind::Sliding, 1, 320.0F, {}};
    const level::Door opened{2, 4, level::Door::Kind::Sliding, 1, 320.0F, {}};
    world.start(level::MovingDoors(world.bsp, {left, opened}, 0.0F));
    auto& simulation = *world.simulation;
    const auto& actor = world.add(creature_at(-200, 0, 1));
    const auto height = [&](std::size_t model) { return simulation.obstacles().doors()[model].translation.y; };

    world.flags.set(segment, 9, 1);
    world.live(1.0F);
    CHECK(height(2) > 150.0F);
    CHECK(height(2) < 320.0F);
    CHECK(world.flags.get(segment, 7) == 0);
    CHECK(actor.creature.position == creature_at(-200, 0, 0).position);
    world.live(4.0F);
    CHECK(height(2) == 320.0F);
    CHECK(height(1) == 0.0F);
    CHECK(world.flags.get(segment, 7) == 1);
    CHECK(actor.creature.position != creature_at(-200, 0, 0).position);
}

TEST_CASE("an event has a door loop for as long as a flag is set") {
    World world;
    world.bsp.models.resize(2);
    world.bsp.models[1].head_nodes.fill(formats::LevelBsp::ClipNode::empty);
    world.scripts.events.push_back(
        {"rotate", {}, {}, {{EventScripts::RotateDoor, true, {0, 1, 2, 3, 4}, std::nullopt}}});
    formats::SceneTriggers::Trigger trigger;
    trigger.event = "rotate";
    trigger.active = true;
    trigger.state = 9;
    trigger.condition = formats::SceneTriggers::Condition::Rising;
    // The door of id 4 towards open at a speed of 8, which takes 1.4 s, while flag 9 is set.
    trigger.arguments = {static_cast<std::int32_t>(this_level * 100000 + 4), 8, 9, 0, 0};
    world.tables.triggers.triggers.push_back(trigger);
    world.start(level::MovingDoors(world.bsp, {{1, 4, level::Door::Kind::Sliding, 1, 320.0F, {}}}, 0.0F));
    const auto height = [&] { return world.simulation->obstacles().doors()[1].translation.y; };

    world.flags.set(segment, 9, 1);
    world.live(1.0F);
    CHECK(height() > 150.0F);
    world.live(1.0F);
    CHECK(height() > 0.0F);
    CHECK(height() < 150.0F);
    world.flags.set(segment, 9, 0);
    world.live(0.2F);
    const float stopped_at = height();
    world.live(1.0F);
    CHECK(height() == stopped_at);
}

TEST_CASE("an event puts the creature that set it off elsewhere on its level") {
    World world;
    world.scripts.events.push_back({"go", {}, {}, {{EventScripts::MoveActor, false, {0, 1, 2, 3, 4}, std::nullopt}}});
    formats::SceneTriggers::Trigger trigger;
    trigger.event = "go";
    trigger.active = true;
    trigger.repeat = formats::SceneRepeat::Once;
    // Over the ground on the far side of the wall, and onto it.
    trigger.arguments = {static_cast<std::int32_t>(200 * units), static_cast<std::int32_t>(40 * units),
                         static_cast<std::int32_t>(100 * units), static_cast<std::int32_t>(this_level), 1};
    world.tables.triggers.triggers.push_back(trigger);
    formats::SceneBounds::Area area;
    area.level = static_cast<std::int16_t>(this_level);
    area.active = true;
    area.trigger = 1;
    area.watch = formats::SceneBounds::Watch::Creature;
    area.min = Vec3{-300.0F, -100.0F, -100.0F} * units;
    area.max = Vec3{-100.0F, 200.0F, 100.0F} * units;
    world.tables.bounds.areas.push_back(area);
    world.start();
    auto dormant = creature_at(-200, 0, 1);
    dormant.dormant = true;
    const auto& actor = world.add(dormant);
    world.live(0.2F);
    CHECK(actor.creature.position == creature_at(200, 100, 1).position);
}

TEST_CASE("an event has a creature lose no hit points, with a script or without, until another has it lose them") {
    constexpr std::int32_t id = this_level * 100000 + 9;
    const auto start = [](World& world, const data::SegmentState* events) {
        world.events.emplace(segment, world.tables, world.scripts, world.flags, events);
        world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors(), this_level, world.flags,
                                 &*world.events);
    };
    for (const bool scripted : {false, true}) {
        CAPTURE(scripted);
        World world;
        world.scripts.events.push_back({"hurt", {}, {}, {{EventScripts::SetCanBeHurt, false, {0, 1}, std::nullopt}}});
        for (const auto state : std::initializer_list<std::int16_t>{5, 6}) {
            world.waking(state, id);
            auto& trigger = world.tables.triggers.triggers.back();
            trigger.event = "hurt";
            trigger.arguments[1] = state == 5 ? 1 : 0;
        }
        const auto add = [&]() -> simulation::Actor& {
            return world.add(creature_at(-200, 0, 9), scripted ? std::optional(ScriptBuilder()) : std::nullopt);
        };
        start(world, nullptr);
        auto* actor = &add();
        CHECK(actor->life.can_be_hurt());

        SUBCASE("one that is well") {
            world.flags.set(segment, 5, 1);
            world.live(frame);
            CHECK(!actor->life.can_be_hurt());
            CHECK(actor->be_hurt(1000, true, false, false) == 0);

            const auto events = world.events->state();
            const auto level = world.simulation->state();
            start(world, &events);
            world.simulation->resume(level);
            actor = &add();
            CHECK(!actor->life.can_be_hurt());

            world.flags.set(segment, 6, 1);
            world.live(frame);
            CHECK(actor->life.can_be_hurt());
        }
        SUBCASE("one of stone stays as it is") {
            actor->life.status_effects.stone = true;
            world.flags.set(segment, 5, 1);
            world.live(frame);
            CHECK(actor->life.can_be_hurt());
        }
    }
}

TEST_CASE("a creature that has died in another level is not the one of that number here") {
    World world;
    formats::SceneSpecials::Special special;
    special.kind = formats::SceneSpecials::Kind::CreaturesGone;
    special.active = true;
    special.values = {static_cast<std::int32_t>(this_level * 100000 + 7), 0, 0, 0};
    special.state = 6;
    world.tables.specials.specials = {special};
    SUBCASE("here") {
        world.start();
        auto dead = creature_at(-200, 0, 7);
        dead.dead = true;
        world.simulation->add_creature(dead, monster(), std::nullopt, world.actions);
        world.live(frame);
        CHECK(world.flags.get(segment, 6) == 1);
    }
    SUBCASE("in another") {
        world.tables.specials.specials[0].values[0] = 300007;
        world.start();
        auto dead = creature_at(-200, 0, 7);
        dead.dead = true;
        world.simulation->add_creature(dead, monster(), std::nullopt, world.actions);
        world.live(frame);
        CHECK(world.flags.get(segment, 6) == 0);
    }
}

TEST_CASE("a switch that is used turns its prop where its record says so, and wakes whom its events do") {
    World world;
    world.add_switch(1, 7, formats::SceneSwitches::Switch::turns_prop);
    world.add_switch(2, 8, 0);
    world.waking(8, static_cast<std::int32_t>(this_level * 100000 + 9));
    world.start();
    auto& simulation = *world.simulation;
    auto sleeper = creature_at(-1000, 0, 9);
    sleeper.dormant = true;
    simulation.add_creature(sleeper, monster(), std::nullopt, world.actions);
    const model::AnimationSet none;
    auto still = world.prop(4);
    still.model.animations = &none;
    const std::vector given{still, world.prop(3), world.prop(1), world.prop(2)};
    CHECK(simulation.add_props(given) == std::vector<std::size_t>{1, 2, 3});
    const auto props = simulation.props();

    CHECK(simulation.can_use(1));
    CHECK(simulation.use(1, world.now));
    CHECK(props[1].on());
    CHECK(simulation.use(1, world.now));
    CHECK(!props[1].on());

    // The prop is already on, so switching it on does not play its turn-on animation again.
    props[1].turn(true, world.now);
    world.live(2.0F);
    CHECK(simulation.use(1, world.now));
    CHECK(played_by(props[1].playing()) == animation::on);

    CHECK(simulation.use(2, world.now));
    CHECK(!props[2].on());
    world.live(frame);
    CHECK(simulation.actors()[0].life.behaviour().mode != simulation::Behaviour::dormant);

    CHECK(!simulation.can_use(3));
    CHECK(!simulation.use(3, world.now));
    CHECK(!props[0].on());
}

TEST_CASE("a player uses a ladder of its segment, whose heights on the overworld count from its first prop") {
    constexpr std::uint32_t lower = 1, upper = 2, elsewhere = 3;
    constexpr float raised_by = 700.0F;
    World world;
    data::SceneRules rules;
    const auto ladder_of = [](std::size_t segment_number, std::vector<formats::SceneObjectId> props) {
        return data::Ladder{static_cast<std::uint8_t>(segment_number), std::move(props), {0, 0, 0}, {0, 5000, 0},
                            {0, 5000, 1000}};
    };
    rules.ladders = {ladder_of(0, {{lower}, {upper}}), ladder_of(segment, {{elsewhere}})};
    world.events.emplace(0, world.tables, world.scripts, world.flags);
    simulation::Simulation simulation([](const Vec3&, const simulation::Obstacles&) { return raised_by; },
                                      simulation::UnderWater(), world.flags, &*world.events);
    const model::AnimationSet none;
    for (const auto object : {upper, lower, elsewhere}) {
        auto made = world.prop(object);
        made.model.animations = &none;
        made.kind.radius = 512.0F;
        made.prop.position = {20000, object == upper ? raised_by + 2500.0F : raised_by, 0};
        simulation.add_prop(made, 0.0);
    }
    simulation.set_scene_rules(rules);
    CHECK(!simulation.can_use(lower));
    const auto stands_at = [&](const Vec3& place) { simulation.set_player({30, place, 0.0F, world.actions}); };
    stands_at({0, raised_by, 900});
    CHECK(simulation.can_use(lower));
    CHECK(simulation.can_use(upper));
    CHECK(!simulation.can_use(elsewhere));
    stands_at({0, raised_by, 1100});
    CHECK(!simulation.can_use(lower));
    CHECK(!simulation.use(lower, 0.0));

    stands_at({0, raised_by, 900});
    REQUIRE(simulation.use(upper, 0.0));
    const auto& movement = simulation.player()->movement;
    CHECK(movement.is_on_ladder());
    float highest = 0.0F;
    for (int i = 0; i < 240; ++i) {
        simulation.update(frame, static_cast<double>(i) * frame, std::nullopt);
        highest = std::max(highest, movement.feet().y);
    }
    CHECK(highest == doctest::Approx(raised_by + 5000.0F).epsilon(0.001));
}

TEST_CASE("nobody uses what an event or the level has made unusable") {
    constexpr std::int32_t first = this_level * 100000;
    World world;
    world.add_switch(1, 7, formats::SceneSwitches::Switch::turns_prop);
    world.add_switch(2, 8, formats::SceneSwitches::Switch::turns_prop);
    world.on_change(9, EventScripts::SetUsable, {first + 1, 0});
    world.on_change(9, EventScripts::SetUsable, {first + 2, 1});
    world.start();
    auto& simulation = *world.simulation;
    auto second = world.prop(2);
    second.prop.unusable = true;
    simulation.add_props(std::vector{world.prop(1), second});
    CHECK(simulation.can_use(1));
    CHECK(!simulation.can_use(2));
    CHECK(!simulation.use(2, world.now));
    CHECK(!simulation.props()[1].on());
    world.flags.set(segment, 9, 1);
    world.live(frame);
    CHECK(!simulation.can_use(1));
    CHECK(!simulation.use(1, world.now));
    CHECK(simulation.can_use(2));
    CHECK(simulation.use(2, world.now));
}

TEST_CASE("a prop that events move is in the way where it is now, and goes there as soon as it is made") {
    constexpr std::int32_t first = this_level * 100000;
    World world;
    world.on_change(9, EventScripts::SwapProps, {first + 1, first + 2});
    world.start();
    const model::AnimationSet none;
    auto near = world.prop(1);
    auto far = world.prop(2, PropRecord::Passable);
    near.model.animations = far.model.animations = &none;
    near.model.sphere = level::BoundingSphere{{10, 0, 0}, 5};
    far.prop.position = {1600, 0, 0};
    far.prop.transform = model::world_transform(far.prop.position, {}, 1.0F);
    world.simulation->add_props(std::vector{near, far});
    REQUIRE(world.simulation->props().size() == 2);
    const auto at_first = wall_begins(world.simulation->obstacles());
    REQUIRE(at_first);
    world.flags.set(segment, 9, 1);
    world.live(frame);
    CHECK(wall_begins(world.simulation->obstacles()) == doctest::Approx(*at_first + 1600.0F));
    CHECK(world.simulation->props()[0].prop().position == formats::Vec3{1600, 0, 0});
    CHECK(world.simulation->props()[1].prop().position == formats::Vec3{});
    CHECK(world.simulation->props()[0].shown().sphere->centre == formats::Vec3{110, 0, 0});
    const auto moved = world.simulation->walked_props();
    CHECK(std::vector(moved.begin(), moved.end()) == std::vector<std::uint32_t>{1, 2});

    const auto state = world.events->state();
    world.simulation.reset();
    world.events.emplace(segment, world.tables, world.scripts, world.flags, &state);
    world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors{}, this_level, world.flags, &*world.events);
    world.simulation->add_props(std::vector{near, far});
    world.simulation->settle(0.0);
    CHECK(wall_begins(world.simulation->obstacles()) == doctest::Approx(*at_first + 1600.0F));
}

TEST_CASE("a prop that an event takes out of the way stops nobody, and the scene learns of a prop that fades") {
    constexpr std::int32_t first = this_level * 100000;
    World world;
    world.on_change(9, EventScripts::ChangeProp, {first + 1, 8, 0, 0});
    world.on_change(9, EventScripts::ChangeProp, {first + 1, 7, 255, 0});
    world.start();
    const model::AnimationSet none;
    auto ward = world.prop(1);
    ward.model.animations = &none;
    // The kind of prop that is made at a transparency of 255.
    auto door = world.prop(2, PropRecord::Passable);
    door.model.animations = &none;
    door.prop.kind = 359;
    world.simulation->add_props(std::vector{ward, door});
    REQUIRE(world.simulation->props().size() == 1);
    REQUIRE(wall_begins(world.simulation->obstacles()));
    CHECK(world.simulation->take_changed_props() == std::vector<std::uint32_t>{2});
    CHECK(world.simulation->prop_transparency(2) == simulation::SceneEvents::not_drawn);

    world.flags.set(segment, 9, 1);
    world.live(1.0F);
    CHECK(!wall_begins(world.simulation->obstacles()));
    CHECK(world.simulation->is_prop_passable(1));
    CHECK(world.simulation->prop_transparency(1) == doctest::Approx(64.0F).epsilon(0.05));
    CHECK(std::ranges::count(world.simulation->take_changed_props(), 1U) > 0);

    const auto state = world.events->state();
    world.simulation.reset();
    world.events.emplace(segment, world.tables, world.scripts, world.flags, &state);
    world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors{}, this_level, world.flags, &*world.events);
    world.simulation->add_props(std::vector{ward, door});
    world.simulation->settle(0.0);
    CHECK(!wall_begins(world.simulation->obstacles()));
    const auto changed = world.simulation->take_changed_props();
    CHECK(std::set(changed.begin(), changed.end()) == std::set<std::uint32_t>{1, 2});
}

TEST_CASE("a prop that spins while its flag is set stops before a quarter turn, opens, launches and shuts again") {
    World world;
    world.start();
    data::SceneRules rules;
    // It spins for half a second at up to 512 units of angle a second, and is open for a second.
    rules.spinners = {{static_cast<std::uint8_t>(segment), {this_level * 100000 + 1}, 9, 30, 41, 0, 500, 0, 1000,
                       512.0F, {1, 0, 0}}};
    const std::vector<std::string> sockets{"", "bone"};
    world.simulation->set_scene_rules(rules, segment, sockets);
    world.simulation->add_props(std::vector{world.prop(1)});
    const auto& spinner = world.simulation->props()[0];
    const auto heading = [&] { return spinner.prop().angles.y; };

    world.live(1.0F);
    CHECK(heading() == 0.0F);
    CHECK(!world.simulation->is_usable(1));

    world.flags.set(segment, 9, 1);
    world.live(0.4F);
    CHECK(heading() > 0.0F);
    CHECK(!spinner.on());
    CHECK(!world.simulation->walked_props().empty());
    for (int frames = 0; frames < 600 && !spinner.on(); ++frames) {
        world.live(frame);
    }
    REQUIRE(spinner.on());
    CHECK(world.simulation->is_usable(1));
    const float stopped_at = heading();
    const float left_to_quarter = 256.0F - std::fmod(stopped_at, 256.0F);
    CHECK(left_to_quarter <= 256.0F * frame + 1.0F);
    CHECK(std::ranges::count(world.simulation->take_sounds(), 41, &simulation::Simulation::SoundStart::number) == 1);
    world.live(frame);
    const auto launches = world.simulation->effect_launches();
    REQUIRE(launches.size() == 1);
    CHECK(launches[0].kind == 30);
    // A quarter turn round from where the prop looks, 2,048 units away.
    const float towards = (stopped_at + 256.0F) * std::numbers::pi_v<float> / 512.0F;
    CHECK((launches[0].to - launches[0].from).x == doctest::Approx(2048.0F * std::sin(towards)).epsilon(0.001));
    CHECK((launches[0].to - launches[0].from).z == doctest::Approx(2048.0F * std::cos(towards)).epsilon(0.001));
    CHECK(heading() == stopped_at);

    const auto state = world.simulation->state();
    REQUIRE(state.spinners.size() == 1);
    CHECK(state.spinners[0].is_open);
    world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors{}, this_level, world.flags, &*world.events);
    world.simulation->set_scene_rules(rules, segment, sockets);
    world.simulation->resume(state);
    world.simulation->add_props(std::vector{world.prop(1)});
    world.live(frame);
    const auto& resumed = world.simulation->props()[0];
    CHECK(resumed.on());
    CHECK(resumed.prop().angles.y == stopped_at);

    world.live(1.1F);
    CHECK(!resumed.on());
    CHECK(!world.simulation->is_usable(1));
    world.flags.set(segment, 9, 0);
    const float left_at = resumed.prop().angles.y;
    world.live(0.5F);
    CHECK(resumed.prop().angles.y == left_at);
}

TEST_CASE("a force area carries a player to its waypoint, and another throws it there, also after a load") {
    using Kind = data::ForceArea::Kind;
    World world;
    world.start();
    data::SceneRules rules;
    const auto here = static_cast<std::uint8_t>(segment);
    // Waypoint 100 is at (-3200, 1024, 0) and waypoint 101 at (-3200, 1024, 3200).
    rules.force_areas = {
        {here, this_level, Kind::Carry, {-9000.0F, -100.0F, -500.0F}, {-6000.0F, 4000.0F, 500.0F}, 100, 0, 4096.0F},
        {here, this_level, Kind::Throw, {-9000.0F, -100.0F, 3500.0F}, {-7000.0F, 4000.0F, 4500.0F}, 101, 77, 8192.0F}};
    world.simulation->set_scene_rules(rules, segment);
    const auto player_at = [&](float z) -> simulation::PlayerCharacter& {
        world.simulation->set_player({30, creature_at(-500, z, 0).position, 0.0F, world.actions});
        return *world.simulation->player();
    };
    simulation::Steering steering;
    steering.back = true;
    world.simulation->set_steering(steering);
    auto& carried = player_at(0);
    world.live(0.2F);
    CHECK(carried.movement.feet().x == doctest::Approx(-8000.0F + 0.2F * 4096.0F).epsilon(0.01));
    CHECK(carried.movement.is_airborne());
    CHECK(carried.movement.motion() == simulation::PlayerMovement::Motion::Stands);
    world.simulation->set_steering({});
    world.live(1.0F);
    CHECK(carried.movement.feet().x > -6000.0F);
    CHECK(!carried.movement.is_airborne());

    const auto& thrown = player_at(250);
    world.simulation->take_sounds();
    world.live(0.2F);
    CHECK(std::ranges::count(world.simulation->take_sounds(), 77, &simulation::Simulation::SoundStart::number) == 1);
    // It has left the area, and is still on its way.
    const auto feet = thrown.movement.feet();
    CHECK(feet.x > -7000.0F);
    const auto state = world.simulation->state();
    CHECK(state.thrown_by == 1U);
    world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors{}, this_level, world.flags, &*world.events);
    world.simulation->set_scene_rules(rules, segment);
    world.simulation->resume(state);
    world.simulation->set_player({30, feet, 0.0F, world.actions});
    steering = {};
    steering.forward = true;
    world.simulation->set_steering(steering);
    const auto& landed = world.simulation->player()->movement;
    const auto from_waypoint = [&] { return std::hypot(landed.feet().x + 3200.0F, landed.feet().z - 3200.0F); };
    // The throw ends 1,024 before the waypoint with a push on to it, and the player cannot walk for a second.
    world.live(1.0F);
    CHECK(!world.simulation->state().thrown_by);
    CHECK(from_waypoint() < 1024.0F);
    CHECK(!landed.is_airborne());
    world.live(1.0F);
    CHECK(from_waypoint() > 1024.0F);
}

TEST_CASE("force areas cut a jump short, whirl a player out, pull a swimmer under and push a player away, but "
          "not a dead one") {
    using Kind = data::ForceArea::Kind;
    const auto actions = table_of_actions();
    simulation::WorldFlags flags;
    // Flat ground, and water 2,000 deep to the east.
    simulation::Simulation simulation(
        [](const Vec3&, const simulation::Obstacles&) { return 0.0F; },
        [](const Vec3& place) { return place.x > 140000.0F && place.y < 2000.0F; }, flags, nullptr);
    constexpr float z = 100000.0F;
    const Vec3 whirl{120000.0F, 0.0F, z};
    data::SceneRules rules;
    rules.force_areas = {
        {0, -1, Kind::Downdraft, {100000.0F, -100.0F, z - 1000.0F}, {102000.0F, 5000.0F, z + 1000.0F}},
        {0, -1, Kind::Whirl, {116000.0F, -100.0F, z - 4000.0F}, {124000.0F, 5000.0F, z + 4000.0F}, 0, 0, 512.0F,
         3000.0F},
        {0, -1, Kind::Pull, {141000.0F, -9000.0F, z - 9000.0F}, {160000.0F, 9000.0F, z + 9000.0F}, 0, 0, 1024.0F,
         0.0F, {150000.0F, -8192.0F, z}},
        {0, -1, Kind::Repel, {70000.0F, -100.0F, z - 9000.0F}, {90000.0F, 5000.0F, z + 9000.0F}, 0, 0, 2048.0F,
         5000.0F, {80000.0F, 0.0F, z}}};
    simulation.set_scene_rules(rules);
    double now = 0.0;
    const auto live = [&](float seconds) {
        for (float left = seconds; left > frame / 2; left -= frame) {
            now += frame;
            simulation.update(frame, now, std::nullopt);
        }
    };
    const auto player_at = [&](const Vec3& feet) -> simulation::PlayerMovement& {
        simulation.set_player({30, feet, 0.0F, actions});
        return simulation.player()->movement;
    };
    const auto jump_height = [&](const Vec3& from) {
        const auto& player = player_at(from);
        simulation::Steering steering;
        steering.jumps = true;
        simulation.set_steering(steering);
        float highest = 0.0F;
        do {
            live(frame);
            highest = std::max(highest, player.feet().y);
        } while (player.is_airborne());
        return highest;
    };
    // The time in the air runs 3 times as fast in the Collector's Edition, and 5 times as fast in Steam.
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        simulation.set_rulesets({.steam_movement = steam});
        const float left = jump_height({101000.0F, 0.0F, z}) / jump_height({101000.0F, 0.0F, z + 5000.0F});
        CHECK(left < (steam ? 0.3F : 0.45F));
        CHECK(left > 0.15F);
    }

    const auto from_whirl = [&](const simulation::PlayerMovement& player) {
        return std::hypot(player.feet().x - whirl.x, player.feet().z - whirl.z);
    };
    const auto& whirled = player_at({121000.0F, 0.0F, z});
    live(0.5F);
    CHECK(from_whirl(whirled) > 1500.0F);
    CHECK(std::abs(whirled.feet().z - z) > 300.0F);
    CHECK(whirled.heading() > 0.0F);
    live(3.0F);
    CHECK(from_whirl(whirled) >= 3000.0F);

    data::Character dead;
    dead.hit_points = 0;
    const auto& corpse = player_at({121000.0F, 0.0F, z});
    simulation.player()->character = &dead;
    live(0.5F);
    CHECK(from_whirl(corpse) == doctest::Approx(1000.0F));

    const auto& pushed = player_at({81000.0F, 0.0F, z});
    live(1.0F);
    CHECK(pushed.feet().x > 82500.0F);
    live(5.0F);
    CHECK(pushed.feet().x > 84500.0F);
    CHECK(pushed.feet().x < 85000.0F);

    const auto& pulled = player_at({145000.0F, 1000.0F, z + 3000.0F});
    live(3.0F);
    // A swimmer at rest floats with its feet far over the ground.
    CHECK(pulled.feet().y < 100.0F);
    CHECK(std::hypot(pulled.feet().x - 150000.0F, pulled.feet().z - z) < 5500.0F);
    CHECK(simulation.state().pull_seconds == doctest::Approx(3.0F));
}

TEST_CASE("an isle of shadow that goes round a point carries the player who stands on it") {
    constexpr std::int32_t first = this_level * 100000;
    constexpr Vec3 centre{-4000, 160, 0};
    const auto is_carried = [&](std::uint16_t kind) {
        World world;
        world.drawable = platform();
        const model::AnimationSet none;
        // A quarter of a turn a second.
        world.on_change(9, EventScripts::CircleProp, {first + 1, -4000, 160, 0, this_level, 256, 500, 0});
        world.start();
        auto isle = world.prop(1);
        isle.model.animations = &none;
        isle.prop.kind = kind;
        isle.prop.position = centre + Vec3{0, 0, 500};
        isle.prop.transform = model::world_transform(isle.prop.position, {}, 1.0F);
        world.simulation->add_props(std::vector{isle});
        world.simulation->set_player({30, isle.prop.position + Vec3{50, 0, 30}, 0.0F, world.actions});
        world.live(0.5F);
        CHECK(world.simulation->player()->movement.feet().y == doctest::Approx(160.0F));
        world.flags.set(segment, 9, 1);
        world.live(1.0F);
        const auto& prop = world.simulation->props()[0].prop();
        CHECK(length(prop.position - (centre + Vec3{500, 0, 0})) < 30.0F);
        CHECK(prop.angles.x == (kind == 285 ? 0.0F : prop.angles.y));
        return length(world.simulation->player()->movement.feet() - (prop.position + Vec3{50, 0, 30})) < 1.0F;
    };
    CHECK(is_carried(285));
    CHECK(!is_carried(284));
}

TEST_CASE("a doorway whose door moves is cleared of everybody, and a wall holds who is pushed out of it") {
    constexpr std::int32_t first = this_level * 100000;
    World world;
    // The door goes on moving for as long as flag 8 is set.
    world.flags.set(segment, 8, 1);
    world.on_change(9, EventScripts::RotateDoor, {first + 1, 10, 8, 0, 0});
    world.on_change(0, EventScripts::PushOut, {first + 1, 1, 100000, 1});
    formats::SceneBounds::Area doorway;
    doorway.level = this_level;
    doorway.active = true;
    doorway.watch = formats::SceneBounds::Watch::Creature;
    doorway.trigger = 2;
    doorway.min = {-2400, -1000, -5000};
    doorway.max = {0, 1000, 5000};
    world.tables.bounds.areas.push_back(doorway);
    world.start();
    auto stands = creature_at(-100, 0, 1);
    stands.dormant = true;
    // The wall begins at -160.
    auto by_wall = creature_at(-30, 0, 2);
    by_wall.dormant = true;
    world.add(stands);
    world.add(by_wall);
    world.simulation->set_player({30, creature_at(-90, 200, 0).position, 0.0F, world.actions});
    world.live(2.0F * frame);
    CHECK(world.simulation->actors()[0].creature.position.x == -1600.0F);
    world.flags.set(segment, 9, 1);
    world.live(3.0F * frame);
    CHECK(world.simulation->actors()[0].creature.position.x == doctest::Approx(-2400.0F));
    CHECK(world.simulation->player()->movement.feet().x == doctest::Approx(-2400.0F));
    CHECK(world.simulation->actors()[1].creature.position.x > -480.0F);
    CHECK(world.simulation->actors()[1].creature.position.x < -160.0F);
}

TEST_CASE("a switch that an event sets leaves its prop at rest in the new position, without turning there") {
    World world;
    world.animations = sliding({animation::off, animation::turning_on, animation::on, animation::turning_off});
    world.add_switch(1, 7, formats::SceneSwitches::Switch::turns_prop);
    world.start();
    auto& simulation = *world.simulation;
    simulation.add_props(std::vector{world.prop(1)});
    const auto& prop = simulation.props()[0];

    world.events->turn_switch(1, true);
    world.live(frame);
    CHECK(prop.on());
    CHECK(played_by(prop.playing()) == animation::on);
    world.events->turn_switch(1, false);
    world.live(2.0F * frame);
    CHECK(!prop.on());
    CHECK(prop.playing() == nullptr);

    CHECK(simulation.use(1, world.now));
    world.live(frame);
    CHECK(played_by(prop.playing()) == animation::turning_on);
    // The event of a lever may set its switch back at once.
    world.events->turn_switch(1, false);
    world.live(2.0F * frame);
    CHECK(prop.playing() == nullptr);
}

TEST_CASE("a container opens once, and another prop with a trap stays as it is") {
    World world;
    world.add_trap(1, 7);
    world.add_trap(2, 8);
    world.add_trap(3, 9);
    world.start();
    auto& simulation = *world.simulation;
    const auto chest = world.prop(1, PropRecord::Container);
    simulation.add_props(std::vector{chest, world.prop(2), world.prop(3, PropRecord::Container)});
    simulation.props()[2].turn(true, world.now);
    world.live(2.0F);
    CHECK(simulation.use(3, world.now));
    CHECK(played_by(simulation.props()[2].playing()) == animation::on);
    CHECK(simulation.use(1, world.now));
    CHECK(simulation.props()[0].on());
    CHECK(world.flags.get(segment, 7) == 1);
    CHECK(!simulation.can_use(1));
    CHECK(!simulation.use(1, world.now));
    CHECK(simulation.props()[0].on());

    CHECK(simulation.use(2, world.now));
    CHECK(world.flags.get(segment, 8) == 1);
    CHECK(!simulation.props()[1].on());
}

TEST_CASE("a container with a lock opens once the attempt at it has succeeded") {
    using Result = rules::LockAttempt::Outcome;
    World world;
    world.add_trap(1, 7);
    world.tables.traps.traps.back().effects = 1;
    world.tables.traps.traps.back().level = 3;
    world.start();
    auto& simulation = *world.simulation;
    simulation.add_props(std::vector{world.prop(1, PropRecord::Container)});

    CHECK_FALSE(simulation.take_attempt());
    CHECK(simulation.use(1, world.now));
    const auto attempt = simulation.take_attempt();
    REQUIRE(attempt);
    CHECK(attempt->effect == 0);
    CHECK(attempt->level == 3);
    CHECK_FALSE(simulation.take_attempt());
    simulation.conclude(*attempt, Result::Missed);
    world.live(frame);
    CHECK_FALSE(simulation.props()[0].on());
    CHECK(simulation.can_use(1));

    simulation.conclude(*attempt, Result::Solved);
    world.live(frame);
    CHECK(simulation.props()[0].on());
    CHECK(world.flags.get(segment, 7) == 1);
    CHECK_FALSE(simulation.can_use(1));
}

TEST_CASE("creatures collide with a prop that moves where it is now, and with none that is in pieces") {
    World world;
    world.start();
    auto& simulation = *world.simulation;
    auto& obstacles = simulation.obstacles();
    auto given = world.prop(1);

    SUBCASE("one that turns on") {
        simulation.add_props(std::vector{given});
        const auto at_first = wall_begins(obstacles);
        REQUIRE(at_first);
        CHECK(*at_first <= 0.0F);
        world.live(0.5F);
        CHECK(wall_begins(obstacles) == at_first);
        simulation.props()[0].turn(true, world.now);
        world.live(0.5F);
        const auto half_way = wall_begins(obstacles);
        REQUIRE(half_way);
        CHECK(*half_way > 1000.0F);
        CHECK(*half_way < 2000.0F);
        world.live(1.0F);
        CHECK(wall_begins(obstacles) == *at_first + 3000.0F);
        CHECK(played_by(simulation.props()[0].playing()) == animation::on);
        // Without a turn-off animation, the prop is back at once.
        simulation.props()[0].turn(false, world.now);
        CHECK(simulation.props()[0].playing() == nullptr);
        world.live(0.2F);
        CHECK(wall_begins(obstacles) == at_first);
    }
    SUBCASE("one that moves by itself and has nothing to turn") {
        auto swings = world.drawable;
        swings.animation = slide({0, 3000, 0});
        const model::AnimationSet none;
        given.model = {&swings, &none, std::nullopt};
        CHECK(simulation.add_props(std::vector{given}).size() == 1);
        CHECK(!simulation.props()[0].can_turn());
        world.live(0.5F);
        const auto far = wall_begins(obstacles);
        REQUIRE(far);
        CHECK(*far > 2000.0F);
        world.live(0.5F);
        CHECK(wall_begins(obstacles).value_or(3000.0F) < 1000.0F);
    }
    SUBCASE("one that moves by itself is not turned by its switch") {
        world.add_switch(1, 7, formats::SceneSwitches::Switch::turns_prop);
        world.start();
        auto swings = world.drawable;
        swings.animation = slide({0, 3000, 0});
        const model::AnimationSet none;
        given.model = {&swings, &none, std::nullopt};
        world.simulation->add_props(std::vector{given});
        CHECK(world.simulation->use(1, world.now));
        CHECK(!world.simulation->props()[0].on());
    }
    SUBCASE("one that never moves is none of the simulation's") {
        const model::AnimationSet none;
        given.model.animations = &none;
        CHECK(simulation.add_props(std::vector{given}).empty());
        CHECK(simulation.props().empty());
        CHECK(wall_begins(obstacles));
    }
    SUBCASE("one that breaks") {
        const auto pieces = wall();
        given.second_model = simulation::PropModel{&pieces, &world.animations, std::nullopt};
        simulation.add_props(std::vector{given});
        auto& prop = simulation.props()[0];
        CHECK(!prop.has_second_model());
        prop.turn(true, world.now);
        CHECK(prop.has_second_model());
        CHECK(prop.shown().drawable == &pieces);
        world.live(0.2F);
        CHECK(!wall_begins(obstacles));
        prop.turn(false, world.now);
        CHECK(prop.shown().drawable == &world.drawable);
        world.live(0.2F);
        CHECK(wall_begins(obstacles));
    }
}

TEST_CASE("the script of an NPC has a prop of its level talk and then be off again") {
    constexpr std::uint8_t animates_prop = 0x4C;
    constexpr std::uint8_t waits = 0x21;
    constexpr std::int32_t talks_long = 23;
    constexpr std::int32_t stays_off = 18;
    World world;
    world.animations = sliding({animation::off, animation::on, animation::talk_long});
    world.start();
    auto& simulation = *world.simulation;
    simulation.add_props(std::vector{world.prop(1), world.prop(3)});
    world.add(creature_at(-2000, 0, 2),
              ScriptBuilder()
                  .then(animates_prop, {1, this_level, talks_long})
                  // A prop of another level, a prop that is not there, and a number that is no action.
                  .then(animates_prop, {3, this_level + 1, talks_long})
                  .then(animates_prop, {4, this_level, talks_long})
                  .then(animates_prop, {3, this_level, 17})
                  .then(waits, {2000})
                  .then(animates_prop, {1, this_level, stays_off})
                  .then(waits, {30000}),
              0);
    world.live(0.5F);
    const auto props = simulation.props();
    CHECK(props[0].on());
    CHECK(played_by(props[0].playing()) == animation::talk_long);
    CHECK(!props[1].on());
    CHECK(props[1].playing() == nullptr);
    // The talk lasts a second, and the prop stays on after it.
    world.live(1.0F);
    CHECK(props[0].on());
    CHECK(played_by(props[0].playing()) == animation::on);
    world.live(1.0F);
    CHECK(!props[0].on());
}

TEST_CASE("the player breaks a prop with one swing, whose hit may be broken off, and it stays in pieces") {
    constexpr std::uint32_t crate = 1;
    constexpr std::uint32_t chest = 2;
    World world;
    world.actions.actions[action::strike].plays = {
        {data::ActionTable::PlaybackMode::Overlay, 10, 10, std::nullopt, 0.0F, 0.0F}};
    world.start();
    const auto pieces = wall();
    auto breaks = world.prop(crate, PropRecord::Breakable);
    breaks.kind.breaking = 1;
    breaks.prop.position = {100, 200, 300};
    breaks.second_model = simulation::PropModel{&pieces, &world.animations, std::nullopt};
    const std::vector given{breaks, world.prop(chest, PropRecord::Container)};
    world.simulation->add_props(given);
    const auto in_pieces = [&] { return world.simulation->props()[0].has_second_model(); };

    // There is no player to swing at it.
    CHECK(world.simulation->can_break(crate));
    CHECK(!world.simulation->can_break(chest));
    CHECK(!world.simulation->use(crate, world.now));

    const auto animations = lasting_second({0, 1, 10});
    world.simulation->set_player({30, creature_at(-2000, 0, 0).position, 512.0F, world.actions});
    auto& player = *world.simulation->player();
    player.start(animations, world.now);
    data::Character character;
    character.hit_points = 20;
    player.character = &character;
    CHECK(player.animations().contains(10));
    CHECK(!world.simulation->use(chest, world.now));

    // Damage interrupts the swing, but its attack delay goes on.
    CHECK(world.simulation->use(crate, world.now));
    world.live(0.1F);
    CHECK(!player.to_target().strikes);
    player.lose(5, rules::CombatRules(false));
    world.live(3.0F);
    CHECK(!in_pieces());

    CHECK(world.simulation->use(crate, world.now));
    world.live(0.3F);
    const auto* swing = player.playing().find(Playback::Role::Overlay);
    REQUIRE(swing != nullptr);
    CHECK(swing->number == 10);
    CHECK(!in_pieces());
    CHECK(world.simulation->effect_launches().empty());
    world.live(2.0F * frame);
    CHECK(in_pieces());
    REQUIRE(world.simulation->effect_launches().size() == 1);
    const auto& dust = world.simulation->effect_launches().front();
    CHECK(dust.kind == 113);
    CHECK(dust.from == Vec3{100, 200, 300});
    CHECK(dust.to == Vec3{100, 712, 300});
    const auto heard = world.simulation->take_sounds();
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].number == 585);
    CHECK(heard[0].from == dust.to);
    CHECK(!world.simulation->can_break(crate));
    CHECK(!world.simulation->use(crate, world.now));

    auto state = world.simulation->state();
    CHECK(state.broken == std::vector{crate});
    // Neither of these is a prop that breaks.
    state.broken.insert(state.broken.end(), {chest, 99});
    world.start();
    world.simulation->resume(state);
    world.simulation->add_props(given);
    world.simulation->settle(world.now);
    CHECK(in_pieces());
    CHECK(!world.simulation->props()[1].on());
    world.live(frame);
    CHECK(played_by(world.simulation->props()[0].playing()) == animation::on);
    CHECK(world.simulation->state().broken == std::vector{crate});
}

namespace {

struct WorldWithTreasure : World {
    enum : std::uint16_t { fist = 1, sword, key, potion, gold, altar, bomb, relic, all = relic };
    data::ItemTable items;
    data::ItemModelTable item_models;
    // The first record is that of the creature and the chest, and the records from 282 on are those of breakable
    // props.
    formats::RecordTable treasures = treasures_of(std::vector<TreasureEntries>(
        285, {{formats::TreasureRecord::Item, potion}, {formats::TreasureRecord::Gold, gold},
              {formats::TreasureRecord::Experience, 50}}));
    formats::RecordTable lists = treasure_lists_of({});
    data::CharacterRules character_rules = test_character_rules();
    data::Character character;
    model::AnimationSet moves = lasting_second({0, 1, 9, 10, 12});
    const Vec3 chest_at = creature_at(-2000, 0, 0).position;

    WorldWithTreasure() {
        using data::ItemRecord;
        items.items.resize(all);
        for (auto& item : items.items) {
            item.category = ItemRecord::Weapon;
            item.world_model = 1;
        }
        const auto item = [&](std::uint16_t number) -> ItemRecord& { return items.items[number - 1U]; };
        item(key).category = ItemRecord::Key;
        item(key).flags = ItemRecord::QuestItem;
        item(potion).category = ItemRecord::Potion;
        item(potion).flags = ItemRecord::Stackable;
        item(potion).quantity = 3;
        item(gold).category = ItemRecord::Gold;
        item(gold).value = 10;
        item(gold).quantity = 20;
        item(altar).flags = ItemRecord::NotPickable;
        item(bomb).flags = ItemRecord::ConsumedWhenPickedUp;
        item(relic).pickup_trigger = 0x8007;
        item_models.models = {{"", 0.0F}, {"thing.gr2", 1.0F}};
        character.hit_points = 20;
    }
    void begin(bool steam, const data::LevelState* state = nullptr) {
        const auto was = events ? std::optional(events->state()) : std::nullopt;
        simulation.reset();
        events.emplace(segment, tables, scripts, flags, was ? &*was : nullptr);
        simulation.emplace(bsp, waypoints, level::MovingDoors(), this_level, flags, &*events);
        simulation->set_combat_rules(rules::CombatRules(steam), items);
        simulation->set_growth_rules(rules::Growth(steam, character_rules));
        simulation->set_loot_rules({treasures, lists, items}, item_models);
        simulation->resume(state != nullptr ? *state : data::LevelState{});
        auto place = chest_at;
        place.z -= 1500.0F;
        simulation->set_player({30, place, 0.0F, actions});
        simulation->player()->start(moves, now);
        simulation->player()->character = &character;
    }
    std::vector<std::uint16_t> ground_items() const {
        std::vector<std::uint16_t> numbers;
        for (const auto& item : simulation->items().all()) {
            numbers.push_back(item.ground_item.item);
        }
        return numbers;
    }
    // Adds a creature that any touch of a door kills, with `sword` in its hand and `key` on its belt.
    simulation::Actor& add_victim() {
        auto victim = creature_at(-2000, 0, 1);
        victim.worn = {sword, key};
        victim.gear = {{sword, 1, std::uint8_t{3}}, {0, 1, std::nullopt}, {0, 2, std::uint8_t{4}}};
        auto kind = monster();
        kind.speed = 0;
        kind.hit_points = {0, 0, 1};
        kind.treasures = {1, 1};
        const auto added = simulation->add_creature(victim, kind, std::nullopt, actions);
        REQUIRE(added);
        return simulation->actors()[*added];
    }
};

} // namespace

TEST_CASE("what its script puts on an NPC is worn, drawn and in its hand, and falls when the script kills the NPC") {
    constexpr std::uint8_t delays = 0x21;
    constexpr std::uint8_t sets_greeting_range = 0x3D;
    constexpr std::uint8_t equips = 0x6A;
    constexpr std::uint8_t dies = 0x34;
    WorldWithTreasure world;
    const std::int32_t sword = world.sword;
    world.items.items[world.sword - 1U].reach = 700;
    world.begin(false);
    auto npc = creature_at(-2000, 0, 1);
    npc.worn = {world.fist};
    npc.weapon = world.fist;
    npc.put_away = {{world.sword, 1, std::uint8_t{3}}};
    auto kind = monster();
    kind.speed = 0;
    kind.chances.strike = 100;
    const auto script = ScriptBuilder()
                            .then(sets_greeting_range, {0})
                            .then(delays, {1000})
                            .then(equips, {sword, 1})
                            .then(delays, {1000})
                            .then(equips, {sword, 0})
                            .then(delays, {1000})
                            .then(equips, {sword, 1})
                            .then(dies);
    const auto added = world.simulation->add_creature(npc, kind, simulation::NpcScript(script.code, 0), world.actions,
                                                      &world.items.item(world.fist));
    REQUIRE(added);
    auto& actor = world.simulation->actors()[*added];
    const std::vector<std::uint16_t> bare{world.fist};
    world.live(0.5F);
    CHECK(actor.creature.worn == bare);
    CHECK(actor.creature.gear.empty());
    world.live(1.0F);
    CHECK(actor.creature.worn == std::vector<std::uint16_t>{world.fist, world.sword});
    CHECK(actor.creature.gear == std::vector<level::Attachment>{{world.sword, 1, std::uint8_t{3}}});
    CHECK(actor.creature.put_away.empty());
    CHECK(actor.creature.weapon == world.sword);
    CHECK(actor.creature.reach == 700.0F);
    CHECK(actor.weapon_item() == &world.items.item(world.sword));
    world.live(1.0F);
    CHECK(actor.creature.worn == bare);
    CHECK(actor.creature.gear.empty());
    CHECK(actor.creature.weapon == world.fist);
    CHECK(actor.weapon_item() == &world.items.item(world.fist));
    CHECK(world.ground_items().empty());
    world.live(1.0F);
    CHECK(actor.life.dead());
    CHECK(std::ranges::count(world.ground_items(), world.sword) == 1);
}

TEST_CASE("a container drops its treasure before it as it opens, where the player picks it up") {
    WorldWithTreasure world;
    world.add_trap(1, 7);
    world.tables.traps.traps.back().treasure = 1;
    world.begin(false);
    auto chest = world.prop(1, PropRecord::Container);
    chest.prop.position = world.chest_at;
    chest.prop.angles.y = 512.0F;
    chest.kind.sound = 522;
    const std::vector given{chest};
    world.simulation->add_props(given);
    CHECK(world.simulation->use(1, world.now));
    const auto heard = world.simulation->take_sounds();
    REQUIRE(heard.size() == 2);
    CHECK(heard[0].number == 522);
    CHECK(heard[1].number == 64);
    CHECK(heard[1].silent_beyond == 49152.0F);
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.potion, world.gold});
    CHECK(world.character.experience == 50);
    CHECK(world.simulation->take_notices() == std::vector<Notice>{{.kind = Notice::Kind::Experience, .amount = 50}});
    for (const auto& item : world.simulation->items().all()) {
        const auto offset = item.ground_item.position - world.chest_at;
        CHECK(item.ground_item.position.y == doctest::Approx(1.5));
        CHECK(offset.z < -400.0F);
        CHECK(std::hypot(offset.x, offset.z) == doctest::Approx(800.0).epsilon(0.15));
        CHECK(item.ground_item.emitter == level::blue_stars);
        CHECK(!item.seconds_left);
    }
    world.live(1.0F);

    // The drop is permanent, also when the player leaves and comes back.
    const auto left = world.simulation->state();
    CHECK(left.dropped.size() == 2);
    world.begin(false, &left);
    world.simulation->add_props(given);
    world.simulation->settle(world.now);
    CHECK(world.simulation->props()[0].on());
    CHECK(world.simulation->state().dropped == left.dropped);
    CHECK(!world.simulation->use(1, world.now));

    const auto potion_id = world.simulation->items().all()[0].id;
    CHECK(world.simulation->pick_up(potion_id));
    CHECK(world.character.carried == std::vector<data::Character::Carried>{{world.potion, 3, false}});
    CHECK(!world.simulation->pick_up(potion_id));
    CHECK(world.simulation->pick_up(world.simulation->items().all()[0].id));
    CHECK(world.character.gold >= 10);
    CHECK(world.character.carried.size() == 1);
    CHECK(world.simulation->take_notices() ==
          std::vector<Notice>{{.kind = Notice::Kind::Item, .item = {world.potion, 3, false}},
                              {.kind = Notice::Kind::Gold, .amount = world.character.gold}});
    CHECK(world.simulation->take_notices().empty());
    CHECK(world.simulation->state().dropped.empty());
}

TEST_CASE("what the pack of the Steam version has no room for lies beside the player, who can take it as it was") {
    WorldWithTreasure world;
    world.items.items[world.key - 1U].flags = 0;
    world.begin(true);
    world.character.give(world.sword, 119);
    world.character.give(world.potion, 7);
    world.live(frame);
    REQUIRE(world.character.carried.size() == 120);
    CHECK(world.ground_items().empty());

    // A stack grows in a full pack. A key and swords that something gives need a slot.
    world.character.give(world.potion, 1);
    world.character.give(world.key);
    world.character.give(world.sword, 2);
    world.live(frame);
    CHECK(world.character.carried.size() == 120);
    CHECK(world.character.carried.back().amount == 8);
    REQUIRE(world.ground_items() == std::vector<std::uint16_t>{world.key, world.sword});
    const auto swords = world.simulation->items().all()[1];
    CHECK(length(swords.ground_item.position - world.simulation->player()->movement.feet()) < 520.0F);
    CHECK(swords.seconds_left);
    using Told = std::vector<std::pair<Notice::Kind, std::int32_t>>;
    const auto told = [&] {
        Told kinds;
        for (const auto& notice : world.simulation->take_notices()) {
            kinds.emplace_back(notice.kind, notice.item.item);
        }
        return kinds;
    };
    CHECK(told() == Told{{Notice::Kind::PackFull, world.key}, {Notice::Kind::PackFull, world.sword}});

    CHECK(world.simulation->pick_up(swords.id));
    CHECK(told() == Told{{Notice::Kind::PackFull, world.sword}});
    REQUIRE(world.ground_items() == std::vector<std::uint16_t>{world.key, world.sword});
    world.character.carried.pop_back();
    const auto left = world.simulation->state();
    world.begin(true, &left);
    CHECK(world.simulation->pick_up(world.simulation->items().all()[1].id));
    // One of the two fits.
    CHECK(told() == Told{{Notice::Kind::PackFull, world.sword}});
    REQUIRE(world.ground_items() == std::vector<std::uint16_t>{world.key, world.sword});
    CHECK(world.simulation->items().all()[1].carried == data::Character::Carried{.item = world.sword});

    // What cannot lie on the ground stays with the player.
    world.items.items[world.relic - 1U].world_model = 0;
    world.character.give(world.relic);
    world.live(frame);
    CHECK(world.character.carried.back() == data::Character::Carried{.item = world.relic});
    CHECK(told().empty());
}

TEST_CASE("the player is told that a switch asks for a key, takes it, and gives back one that the pack has no room for") {
    WorldWithTreasure world;
    world.items.items[world.key - 1U].flags = 0;
    world.add_switch(1, 7, formats::SceneSwitches::ConsumesKey | formats::SceneSwitches::GivesKeyBack);
    world.tables.switches.switches.back().key = WorldWithTreasure::key;
    world.begin(true);
    world.character.give(world.sword, 119);
    const std::vector given{world.prop(1)};
    world.simulation->add_props(given);
    const auto text_after_use = [&] {
        world.simulation->use(1, world.now);
        world.live(frame);
        return world.simulation->take_notices();
    };
    const auto key_notices = [&](Notice::Kind kind) {
        return std::vector<Notice>{{.kind = kind, .item = {.item = world.key}}};
    };
    CHECK(text_after_use() == key_notices(Notice::Kind::KeyMissing));
    world.character.give(world.key);
    CHECK(text_after_use() == key_notices(Notice::Kind::KeyUsed));
    CHECK(!world.character.carries(world.key));
    world.character.give(world.sword);
    CHECK(text_after_use() == key_notices(Notice::Kind::PackFull));
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.key});
}

TEST_CASE("the player is told once of what an NPC gives it, or else that the pack is full") {
    constexpr std::uint8_t gives_item = 0x0C;
    constexpr std::uint8_t waits = 0x21;
    for (const bool full : {false, true}) {
        CAPTURE(full);
        WorldWithTreasure world;
        world.items.items[world.key - 1U].flags = 0;
        world.begin(true);
        world.character.give(world.sword, full ? 120 : 1);
        world.live(frame);
        const auto script = ScriptBuilder().then(gives_item, {WorldWithTreasure::key}).then(waits, {30000});
        REQUIRE(world.simulation->add_creature(creature_at(-2000, 0, 1), monster(),
                                               simulation::NpcScript(script.code, 0), world.actions));
        world.live(1.0F);
        CHECK(world.character.carries(world.key) == !full);
        CHECK(world.ground_items().empty() == !full);
        const auto kind = full ? Notice::Kind::PackFull : Notice::Kind::Item;
        CHECK(world.simulation->take_notices() == std::vector<Notice>{{.kind = kind, .item = {.item = world.key}}});
    }
}

TEST_CASE("a page that something gives a player of the Steam version goes to its book when it can learn it") {
    WorldWithTreasure world;
    auto& page = world.items.items[world.relic - 1U];
    page.category = data::ItemRecord::ArcaneSpell;
    page.flags = data::ItemRecord::Stackable;
    page.use_parameter = 9;
    data::SpellTable spells;
    spells.spells.push_back({.number = 9, .learned_at_level = 2});
    world.begin(true);
    world.simulation->set_spell_rules(spells, world.character_rules);
    world.character.skills[18] = 1;
    world.character.give(world.relic);
    world.live(frame);
    using Carried = data::Character::Carried;
    CHECK(world.character.carried == std::vector<Carried>{{.item = world.relic, .slot = data::PackSlot::Potions}});
    world.character.level = 2;
    world.character.give(world.relic);
    world.live(frame);
    CHECK(world.character.carried ==
          std::vector<Carried>{{.item = world.relic, .slot = data::PackSlot::Potions},
                               {.item = world.relic, .learned = true, .slot = data::PackSlot::ArcaneSpells}});
    world.character.give(world.relic);
    world.live(frame);
    CHECK(world.character.carried.front().amount == 2);
}

TEST_CASE("an NPC whose script drops an item has it lie beside them, where the player can take it") {
    constexpr std::uint8_t drops_item = 0x70;
    constexpr std::uint8_t waits = 0x21;
    WorldWithTreasure world;
    world.begin(false);
    const auto script =
        ScriptBuilder().then(drops_item, {0}).then(drops_item, {WorldWithTreasure::key}).then(waits, {30000});
    const auto character = creature_at(-2000, 0, 1);
    REQUIRE(world.simulation->add_creature(character, monster(), simulation::NpcScript(script.code, 0), world.actions));
    world.live(1.0F);
    REQUIRE(world.ground_items() == std::vector<std::uint16_t>{WorldWithTreasure::key});
    const auto& item = world.simulation->items().all()[0];
    const auto offset = item.ground_item.position - character.position;
    CHECK(std::hypot(offset.x, offset.z) < 520.0F);
    CHECK(!item.seconds_left);
    CHECK(world.simulation->pick_up(item.id));
    CHECK(world.character.carries(WorldWithTreasure::key));
}

TEST_CASE("an item that is attached to a prop lies at its bone, turned as the bone is, where the player can take it") {
    WorldWithTreasure world;
    formats::SceneTriggers::Trigger attaches;
    attaches.event = "attach";
    attaches.active = true;
    attaches.state = 7;
    attaches.arguments = {WorldWithTreasure::sword, this_level * 100000 + 1};
    world.tables.triggers.triggers = {attaches};
    world.scripts.events.push_back({"attach", {}, {}, {{formats::EventScripts::AttachItem, false, {0, 1}, {}}}});
    world.begin(false);
    auto pedestal = wall();
    constexpr float half = 0.70710678F;
    // A quarter of a turn about the upright axis of the model.
    pedestal.models.front().bones.push_back(
        {"GemBase", 0, {3, {100, 0, 300}, {0, 0, half, half}}, model::identity});
    auto given = world.prop(1);
    given.model.drawable = &pedestal;
    given.prop.position = world.chest_at;
    given.prop.angles = {0.0F, 128.0F, 0.0F};
    given.prop.transform = model::world_transform(given.prop.position, given.prop.angles, 2.0F);
    world.simulation->add_props(std::vector{given});
    world.live(frame);
    CHECK(world.ground_items().empty());
    world.flags.set(segment, 7, 1);
    world.live(frame);
    REQUIRE(world.ground_items() == std::vector<std::uint16_t>{WorldWithTreasure::sword});
    const auto& item = world.simulation->items().all()[0];
    const auto offset = item.ground_item.position - world.chest_at;
    CHECK(offset.y == doctest::Approx(600.0F));
    CHECK(std::hypot(offset.x, offset.z) == doctest::Approx(200.0F));
    const auto expected = model::world_transform(item.ground_item.position, {0.0F, 128.0F + 256.0F, 0.0F}, 1.0F);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(std::abs(item.ground_item.transform[i] - expected[i]) < 0.01F);
    }
    CHECK(!item.seconds_left);
    CHECK(world.simulation->can_be_picked_up(item));

    const auto left = world.simulation->state();
    REQUIRE(left.dropped.size() == 1);
    CHECK(left.dropped[0].angles == item.ground_item.angles);
    world.begin(false, &left);
    CHECK(world.simulation->items().all()[0].ground_item.angles == left.dropped[0].angles);
    CHECK(world.simulation->state().dropped == left.dropped);
    CHECK(world.simulation->pick_up(world.simulation->items().all()[0].id));
    CHECK(world.character.carries(WorldWithTreasure::sword));
}

TEST_CASE("the experience that an NPC's script gives is paid as that of a kill") {
    WorldWithTreasure world;
    world.begin(false);
    // It greets nobody, which would run the script again.
    world.add(creature_at(-2000, 0, 1),
              ScriptBuilder().then(sets_greeting_range, {0}).then(experience_opcode, {-1, 500}));
    world.live(1.0F);
    CHECK(world.character.experience == 500);
    CHECK(world.simulation->take_notices() == std::vector<Notice>{{.kind = Notice::Kind::Experience, .amount = 500}});
}

TEST_CASE("a prop that breaks drops what it held with stars over it") {
    WorldWithTreasure world;
    world.actions.actions[action::strike].plays = {
        {data::ActionTable::PlaybackMode::Overlay, 10, 10, std::nullopt, 0.0F, 0.0F}};
    world.items.items[WorldWithTreasure::potion - 1].quality = data::ItemRecord::rolled_quality;
    world.begin(true);
    const auto pieces = wall();
    auto crate = world.prop(1, PropRecord::Breakable);
    crate.kind.height = 200;
    crate.prop.position = world.chest_at;
    crate.second_model = simulation::PropModel{&pieces, &world.animations, std::nullopt};
    const std::vector given{crate};
    world.simulation->add_props(given);
    CHECK(world.simulation->use(1, world.now));
    CHECK(world.ground_items().empty());
    world.live(1.0F);
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.potion, world.gold});
    CHECK(std::ranges::count(world.simulation->take_sounds(), 64, &simulation::Simulation::SoundStart::number) == 1);
    CHECK(!world.simulation->items().all()[0].make);
    CHECK(world.character.experience == 0);
    for (const auto& item : world.simulation->items().all()) {
        CHECK(length(item.ground_item.position - world.chest_at) < 600.0F);
        CHECK(item.ground_item.position.y < 50.0F);
        CHECK(item.ground_item.emitter == level::blue_stars);
    }
}

TEST_CASE("what the player finds in the Steam release is made by the level of its lock or of whom it was on") {
    const auto roll_treasure = [](WorldWithTreasure& world) {
        for (auto& item : world.items.items) {
            item.quality = data::ItemRecord::rolled_quality;
            item.min_rolled_quality = 3;
        }
    };
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        // Opens a new chest of level 10, up to 200 times, until its item has a grade above 6.
        bool better = false;
        for (int i = 0; i < 200 && !better; ++i) {
            WorldWithTreasure world;
            roll_treasure(world);
            world.add_trap(1, 7);
            world.tables.traps.traps.back().treasure = 1;
            world.tables.traps.traps.back().level = 10;
            world.begin(steam);
            auto chest = world.prop(1, PropRecord::Container);
            chest.prop.position = world.chest_at;
            const std::vector given{chest};
            world.simulation->add_props(given);
            REQUIRE(world.simulation->use(1, world.now));
            const auto thing = world.simulation->items().all()[0];
            REQUIRE(thing.make.has_value() == steam);
            better = !steam || thing.make->grade > 6;
            if (!better) {
                continue;
            }
            const auto left = world.simulation->state();
            CHECK(left.dropped[0].make == thing.make);
            world.begin(steam, &left);
            CHECK(world.simulation->items().all()[0].make == thing.make);
            REQUIRE(world.simulation->pick_up(world.simulation->items().all()[0].id));
            const auto slot = steam ? std::optional<std::uint16_t>(data::PackSlot::Potions) : std::nullopt;
            const data::Character::Carried got{
                .item = world.potion, .amount = 3, .make = thing.make, .slot = slot, .identified = steam};
            CHECK(world.character.carried == std::vector{got});
        }
        CHECK(better);

        WorldWithTreasure world;
        roll_treasure(world);
        world.begin(steam);
        world.add_victim().crush(true);
        world.live(3.0F);
        if (steam) {
            auto& body = world.simulation->actors()[0];
            REQUIRE(world.simulation->take_from(body, 1));
        } else {
            REQUIRE(world.simulation->pick_up(world.simulation->items().all()[0].id));
        }
        REQUIRE(world.character.carried.size() == 1);
        CHECK(world.character.carried[0].item == world.sword);
        CHECK(world.character.carried[0].make.has_value() == steam);
    }
}

TEST_CASE("the dead of the Collector's Edition let fall what they held, and what they kept once they are gone") {
    WorldWithTreasure world;
    world.begin(false);
    auto& victim = world.add_victim();
    world.live(0.1F);
    CHECK(world.ground_items().empty());
    victim.crush(true);
    CHECK(!world.simulation->has_lost(world.simulation->actors()[0], 2));
    world.live(0.1F);
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.sword, world.potion, world.gold});
    CHECK(victim.holds.empty());
    CHECK(!victim.can_be_searched());
    CHECK(world.simulation->has_lost(victim, 1));
    for (const auto& item : world.simulation->items().all()) {
        const float apart = length(item.ground_item.position - world.chest_at);
        CHECK(apart > 200.0F);
        CHECK(apart < 520.0F);
        CHECK(!item.ground_item.emitter);
        CHECK(item.seconds_left == doctest::Approx(60.0).epsilon(0.01));
    }

    // The corpse is still there when the player comes back.
    world.live(2.0F);
    const auto left = world.simulation->state();
    world.begin(false, &left);
    world.add_victim();
    CHECK(world.simulation->has_lost(world.simulation->actors()[0], 1));
    CHECK(world.ground_items().size() == 3);
    world.live(3.5F);
    CHECK(world.simulation->actors()[0].life.gone());
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.sword, world.potion, world.gold, world.key});
    world.live(1.0F);
    CHECK(world.ground_items().size() == 4);
}

TEST_CASE("what a creature carried of its thefts falls with its treasure when it dies") {
    WorldWithTreasure world;
    world.begin(false);
    auto* thief = &world.add_victim();
    thief->holds = {world.bomb};
    world.live(0.1F);
    CHECK(!thief->life.dead());
    CHECK(world.ground_items().empty());
    thief->crush(true);
    world.live(0.1F);
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.sword, world.potion, world.gold, world.bomb});
    CHECK(thief->holds.empty());

    world.begin(true);
    thief = &world.add_victim();
    thief->holds = {world.bomb};
    thief->crush(true);
    world.live(0.1F);
    CHECK(thief->holds == std::vector<std::uint16_t>{world.key, world.sword, world.potion, world.gold, world.bomb});
}

TEST_CASE("the dead of the Steam Edition keep what they had on them until a player has taken all of it") {
    WorldWithTreasure world;
    world.begin(true);
    world.add_victim().crush(true);
    world.live(1.0F);
    auto* body = &world.simulation->actors()[0];
    const std::vector<std::uint16_t> had{world.key, world.sword, world.potion, world.gold};
    CHECK(world.ground_items().empty());
    CHECK(body->holds == had);
    CHECK(!world.simulation->has_lost(*body, 1));
    // A corpse cannot be searched while it is still falling.
    CHECK(!body->can_be_searched());
    CHECK(!world.simulation->take_from(*body, 0));
    world.live(30.0F, 0.5F);
    CHECK(body->is_seen());
    CHECK(body->can_be_searched());

    auto left = world.simulation->state();
    REQUIRE(left.creatures.size() == 1);
    CHECK(left.creatures[0].holds == had);
    left.creatures[0].holds.push_back(900);
    world.begin(true, &left);
    world.add_victim();
    body = &world.simulation->actors()[0];
    CHECK(body->holds == had);
    CHECK(!world.simulation->take_from(*body, 4));
    CHECK(world.simulation->take_from(*body, 1));
    CHECK(world.character.carries(world.sword));
    // The others stay in their places, in a saved game too.
    const std::vector<std::uint16_t> without_sword{world.key, 0, world.potion, world.gold};
    CHECK(body->holds == without_sword);
    CHECK(!world.simulation->take_from(*body, 1));
    left = world.simulation->state();
    world.begin(true, &left);
    world.add_victim();
    body = &world.simulation->actors()[0];
    CHECK(body->holds == without_sword);
    for (const std::size_t place : {0U, 2U, 3U}) {
        REQUIRE(world.simulation->take_from(*body, place));
    }
    CHECK(body->holds.empty());
    CHECK(world.character.carried.size() == 3);
    CHECK(world.character.gold >= 10);
    world.live(14.0F, 0.5F);
    CHECK(body->is_seen());
    world.live(2.0F, 0.5F);
    CHECK(!body->is_seen());
    CHECK(world.ground_items().empty());
}

TEST_CASE("an item that the level has is taken once, with what its trap and its trigger do") {
    WorldWithTreasure world;
    world.add_trap(5, 9);
    const auto placed = [&](std::uint16_t item, std::uint32_t object) {
        auto made = *level::ground_item(item, world.chest_at, {}, world.items, world.item_models).item;
        made.object = object;
        return made;
    };
    world.items.items[world.sword - 1U].pickup_trigger = 0x8002;
    const std::vector there{placed(world.relic, 5), placed(world.altar, 6), placed(world.bomb, 7),
                            placed(world.sword, 8)};
    world.begin(false);
    world.simulation->add_items(there);
    const auto id_of = [&](std::uint16_t item) {
        const auto all = world.simulation->items().all();
        const auto found = std::ranges::find(all, item, [](const auto& one) { return one.ground_item.item; });
        REQUIRE(found != all.end());
        return found->id;
    };
    const auto before = world.simulation->items().changes();
    CHECK(!world.simulation->pick_up(id_of(world.altar)));
    CHECK(world.simulation->items().changes() == before);
    CHECK(world.simulation->pick_up(id_of(world.relic)));
    CHECK(world.simulation->items().changes() != before);
    CHECK(world.flags.get(segment, 9) == 1);
    CHECK(world.flags.get(0, 37) == 1);
    CHECK(!world.events->encounters_on());
    CHECK(world.simulation->pick_up(id_of(world.sword)));
    CHECK(world.events->encounters_on() == true);
    // The bomb explodes, and nobody gets it.
    CHECK(!world.simulation->pick_up(id_of(world.bomb)));
    world.live(frame);
    REQUIRE(world.simulation->effect_launches().size() == 1);
    CHECK(world.simulation->effect_launches().front().kind == 102);
    CHECK(world.character.carried ==
          std::vector<data::Character::Carried>{{world.relic, 1, false}, {world.sword, 1, false}});

    const auto left = world.simulation->state();
    CHECK(left.taken == std::vector<std::uint32_t>{5, 8, 7});
    CHECK(left.dropped.empty());
    world.begin(false, &left);
    world.simulation->add_items(there);
    CHECK(world.ground_items() == std::vector<std::uint16_t>{world.altar});
    CHECK(world.simulation->state() == left);

    world.character.hit_points = 0;
    world.simulation->player()->lose(1, rules::CombatRules(false));
    CHECK(!world.simulation->pick_up(id_of(world.altar)));
}

TEST_CASE("an event moves an item that lies in the level, and keeps everybody from taking it") {
    constexpr std::int32_t first = this_level * 100000;
    WorldWithTreasure world;
    world.on_change(9, EventScripts::CircleProp, {first + 5, -4000, 160, 0, this_level, 0, 500, 256});
    world.on_change(10, EventScripts::SetUsable, {first + 5, 0});
    world.begin(false);
    auto item_on_ground =
        *level::ground_item(world.relic, world.chest_at, {0, 0, 7}, world.items, world.item_models).item;
    item_on_ground.object = 5;
    world.simulation->add_items(std::vector{item_on_ground});
    const auto& item = world.simulation->items().all().front();
    const auto changes = world.simulation->items().changes();
    world.flags.set(segment, 9, 1);
    world.live(2.0F * frame);
    CHECK(length(item.ground_item.position - Vec3{-3500, 160, 0}) < 0.01F);
    CHECK(item.ground_item.angles == Vec3{256, 256, 7});
    CHECK(length(level::world_position(item.ground_item.transform, {}) - item.ground_item.position) < 0.01F);
    CHECK(world.simulation->circles(5));
    CHECK(!world.simulation->circles(0));
    CHECK(world.simulation->items().changes() == changes);
    CHECK(world.simulation->can_be_picked_up(item));
    world.flags.set(segment, 10, 1);
    world.live(frame);
    CHECK(!world.simulation->can_be_picked_up(item));
}

TEST_CASE("what the player drops lies beside it, and is the same item when it is picked up again") {
    using Carried = data::Character::Carried;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        auto& record = world.items.items[world.sword - 1];
        record.durability = 100;
        record.quantity = 3;
        record.identify_level = 5;
        world.begin(steam);
        Carried worn_sword{.item = world.sword, .condition = 40, .spent = 1, .identified = false};
        if (steam) {
            worn_sword.make = data::ItemMake{2, 1, {{7, 3}}};
        }
        world.character.carried = {{world.potion, 5, false}, worn_sword, {world.key, 1, false}};
        const auto before = world.character.carried;
        CHECK(!world.simulation->drop_carried(0, 0));
        CHECK(!world.simulation->drop_carried(0, 6));
        CHECK(!world.simulation->drop_carried(1, 2));
        CHECK(!world.simulation->drop_carried(2, 1));
        CHECK(!world.simulation->drop_carried(3, 1));
        CHECK(world.character.carried == before);
        CHECK(world.ground_items().empty());

        REQUIRE(world.simulation->drop_carried(1, 1));
        CHECK(world.character.carried == std::vector<Carried>{before[0], before[2]});
        REQUIRE(world.ground_items() == std::vector<std::uint16_t>{world.sword});
        const auto& lies = world.simulation->items().all()[0];
        const auto offset = lies.ground_item.position - world.simulation->player()->movement.feet();
        const float distance = std::hypot(offset.x, offset.z);
        CHECK(distance > 250.0F);
        CHECK(distance < 520.0F);
        CHECK(lies.seconds_left == 60.0F);

        const auto left = world.simulation->state();
        world.begin(steam, &left);
        CHECK(world.simulation->state().dropped == left.dropped);
        REQUIRE(world.simulation->pick_up(world.simulation->items().all()[0].id));
        auto again = world.character.carried;
        for (auto& each : again) {
            CHECK(each.slot.has_value() == steam);
            each.slot.reset();
        }
        CHECK(again == std::vector<Carried>{before[0], before[2], worn_sword});

        // The Steam version drops the whole stack.
        REQUIRE(world.simulation->drop_carried(0, 1));
        CHECK(world.character.carried.size() == (steam ? 2 : 3));
        CHECK(world.simulation->pick_up(world.simulation->items().all()[0].id));
        CHECK(world.simulation->take_notices().back().item.amount == (steam ? 5 : 1));
        CHECK(world.character.carried.size() == 3);
        const auto stack = std::ranges::find(world.character.carried, world.potion, &Carried::item);
        REQUIRE(stack != world.character.carried.end());
        CHECK(stack->amount == 5);
    }
}

TEST_CASE("a second sword that the player finds is set aside, and one too many of those is lost") {
    using Carried = data::Character::Carried;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        world.begin(steam);
        world.character.carried = {{world.sword, 1, false}};
        const auto find_one = [&](std::uint16_t item) {
            world.character.carried.push_back({item, 1, false});
            REQUIRE(world.simulation->drop_carried(world.character.carried.size() - 1, 1));
            REQUIRE(world.simulation->pick_up(world.simulation->items().all()[0].id));
            const auto told = world.simulation->take_notices();
            REQUIRE(told.size() == 1);
            CHECK(told[0].item.item == item);
            return told[0].kind;
        };
        CHECK(find_one(world.sword) == Notice::Kind::Item);
        REQUIRE(world.character.carried.size() == 2);
        CHECK(world.character.carried[1].duplicate == !steam);
        if (!steam) {
            world.character.carried.resize(19, Carried{.item = world.sword, .duplicate = true});
            CHECK(find_one(world.sword) == Notice::Kind::Item);
            CHECK(world.character.carried.size() == 19);

            // One that is worth less than all that are set aside is lost itself.
            world.items.items[world.key - 1U].flags = 0;
            world.items.items[world.sword - 1U].value = 10;
            world.character.carried.push_back({world.key, 1, false});
            CHECK(find_one(world.key) == Notice::Kind::Discarded);
            CHECK(std::ranges::count(world.character.carried, world.key, &Carried::item) == 1);
            world.items.items[world.key - 1U].value = 20;
            CHECK(find_one(world.key) == Notice::Kind::Item);
            CHECK(std::ranges::count(world.character.carried, world.key, &Carried::item) == 2);
            CHECK(world.character.carried.size() == 20);
        }
    }

    // What a script gives is set aside with the next update.
    WorldWithTreasure world;
    world.begin(false);
    world.character.carried = {{world.sword, 2, false}};
    world.simulation->update(0.01F, 0.01, std::nullopt);
    CHECK(world.character.carried ==
          std::vector<Carried>{{world.sword, 1, false}, {.item = world.sword, .duplicate = true}});
}

TEST_CASE("the player drops nothing that would be lost, and nothing once it is dead") {
    WorldWithTreasure world;
    world.items.items[world.sword - 1].world_model = 0;
    world.begin(false);
    world.character.carried = {{world.sword, 1, false}, {world.potion, 1, false}};
    CHECK(!world.simulation->drop_carried(0, 1));
    world.simulation->player()->lose(1000, rules::CombatRules(false));
    CHECK(!world.simulation->drop_carried(1, 1));
    CHECK(world.character.carried.size() == 2);
    CHECK(world.ground_items().empty());
}

TEST_CASE("reagents that a player with Alchemy drops are more when it picks them up again") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        world.items.items[world.potion - 1].category = data::ItemRecord::Reagent;
        world.begin(steam);
        world.character.skills[37] = 100;
        world.character.carried = {{world.potion, 4, false}};
        REQUIRE(world.simulation->drop_carried(0, steam ? 1 : 4));
        CHECK(world.character.carried.empty());
        REQUIRE(world.simulation->pick_up(world.simulation->items().all()[0].id));
        REQUIRE(world.character.carried.size() == 1);
        CHECK((world.character.carried[0].amount > 4) == !steam);
    }
}

TEST_CASE("a player rests from identifying and mending as time passes") {
    WorldWithTreasure world;
    world.begin(false);
    world.character.identify_fatigue = world.character.repair_fatigue = {5};
    world.character.skills = {{21, 72}, {28, 143}};
    world.live(11.0F);
    CHECK(world.character.identify_fatigue.points == 3);
    CHECK(world.character.repair_fatigue.points == 3);
}

TEST_CASE("a find that needs it is unidentified, unless the player knows one like it") {
    using Carried = data::Character::Carried;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        for (const bool known : {false, true}) {
            CAPTURE(known);
            WorldWithTreasure world;
            for (const auto item : {world.sword, world.potion}) {
                world.items.items[item - 1U].identify_level = 5;
            }
            world.items.items[world.potion - 1].flags = 0;
            world.begin(steam);
            if (known) {
                world.character.carried = {{world.potion, 1, false}, {world.sword, 1, false}};
            }
            // On this body type nothing stays, so all of it falls beside the creature.
            auto& victim = world.add_victim();
            victim.creature.body_type = 53;
            victim.crush(true);
            world.live(0.5F);
            const auto pick_up = [&](std::uint16_t item) {
                const auto& all = world.simulation->items().all();
                const auto lies = std::ranges::find(all, item, [](const auto& each) { return each.ground_item.item; });
                REQUIRE(lies != all.end());
                REQUIRE(world.simulation->pick_up(lies->id));
                return std::ranges::all_of(world.character.carried, [&](const Carried& each) {
                    return each.item != item || each.identified;
                });
            };
            CHECK(pick_up(world.potion) == known);
            // In the Steam version only the treasure of a creature has to be identified, and not what it wore.
            CHECK(pick_up(world.sword) == (known || steam));
        }
    }
}

TEST_CASE("what lies there for a time goes once nobody is near, or at once when the player is far away") {
    data::ItemTable items;
    items.items.resize(2);
    items.items[1].flags = data::ItemRecord::NotPickable;
    simulation::GroundItems ground;
    const auto thing = [](std::uint16_t item) {
        level::GroundItem made;
        made.item = item;
        return made;
    };
    ground.drop({.ground_item = thing(1), .seconds_left = 5.0F});
    ground.drop({.ground_item = thing(2), .seconds_left = 5.0F});
    ground.drop({.ground_item = thing(1)});
    REQUIRE(ground.all().size() == 3);
    ground.pass_time(4.0F, Vec3{5000, 0, 0}, items);
    CHECK(ground.all().size() == 3);
    SUBCASE("one that nobody can have goes though they stand by it") {
        ground.pass_time(2.0F, Vec3{2000, 0, 0}, items);
        CHECK(ground.all().size() == 2);
        ground.pass_time(60.0F, Vec3{2000, 0, 0}, items);
        CHECK(ground.all().size() == 2);
        ground.pass_time(0.1F, Vec3{2100, 0, 0}, items);
        REQUIRE(ground.all().size() == 1);
        CHECK(!ground.all()[0].seconds_left);
    }
    SUBCASE("far away") {
        ground.pass_time(0.1F, Vec3{18500, 0, 0}, items);
        CHECK(ground.all().size() == 1);
    }
}

TEST_CASE("a prop can be turned if it has something to show for it") {
    World world;
    const model::AnimationSet none;
    auto made = world.prop(1);
    CHECK(simulation::ActiveProp(made).can_turn());
    for (const auto number : std::initializer_list<std::uint8_t>{animation::on, animation::turning_on}) {
        const auto one = sliding({number});
        made.model.animations = &one;
        CHECK(simulation::ActiveProp(made).can_turn());
    }
    const auto off = sliding({animation::off, animation::turning_off});
    made.model.animations = &off;
    CHECK(!simulation::ActiveProp(made).can_turn());

    made.model.animations = &none;
    made.second_model = simulation::PropModel{&world.drawable, &world.animations, std::nullopt};
    simulation::ActiveProp breaks(made);
    CHECK(breaks.can_turn());
    breaks.turn(true, 0.0);
    CHECK(breaks.playing() != nullptr);
    breaks.turn(false, 0.0);
    CHECK(breaks.playing() == nullptr);
}

TEST_CASE("a prop that moves while it is off goes on with that from when it was turned off") {
    World world;
    world.animations.animations[animation::off] = slide({0, 100, 0});
    simulation::ActiveProp prop(world.prop(1));
    prop.turn(true, 0.0);
    prop.turn(false, 5.3);
    prop.update(6.0);
    CHECK(played_by(prop.playing()) == animation::off);
    CHECK(prop.playing()->find(Playback::Role::Base)->started == 5.3);
}

TEST_CASE("a prop that has an animation to turn off plays it before it is back in its model's pose") {
    World world;
    world.animations = sliding({animation::off, animation::turning_on, animation::on, animation::turning_off});
    simulation::ActiveProp prop(world.prop(1));
    CHECK(prop.can_turn());
    CHECK(prop.playing() == nullptr);
    prop.turn(true, 0.0);
    REQUIRE(prop.playing() != nullptr);
    CHECK(prop.playing()->find(Playback::Role::Base)->number == animation::turning_on);
    prop.update(5.0);
    CHECK(prop.playing()->find(Playback::Role::Base)->number == animation::on);
    prop.turn(false, 5.0);
    prop.update(5.5);
    REQUIRE(prop.playing() != nullptr);
    CHECK(prop.playing()->find(Playback::Role::Base)->number == animation::turning_off);
    prop.update(6.5);
    CHECK(prop.playing() == nullptr);
    CHECK(!prop.on());
}

TEST_CASE("a long update is as many short ones") {
    const auto place_after = [](float at_once) {
        World world;
        world.start();
        world.simulation->add_creature(creature_at(-200, 0, 1), monster(), std::nullopt, world.actions);
        world.live(4.0F, at_once);
        return world.simulation->actors()[0].creature.position;
    };
    const auto short_ones = place_after(frame);
    const auto long_ones = place_after(1.0F);
    CHECK(std::hypot(short_ones.x + 200 * units, short_ones.z) > 1000.0F);
    CHECK(std::hypot(short_ones.x - long_ones.x, short_ones.z - long_ones.z) < 100.0F);
}

TEST_CASE("on the overworld the scene logic has the creatures by their numbers alone") {
    World world;
    world.waking(3, 9);
    world.events.emplace(0, world.tables, world.scripts, world.flags);
    simulation::Simulation simulation([](const Vec3&, const simulation::Obstacles&) { return 0.0F; }, {}, world.flags,
                                      &*world.events);
    auto sleeper = creature_at(-1000, 0, 9);
    sleeper.dormant = true;
    simulation.add_creature(sleeper, monster(), std::nullopt, world.actions);
    simulation.update(frame, 0.0, std::nullopt);
    CHECK(simulation.actors()[0].life.behaviour().mode == simulation::Behaviour::dormant);
    world.flags.set(0, 3, 1);
    simulation.update(frame, 0.1, std::nullopt);
    CHECK(simulation.actors()[0].life.behaviour().mode != simulation::Behaviour::dormant);
}

TEST_CASE("a prop of the overworld that turns is added as the events and the saved state have left it") {
    constexpr std::uint32_t chest = 1, lever = 2, crate = 3, post = 4;
    World world;
    world.add_trap(chest, 7);
    world.tables.traps.traps.back().object = {chest};
    world.add_switch(lever, 8, formats::SceneSwitches::Switch::turns_prop);
    world.tables.switches.switches.back().object = {lever};
    const auto pieces = wall();
    auto breaks = world.prop(crate, PropRecord::Breakable);
    breaks.second_model = simulation::PropModel{&pieces, &world.animations, std::nullopt};
    const model::AnimationSet none;
    auto still = world.prop(post);
    still.model.animations = &none;
    std::optional<simulation::Simulation> simulation;
    const auto start = [&](const data::SegmentState* events) {
        simulation.reset();
        world.events.emplace(0, world.tables, world.scripts, world.flags, events);
        simulation.emplace([](const Vec3&, const simulation::Obstacles&) { return 0.0F; }, simulation::UnderWater(),
                           world.flags, &*world.events);
    };
    start(nullptr);

    CHECK(!simulation->add_prop(still, 0.0));
    CHECK(simulation->props().empty());
    CHECK(!wall_begins(simulation->obstacles()));
    CHECK(simulation->add_prop(world.prop(chest, PropRecord::Container), 0.0));
    CHECK(simulation->add_prop(world.prop(lever), 0.0));
    CHECK(wall_begins(simulation->obstacles()));
    CHECK(!simulation->props()[0].on());
    CHECK(simulation->use(chest, 0.0));
    CHECK(simulation->use(lever, 0.0));
    CHECK(simulation->props()[0].on());
    CHECK(simulation->props()[1].on());

    const auto events = world.events->state();
    auto state = simulation->state();
    state.broken = {crate};
    start(&events);
    simulation->resume(state);
    CHECK(simulation->state().broken == std::vector{crate});
    CHECK(simulation->add_prop(breaks, 100.0));
    CHECK(simulation->props()[0].broken());
    CHECK(!wall_begins(simulation->obstacles()));
    CHECK(simulation->state().broken == std::vector{crate});
    CHECK(simulation->add_prop(world.prop(lever), 100.0));
    CHECK(simulation->add_prop(world.prop(chest, PropRecord::Container), 100.0));
    CHECK(simulation->props()[1].on());
    CHECK(simulation->props()[2].on());
    CHECK(!simulation->can_use(chest));
    simulation->update(frame, 100.0 + double{frame}, std::nullopt);
    CHECK(played_by(simulation->props()[2].playing()) == animation::on);
}

TEST_CASE("a level goes on from its state: its doors, its waypoints, and who lives or lies dead there") {
    World world;
    world.bsp.models.resize(3);
    world.bsp.models[1].head_nodes.fill(formats::LevelBsp::ClipNode::empty);
    world.bsp.models[2].head_nodes.fill(formats::LevelBsp::ClipNode::empty);
    world.scripts.events.push_back({"open",
                                    {},
                                    {},
                                    {{EventScripts::OpenDoor, true, {0, 1, 2, 3}, std::nullopt},
                                     {EventScripts::SetState, false, {4, 5}, std::nullopt}}});
    formats::SceneTriggers::Trigger trigger;
    trigger.event = "open";
    trigger.active = true;
    trigger.state = 9;
    // The door of id 4 at a speed of 8, which takes 1.4 s.
    trigger.arguments = {static_cast<std::int32_t>(this_level * 100000 + 4), 8, 100, 0, 7, 1};
    world.tables.triggers.triggers.push_back(trigger);
    const level::Door open{1, 3, level::Door::Kind::Sliding, 1, 320.0F, {}};
    const level::Door opening{2, 4, level::Door::Kind::Sliding, 1, 320.0F, {}};
    const auto doors = [&] { return level::MovingDoors(world.bsp, {open, opening}, 0.0F); };
    world.start(doors());
    CHECK(world.simulation->state().doors.empty());

    data::LevelState was;
    was.number = this_level;
    was.doors = {{3, 320.0F, {}}, {99, 1.0F, {}}};
    world.simulation->resume(was);
    world.add(creature_at(-200, 0, 1));
    world.add(creature_at(-200, 200, 2));
    world.flags.set(segment, 9, 1);
    world.live(0.7F);

    auto state = world.simulation->state();
    CHECK(state.number == this_level);
    REQUIRE(state.doors.size() == 2);
    CHECK(state.doors[0] == data::LevelState::Door{3, 320.0F, {}});
    REQUIRE(state.creatures.size() == 2);
    const float reached = state.doors[1].position;
    CHECK(reached > 50.0F);
    CHECK(reached < 320.0F);
    state.creatures[0].corpse_seconds = 0.0F;
    state.creatures[1].hit_points = 1;
    const auto place = state.creatures[1].position;

    const auto events = world.events->state();
    world.simulation.reset();
    world.events.emplace(segment, world.tables, world.scripts, world.flags, &events);
    world.simulation.emplace(world.bsp, world.waypoints, doors(), this_level, world.flags, &*world.events);
    world.simulation->resume(state);
    CHECK(world.simulation->obstacles().doors()[1].translation.y == 320.0F);
    CHECK(world.simulation->obstacles().doors()[2].translation.y == reached);
    const auto& dead = world.add(creature_at(-200, 0, 1));
    CHECK(dead.life.dead());
    CHECK(!dead.is_seen());
    world.add(creature_at(-200, 200, 2));
    const auto now = world.simulation->state();
    CHECK(now.creatures[1].hit_points == 1);
    CHECK(now.creatures[1].position == place);
    CHECK(world.flags.get(segment, 7) == 0);
    world.live(1.0F);
    CHECK(world.simulation->obstacles().doors()[2].translation.y == 320.0F);
    CHECK(world.flags.get(segment, 7) == 1);
    CHECK(world.simulation->actors()[0].life.dead());
}

TEST_CASE("a level that is come back to shows what was opened and turned on there as long done") {
    World world;
    world.add_trap(1, 7);
    world.add_switch(2, 8, formats::SceneSwitches::Switch::turns_prop);
    world.start();
    const std::vector given{world.prop(1, PropRecord::Container), world.prop(2), world.prop(3)};
    world.simulation->add_props(given);
    CHECK(world.simulation->use(1, world.now));
    CHECK(world.simulation->use(2, world.now));

    const auto events = world.events->state();
    const auto level = world.simulation->state();
    world.simulation.reset();
    world.events.emplace(segment, world.tables, world.scripts, world.flags, &events);
    world.simulation.emplace(world.bsp, world.waypoints, level::MovingDoors(), this_level, world.flags, &*world.events);
    world.simulation->resume(level);
    world.simulation->add_props(given);
    world.simulation->settle(world.now);
    const auto props = world.simulation->props();
    CHECK(props[0].on());
    CHECK(props[1].on());
    CHECK(!props[2].on());
    world.live(frame);
    CHECK(played_by(props[0].playing()) == animation::on);
    CHECK(!world.simulation->can_use(1));
    CHECK(world.simulation->use(2, world.now));
    CHECK(!props[1].on());
}

TEST_CASE(
    "a player sends up bubbles while it holds its breath under water, drowns without any, and draws it again above") {
    const auto actions = table_of_actions();
    const data::ItemTable no_items;
    simulation::WorldFlags flags;
    float surface = 6000.0F;
    simulation::Simulation simulation([](const Vec3&, const simulation::Obstacles&) { return 0.0F; },
                                      [&](const Vec3& place) { return place.y < surface; }, flags, nullptr);
    simulation.set_combat_rules(rules::CombatRules(false), no_items);
    simulation.set_player({30, {}, 0.0F, actions});
    auto& player = *simulation.player();
    data::Character character;
    character.hit_points = 9;
    player.character = &character;
    double now = 0.0;
    std::vector<simulation::Simulation::EffectLaunch> shown;
    const auto live = [&](float seconds) {
        shown.clear();
        for (int i = 0; i < static_cast<int>(std::lround(seconds / frame)); ++i) {
            now += frame;
            simulation.update(frame, now, std::nullopt);
            const auto effects = simulation.effect_launches();
            shown.insert(shown.end(), effects.begin(), effects.end());
        }
    };

    live(3.9F);
    CHECK(shown.empty());
    CHECK(player.breath_spent() == 0);
    live(0.2F);
    REQUIRE(shown.size() == 1);
    CHECK(shown[0].kind == 43);
    CHECK(shown[0].source == level::player_number);
    CHECK(shown[0].from.y > player.movement.body().height / 2.0F);
    CHECK(shown[0].from.y < player.movement.body().height);
    CHECK(player.breath_spent() == 4);

    SUBCASE("without Vitality it has 10 seconds, and loses hit points every four after them") {
        live(4.0F);
        CHECK(shown.size() == 1);
        CHECK(character.hit_points == 9);
        live(4.0F);
        CHECK(shown.empty());
        CHECK(player.breath_spent() == 12);
        CHECK(character.hit_points >= 5);
        CHECK(character.hit_points <= 6);
        live(12.0F);
        CHECK(shown.empty());
        CHECK(player.dead());
    }
    SUBCASE("it has no more of it on another level") {
        live(3.0F);
        simulation::Simulation elsewhere([](const Vec3&, const simulation::Obstacles&) { return 0.0F; },
                                         [&](const Vec3& place) { return place.y < surface; }, flags, nullptr);
        elsewhere.set_combat_rules(rules::CombatRules(false), no_items);
        elsewhere.set_player({30, {}, 0.0F, actions});
        elsewhere.player()->character = &character;
        CHECK(elsewhere.player()->breath_spent() == 4);
        elsewhere.update(1.0F, now + 1.0, std::nullopt);
        CHECK(elsewhere.player()->breath_spent() == 8);
    }
    SUBCASE("it has all its breath again as soon as its head is out") {
        surface = 1000.0F;
        live(0.1F);
        CHECK(player.breath_spent() == 0);
        live(20.0F);
        CHECK(shown.empty());
        CHECK(character.hit_points == 9);
        surface = 6000.0F;
        live(3.9F);
        CHECK(shown.empty());
        live(0.2F);
        CHECK(shown.size() == 1);
    }
    SUBCASE("it breathes while it floats at the surface, also when it looks down") {
        surface = 0.81F * player.movement.body().height;
        simulation::Steering looks_down;
        looks_down.pitch = 500.0F;
        simulation.set_steering(looks_down);
        live(8.0F);
        CHECK(player.movement.swims());
        CHECK(player.movement.pitch() == 224.0F);
        CHECK(shown.empty());
        CHECK(player.breath_spent() == 0);
    }
}

TEST_CASE("a player that falls far loses hit points and is down for a while, but not in water or while it levitates") {
    const auto actions = table_of_actions();
    const data::ItemTable no_items;
    simulation::WorldFlags flags;
    float surface = -1.0F;
    simulation::Simulation simulation([](const Vec3&, const simulation::Obstacles&) { return 0.0F; },
                                      [&](const Vec3& place) { return place.y < surface; }, flags, nullptr);
    simulation.set_combat_rules(rules::CombatRules(false), no_items);
    simulation.set_player({30, {0.0F, 5120.0F, 0.0F}, 0.0F, actions});
    auto& player = *simulation.player();
    data::Character character;
    character.hit_points = 100;
    player.character = &character;
    double now = 0.0;
    const auto falls = [&] {
        for (int i = 0; i < 120 && !player.movement.landed_fall(); ++i) {
            now += frame;
            simulation.update(frame, now, std::nullopt);
        }
        CHECK(player.movement.landed_fall() == doctest::Approx(5120.0F));
    };
    SUBCASE("on hard ground") {
        falls();
        // 2 dice of 3.
        CHECK(character.hit_points <= 98);
        CHECK(character.hit_points >= 94);
        CHECK(!player.can_turn());
        now += frame;
        simulation.update(1.6F, now, std::nullopt);
        CHECK(player.can_turn());
    }
    SUBCASE("on hard ground by the rules of Steam, which cost a share of the hit points") {
        simulation.set_rulesets({.steam_survival = true});
        falls();
        CHECK(character.hit_points <= 80);
        now += frame;
        simulation.update(1.45F, now, std::nullopt);
        CHECK(player.can_turn());
    }
    SUBCASE("into shallow water") {
        surface = 64.0F;
        falls();
        CHECK(character.hit_points == 100);
    }
    SUBCASE("while it levitates") {
        character.status_effects.statuses = {{data::Status::Levitates, 60.0F}};
        falls();
        CHECK(character.hit_points == 100);
    }
    SUBCASE("before it is put elsewhere") {
        now += 0.5;
        simulation.update(0.5F, now, std::nullopt);
        CHECK(player.movement.is_airborne());
        player.movement.set_position({0.0F, 16.0F, 0.0F});
        now += frame;
        simulation.update(frame, now, std::nullopt);
        CHECK(character.hit_points == 100);
    }
}

TEST_CASE("the arrow of a creature flies to the player and hurts it, and the creature shows what it has in its hands") {
    constexpr std::size_t bow_model = 2;
    constexpr std::size_t arrow_model = 3;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        const std::uint16_t bow = world.sword;
        const std::uint16_t arrow = world.altar;
        world.item_models.models.push_back({"bow.gr2", 1.0F});
        world.item_models.models.push_back({"arrow.gr2", 1.0F});
        auto& shoots = world.items.items[bow - 1U];
        shoots.kind = 2;
        shoots.reach = 1000;
        shoots.range = 16384;
        shoots.projectile_item = arrow;
        shoots.world_model = bow_model;
        auto& flies = world.items.items[arrow - 1U];
        flies.category = data::ItemRecord::Ammunition;
        flies.damage = {0, 0, 5};
        flies.range = 12288;
        flies.world_model = arrow_model;
        world.character.hit_points = 1000;
        world.begin(steam);
        const auto at = world.simulation->player()->movement.feet();

        auto made = creature_at(-2000, 0, 1);
        made.position.z = at.z + 2500.0F;
        made.ranged_weapon = bow;
        made.put_away = {{bow, bow_model, std::uint8_t{0}}, {arrow, arrow_model, std::uint8_t{1}}};
        auto kind = monster();
        kind.speed = 0;
        kind.attack = 100;
        kind.chances.strike = 100;
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
        REQUIRE(added);
        auto& actor = world.simulation->actors()[*added];
        actor.start(world.moves, 300.0F, world.now);
        CHECK(world.simulation->has_lost(actor, bow_model));
        CHECK(world.simulation->has_lost(actor, arrow_model));

        bool arrow_in_hand = false;
        float nearest = 2500.0F;
        float farthest = 0.0F;
        for (int i = 0; i < 3000 && world.character.hit_points == 1000; ++i) {
            world.live(frame);
            arrow_in_hand = arrow_in_hand || !world.simulation->has_lost(actor, arrow_model);
            for (const auto& missile : world.simulation->missiles()) {
                CHECK(missile.ground_item.item == arrow);
                CHECK(missile.ground_item.model == arrow_model);
                // It flies level and straight at the player, pointing along its direction of flight.
                CHECK(missile.ground_item.position.x == doctest::Approx(at.x));
                CHECK(missile.ground_item.angles.y == doctest::Approx(512.0F));
                nearest = std::min(nearest, missile.ground_item.position.z - at.z);
                farthest = std::max(farthest, missile.ground_item.position.z - at.z);
            }
        }
        CHECK(world.character.hit_points < 1000);
        CHECK(!world.simulation->has_lost(actor, bow_model));
        CHECK(arrow_in_hand);
        // It has flown for one update when it is first seen.
        CHECK(farthest == doctest::Approx(2500.0F - 16384.0F * frame));
        CHECK(nearest < 1200.0F);
        // No arrow is left lying, whether it hit or not.
        world.live(3.0F);
        CHECK(std::ranges::count(world.ground_items(), arrow) == 0);
    }
}

TEST_CASE("an arrow wears the shield that blocks it in the Steam release, and not in the Collector's Edition") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        const std::uint16_t bow = world.sword;
        const std::uint16_t arrow = world.altar;
        const std::uint16_t shield = world.relic;
        auto& shoots = world.items.items[bow - 1U];
        shoots.kind = 2;
        shoots.range = 16384;
        shoots.projectile_item = arrow;
        auto& flies = world.items.items[arrow - 1U];
        flies.category = data::ItemRecord::Ammunition;
        flies.damage = {0, 0, 20};
        flies.range = 12288;
        auto& wards = world.items.items[shield - 1U];
        wards.category = data::ItemRecord::Shield;
        wards.armour = 1;
        wards.durability = 1000;
        world.character.hit_points = 1'000'000;
        world.character.carried = {{shield, 1, true}};
        world.begin(steam);
        auto& player = *world.simulation->player();
        const auto animations = lasting_second({0, 1, 9, 11, 13});
        player.start(animations, world.now);

        auto made = creature_at(-2000, 0, 1);
        made.position.z = player.movement.feet().z + 2500.0F;
        made.ranged_weapon = bow;
        made.put_away = {{bow, 1, std::uint8_t{0}}, {arrow, 1, std::uint8_t{1}}};
        auto kind = monster();
        kind.speed = 0;
        kind.attack = 100;
        kind.chances.strike = 100;
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
        REQUIRE(added);
        world.simulation->actors()[*added].start(world.moves, 300.0F, world.now);

        std::size_t arrows = 0;
        bool is_airborne = false;
        for (int i = 0; i < 6000; ++i) {
            simulation::Steering steering;
            steering.blocks = player.guards() || i % 2 == 0;
            world.simulation->set_steering(steering);
            world.live(frame);
            arrows += !is_airborne && !world.simulation->missiles().empty();
            is_airborne = !world.simulation->missiles().empty();
        }
        CHECK(arrows > 10);
        REQUIRE(world.character.carried.size() == 1);
        CHECK(world.character.carried[0].condition.has_value() == steam);
    }
}

TEST_CASE("the player shoots the arrow of its bow at the foe ahead until that is dead, and uses no arrow up") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        const std::uint16_t bow = world.sword;
        const std::uint16_t arrow = world.altar;
        auto& shoots = world.items.items[bow - 1U];
        shoots.kind = 2;
        shoots.range = 16384;
        shoots.projectile_item = arrow;
        auto& flies = world.items.items[arrow - 1U];
        flies.category = data::ItemRecord::Ammunition;
        flies.damage = {0, 0, 5};
        flies.range = 12288;
        // A missile gains nothing by the type of its target, or the first arrow that hits would kill.
        flies.effective_against = 0xFFFF;
        world.character.attributes[data::Dexterity] = 60;
        world.character.attributes[data::Agility] = 20;
        world.character.carried = {{bow, 1, true}};
        world.character.ranged_in_hand = true;
        world.moves = lasting_second({0, 1, 9, 11, 12, 61, 62});
        world.begin(steam);
        const auto& player = *world.simulation->player();
        const auto at = player.movement.feet();

        // Within 2,048 units no aim strays, whatever the skill.
        auto made = creature_at(-2000, 0, 1);
        made.position.z = at.z + 2000.0F;
        auto kind = monster();
        kind.speed = 0;
        kind.experience = 70;
        kind.hit_points = {0, 0, 8};
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
        REQUIRE(added);
        auto& actor = world.simulation->actors()[*added];
        actor.start(world.moves, 300.0F, world.now);

        std::vector<double> left_at;
        bool is_airborne = false;
        const double from = world.now;
        while (!actor.life.dead()) {
            simulation::Steering steering;
            steering.strikes = true;
            world.simulation->set_steering(steering);
            world.live(frame);
            REQUIRE(world.now - from < 60.0);
            for (const auto& missile : world.simulation->missiles()) {
                CHECK(missile.ground_item.item == arrow);
                // Straight at the creature, which is as tall as the player.
                CHECK(missile.ground_item.position.x == doctest::Approx(at.x));
                CHECK(missile.direction.z == doctest::Approx(1.0F));
            }
            if (!is_airborne && !world.simulation->missiles().empty()) {
                left_at.push_back(world.now);
            }
            is_airborne = !world.simulation->missiles().empty();
        }
        REQUIRE(left_at.size() >= 2);
        CHECK(left_at[0] - from == doctest::Approx(0.6).epsilon(0.1));
        // The wait of its Agility, 0.61 s, and 0.7 s for the bow.
        CHECK(left_at[1] - left_at[0] == doctest::Approx(1.31).epsilon(0.05));
        CHECK(player.in_combat());
        // The Steam release makes the creature worth more by its strength, which is 1.25 here.
        CHECK(world.character.experience == (steam ? 74 : 70));
        const auto slot = steam ? std::optional<std::uint16_t>(data::PackSlot::Ranged) : std::nullopt;
        CHECK(world.character.carried ==
              std::vector<data::Character::Carried>{{.item = bow, .worn = true, .slot = slot}});
        // No arrow lies about, whether it hit or flew on.
        world.live(3.0F);
        CHECK(std::ranges::count(world.ground_items(), arrow) == 0);
    }
}

TEST_CASE("an arrow that the parry stops starts the 5 seconds of combat of Steam, and not the 20 of the Collector's "
          "Edition") {
    for (const bool is_parried : {true, false}) {
        CAPTURE(is_parried);
        WorldWithTreasure world;
        const std::uint16_t bow = world.sword;
        const std::uint16_t arrow = world.altar;
        auto& shoots = world.items.items[bow - 1U];
        shoots.kind = 2;
        shoots.range = 16384;
        shoots.projectile_item = arrow;
        auto& flies = world.items.items[arrow - 1U];
        flies.category = data::ItemRecord::Ammunition;
        flies.damage = {0, 0, 1};
        flies.range = 12288;
        world.character.attributes[data::Dexterity] = 60;
        world.character.attributes[data::Agility] = 20;
        world.character.carried = {{bow, 1, true}};
        world.character.ranged_in_hand = true;
        world.moves = lasting_second({0, 1, 9, 11, 12, 61, 62});
        world.begin(false);
        auto& player = *world.simulation->player();

        auto made = creature_at(-2000, 0, 1);
        made.position.z = player.movement.feet().z + 2000.0F;
        auto kind = monster();
        kind.speed = 0;
        kind.hit_points = {0, 0, 10000};
        // The parry stops 94 arrows of a hundred, or 4.
        kind.defences[0] = static_cast<std::int16_t>(is_parried ? 30000 : 0);
        const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
        REQUIRE(added);
        world.simulation->actors()[*added].start(world.moves, 300.0F, world.now);

        const double from = world.now;
        while (!player.in_combat() || player.is_in_combat_for_script(false) == is_parried) {
            simulation::Steering steering;
            steering.strikes = true;
            world.simulation->set_steering(steering);
            world.live(frame);
            REQUIRE(world.now - from < 60.0);
        }
        CHECK(player.is_in_combat_for_script(true));

        world.live(3.0F);
        player.enter_combat();
        world.live(6.0F, 0.5F);
        CHECK(!player.in_combat());
        CHECK(!player.is_in_combat_for_script(true));
        CHECK(player.is_in_combat_for_script(false));
        world.live(15.0F, 0.5F);
        CHECK(!player.is_in_combat_for_script(false));
    }
}

TEST_CASE("without a foe the player throws where it looks, keeps its weapons, and cannot pick up what it threw") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        WorldWithTreasure world;
        const std::uint16_t knife = world.sword;
        world.items.items[knife - 1U].kind = 1;
        world.items.items[knife - 1U].range = 16384;
        world.character.carried = {{knife, 3, true}};
        world.character.ranged_in_hand = true;
        world.moves = lasting_second({0, 1, 9, 11, 12, 60});
        world.begin(steam);
        // It faces the wall that begins at x = -10, in level units.
        world.simulation->set_player({30, creature_at(-500, 50, 0).position, 256.0F, world.actions});
        auto& player = *world.simulation->player();
        player.start(world.moves, world.now);
        player.character = &world.character;

        // A pitch of 32 units downwards throws level, and each unit below that one unit upwards.
        constexpr float level_pitch = 32.0F;
        simulation::Steering steering;
        steering.strikes = true;
        steering.pitch = level_pitch - player.movement.pitch();
        world.simulation->set_steering(steering);
        std::optional<Vec3> direction;
        for (int i = 0; i < 300 && world.ground_items().empty(); ++i) {
            world.live(frame);
            if (!world.simulation->missiles().empty()) {
                direction = world.simulation->missiles().front().direction;
            }
        }
        REQUIRE(direction);
        CHECK(direction->x == doctest::Approx(1.0F));
        CHECK(direction->y == doctest::Approx(0.0F));
        REQUIRE(world.ground_items() == std::vector<std::uint16_t>{knife});
        CHECK(world.character.carried.front().amount == 3);
        const auto lies = world.simulation->items().all().front();
        CHECK(lies.ground_item.position.x == doctest::Approx(-10.0F * units - 64.0F).epsilon(0.01));
        CHECK(!world.simulation->can_be_picked_up(lies));
        CHECK(!world.simulation->pick_up(lies.id));
        const auto slot = steam ? std::optional<std::uint16_t>(data::PackSlot::Ranged) : std::nullopt;
        CHECK(world.character.carried ==
              std::vector<data::Character::Carried>{{.item = knife, .amount = 3, .worn = true, .slot = slot}});

        steering.pitch = -64.0F;
        for (int i = 0; i < 300 && world.simulation->missiles().empty(); ++i) {
            world.simulation->set_steering(steering);
            steering.pitch = 0.0F;
            world.live(frame);
        }
        REQUIRE(!world.simulation->missiles().empty());
        CHECK(world.simulation->missiles().front().direction.y ==
              doctest::Approx(std::sin(64.0F / 1024.0F * 2.0F * std::numbers::pi_v<float>)).epsilon(0.001));
        // What has flown is gone after its five seconds, though the player stands near it.
        world.live(8.0F);
        CHECK(world.ground_items().empty());
    }
}

TEST_CASE("the arrow of a creature hurts another creature that comes into its way, which nobody is paid for") {
    WorldWithTreasure world;
    const std::uint16_t bow = world.sword;
    const std::uint16_t arrow = world.altar;
    auto& shoots = world.items.items[bow - 1U];
    shoots.kind = 2;
    shoots.reach = 1000;
    shoots.range = 16384;
    shoots.projectile_item = arrow;
    auto& flies = world.items.items[arrow - 1U];
    flies.category = data::ItemRecord::Ammunition;
    flies.damage = {0, 0, 5};
    flies.range = 12288;
    world.character.hit_points = 1'000'000;
    world.begin(false);
    const auto at = world.simulation->player()->movement.feet();

    auto kind = monster();
    kind.speed = 0;
    kind.attack = 100;
    kind.chances.strike = 100;
    auto archer = creature_at(-2000, 0, 1);
    archer.position.z = at.z + 6000.0F;
    archer.heading = 512.0F;
    archer.ranged_weapon = bow;
    archer.put_away = {{bow, 1, std::uint8_t{0}}, {arrow, 1, std::uint8_t{1}}};
    REQUIRE(world.simulation->add_creature(archer, kind, std::nullopt, world.actions));
    kind.chances.strike = 0;
    kind.hit_points = {0, 0, 1};
    kind.experience = 70;
    auto bystander = creature_at(-2000, 0, 2);
    const Vec3 aside = at + Vec3{4000.0F, 0.0F, 3000.0F};
    const Vec3 blocker = at + Vec3{0.0F, 0.0F, 3000.0F};
    bystander.position = aside;
    REQUIRE(world.simulation->add_creature(bystander, kind, std::nullopt, world.actions));
    for (auto& actor : world.simulation->actors()) {
        actor.start(world.moves, 300.0F, world.now);
    }
    auto& struck = world.simulation->actors()[1];

    // It steps into the way of each arrow that is in the air, and out again, as no archer shoots past somebody.
    for (int i = 0; i < 20000 && !struck.life.dead(); ++i) {
        struck.life.set_position(world.simulation->missiles().empty() ? aside : blocker);
        world.live(frame);
    }
    CHECK(struck.life.dead());
    CHECK(world.simulation->missiles().empty());
    CHECK(world.character.experience == 0);
}

TEST_CASE("a thrown weapon flies on past where its target stood, and lies for five seconds where a wall stops it") {
    WorldWithTreasure world;
    const std::uint16_t knife = world.sword;
    world.items.items[knife - 1U].kind = 1;
    world.items.items[knife - 1U].range = 16384;
    world.start();
    world.simulation->set_combat_rules(rules::CombatRules(false), world.items);
    world.simulation->set_loot_rules({world.treasures, world.lists, world.items}, world.item_models);
    // Nothing can hit a player that has no `PlayerCharacter`.
    world.player = simulation::target_at(creature_at(-320, 50, 0).position);
    auto made = creature_at(-500, 50, 1);
    made.heading = 256.0F;
    made.ranged_weapon = knife;
    made.put_away = {{knife, 1, std::uint8_t{0}}};
    auto kind = monster();
    kind.speed = 0;
    kind.chances.strike = 100;
    const auto added = world.simulation->add_creature(made, kind, std::nullopt, world.actions);
    REQUIRE(added);
    auto& actor = world.simulation->actors()[*added];
    actor.start(world.moves, 300.0F, world.now);

    // It has the knife in its hand from when it takes it, and none for a moment after each throw.
    bool in_hand = false;
    bool empty_handed = false;
    for (int i = 0; i < 300 && world.ground_items().empty(); ++i) {
        world.live(frame);
        const bool lost = world.simulation->has_lost(actor, 1);
        empty_handed = empty_handed || (in_hand && lost);
        in_hand = in_hand || !lost;
    }
    CHECK(in_hand);
    CHECK(empty_handed);
    REQUIRE(world.ground_items() == std::vector<std::uint16_t>{knife});
    // The wall begins at x = -10, in level units.
    const auto lies = world.simulation->items().all().front().ground_item.position;
    CHECK(lies.x == doctest::Approx(-10.0F * units - 64.0F).epsilon(0.01));
    CHECK(lies.y == doctest::Approx(1.5).epsilon(0.1));
    actor.life.die();
    world.live(4.5F);
    CHECK(!world.ground_items().empty());
    world.live(3.0F);
    CHECK(world.ground_items().empty());
    CHECK(world.simulation->missiles().empty());
}

TEST_CASE("the dead leave what they had as in the version that the rules of the loot are of") {
    for (const bool steam_loot : {false, true}) {
        CAPTURE(steam_loot);
        WorldWithTreasure world;
        world.begin(!steam_loot);
        auto& victim = world.add_victim();
        world.simulation->set_rulesets({.steam_loot = steam_loot});
        victim.crush(true);
        world.live(0.1F);
        CHECK(world.ground_items().empty() == steam_loot);
        CHECK(victim.holds.empty() == !steam_loot);
        CHECK(world.simulation->has_lost(victim, 1) == !steam_loot);
        // The corpse of the Collector's Edition is gone after 5 seconds, and that of Steam stays while it holds
        // anything and for 15 seconds more.
        world.live(6.0F, 0.5F);
        CHECK(victim.is_seen() == steam_loot);
        CHECK(world.simulation->interaction_target(0.0F).creature.has_value() == steam_loot);
        CHECK(world.simulation->interaction_target(0.0F).item.has_value() == !steam_loot);
        for (std::size_t place = 0; place < victim.holds.size(); ++place) {
            REQUIRE(world.simulation->take_from(victim, place));
        }
        CHECK(!world.simulation->interaction_target(0.0F).creature);
        world.live(6.0F, 0.5F);
        CHECK(victim.is_seen() == steam_loot);
        world.live(10.0F, 0.5F);
        CHECK(!victim.is_seen());
    }
}

namespace {

// The player stands at `feet` and faces +z. Places are in world units from there.
struct WorldToUse : WorldWithTreasure {
    using Interactable = simulation::Simulation::Interactable;

    Vec3 feet = creature_at(-1500, 0, 0).position;
    data::SceneRules rules;

    WorldToUse() { begin(false); }
    void stand() {
        simulation->set_player({30, feet, 0.0F, actions});
        simulation->player()->character = &character;
    }
    simulation::ModelledProp prop_at(std::uint32_t object, const Vec3& place, std::uint32_t prop_flags = 0) const {
        auto made = prop(object, prop_flags | PropRecord::Usable);
        made.prop.position = feet + place;
        return made;
    }
    // What the player uses of these props alone.
    Interactable ahead_of(const std::vector<simulation::ModelledProp>& props) {
        begin(false);
        stand();
        simulation->add_props(props);
        return simulation->interaction_target(0.0F);
    }
    std::uint32_t lay(std::uint16_t item, const Vec3& place) {
        simulation->add_items(std::vector{*level::ground_item(item, feet + place, {}, items, item_models).item});
        return simulation->items().all().back().id;
    }
    std::size_t add_npc(const Vec3& place, std::int32_t number = 0, const ScriptBuilder& script = ScriptBuilder(),
                        std::int16_t radius = 0) {
        level::Creature creature;
        creature.position = feet + place;
        creature.number = 100 + static_cast<std::uint32_t>(simulation->actors().size());
        auto kind = monster();
        kind.radius = radius;
        kind.speed = 0;
        const auto added = simulation->add_creature(
            creature, kind, simulation::NpcScript(ScriptBuilder(script).then(0xFF).code, 0, number), actions);
        REQUIRE(added);
        return *added;
    }
};

using Interactable = WorldToUse::Interactable;

} // namespace

TEST_CASE("the use key takes the prop with the lowest sum of distance and angle, wherever that is") {
    WorldToUse world;
    const auto ahead = world.prop_at(1, {0, 0, 1000});
    CHECK(world.ahead_of({ahead}) == Interactable{.prop = 1});
    // An eighth of a turn to the side counts as 128 units.
    CHECK(world.ahead_of({ahead, world.prop_at(2, {600, 0, 600})}) == Interactable{.prop = 2});
    CHECK(world.ahead_of({ahead, world.prop_at(2, {630, 0, 630})}) == Interactable{.prop = 1});
    // Half a turn counts as 512.
    CHECK(world.ahead_of({ahead, world.prop_at(2, {0, 0, -480})}) == Interactable{.prop = 2});
    CHECK(world.ahead_of({ahead, world.prop_at(2, {0, 0, -500})}) == Interactable{.prop = 1});
    CHECK(world.ahead_of({world.prop_at(2, {0, 0, -2000})}) == Interactable{.prop = 2});

    // At a tie the first one stays.
    CHECK(world.ahead_of({world.prop_at(2, {-300, 0, 900}), world.prop_at(1, {300, 0, 900})}) ==
          Interactable{.prop = 1});

    CHECK(world.ahead_of({world.prop_at(1, {0, 0, 1500}), world.prop_at(2, {1500, 0, 0})}) == Interactable{.prop = 1});
    CHECK(world.simulation->interaction_target(256.0F) == Interactable{.prop = 2});
    world.character.hit_points = 0;
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{});
}

TEST_CASE("the pointer is over the thing on its line that is nearest to the camera, before the walls and the ground") {
    WorldToUse world;
    // 1,000 wide to the right of its place, and as high.
    const auto wall_at = [&](std::uint32_t object, const Vec3& place, std::uint32_t prop_flags = 0) {
        auto made = world.prop_at(object, place, prop_flags);
        made.prop.transform = model::world_transform(made.prop.position, {}, 1.0F);
        return made;
    };
    world.ahead_of({wall_at(1, {0, 0, 1000}), wall_at(2, {1100, 0, 2100}),
                    wall_at(3, {-1900, 0, 500}, PropRecord::Breakable)});
    // Level with the ground, from behind the player.
    const auto at = [&](float x, float height) {
        const auto from = world.feet + Vec3{x, height, -3000};
        return world.simulation->mouse_pick(from, from + Vec3{0, 0, 60000});
    };
    CHECK(at(500, 500) == Interactable{.prop = 1});
    CHECK(at(1060, 500) == Interactable{.prop = 1});
    CHECK(at(1070, 500) == Interactable{});
    CHECK(at(1500, 500) == Interactable{});
    CHECK(at(-1500, 500) == Interactable{.prop = 3});
    world.simulation->props()[2].turn(true, world.now);
    CHECK(at(-1500, 500) == Interactable{});

    const auto far = world.add_npc({1500, 0, 20000});
    CHECK(at(1500, 500) == Interactable{.creature = far});
    CHECK(at(2100, 500) == Interactable{});
    const auto behind = world.add_npc({500, 0, 1400});
    CHECK(at(500, 500) == Interactable{.prop = 1});
    const auto before = world.add_npc({500, 0, 500});
    CHECK(at(500, 500) == Interactable{.creature = before});
    CHECK(before != behind);

    const auto item = world.lay(world.sword, {-500, 0, 0});
    world.lay(world.altar, {-500, 0, -500});
    world.lay(world.sword, {-1100, 0, 2100});
    CHECK(at(-500, 100) == Interactable{.item = item});
    CHECK(at(-1100, 100) == Interactable{});
    // From above, where the line ends on the ground.
    const auto place = world.feet + Vec3{-500, 0, 100};
    const Vec3 down{0, -2000, 2000};
    CHECK(world.simulation->mouse_pick(place - down, place + down) == Interactable{.item = item});

    // Across the wall of the level, and past its end.
    const auto across = [&](float z) {
        const Vec3 from{2000, 500, z};
        return world.simulation->mouse_pick(from, from + Vec3{-60000, 0, 0});
    };
    const auto at_wall = world.add_npc(Vec3{-1000, 0, 1000} - world.feet);
    const auto past_wall = world.add_npc(Vec3{-1000, 0, 2400} - world.feet);
    CHECK(across(1000) == Interactable{});
    CHECK(across(2400) == Interactable{.creature = past_wall});
    CHECK(at_wall != past_wall);
}

TEST_CASE("the use key reaches 2,048 units, and as much farther for a wide prop as its radius is over 512") {
    WorldToUse world;
    const auto reaches = [&](const Vec3& place, std::uint32_t prop_flags = 0, float radius = 0.0F) {
        auto prop = world.prop_at(1, place, prop_flags);
        prop.kind.radius = radius;
        prop.kind.height = 512.0F;
        return world.ahead_of({prop}) == Interactable{.prop = 1};
    };
    CHECK(reaches({0, 0, 2040}));
    CHECK(!reaches({0, 0, 2060}));
    CHECK(!reaches({0, 0, 2060}, PropRecord::Sized, 512.0F));
    CHECK(reaches({0, 0, 3000}, PropRecord::Sized, 1512.0F));
    CHECK(!reaches({0, 0, 3000}, PropRecord::Sized | PropRecord::Passable, 1512.0F));
    CHECK(!reaches({0, 0, 3000}, 0, 1512.0F));
    // The player reaches 1,536 units up, and the prop is 1,024 high.
    CHECK(reaches({0, 1500, 2040}));
    CHECK(!reaches({0, 2000, 2040}));
    CHECK(reaches({0, -1000, 2040}));
    CHECK(!reaches({0, -1500, 2040}));
}

TEST_CASE("the use key passes by a prop behind a wall, and one that is not to be used so") {
    WorldToUse world;
    world.feet = creature_at(-50, 0, 0).position;
    const float through_wall = 100.0F * units;
    auto behind = world.prop_at(1, {through_wall, 0, 0});
    const auto farther = world.prop_at(2, {0, 0, -1900});
    CHECK(world.ahead_of({behind, farther}) == Interactable{.prop = 2});
    behind.prop.used_unseen = true;
    CHECK(world.ahead_of({behind, farther}) == Interactable{.prop = 1});

    auto unusable = world.prop_at(1, {0, 0, 500});
    unusable.prop.unusable = true;
    CHECK(world.ahead_of({unusable, farther}) == Interactable{.prop = 2});
    auto no_use = world.prop_at(1, {0, 0, 500});
    no_use.kind.flags = 0;
    CHECK(world.ahead_of({no_use, farther}) == Interactable{.prop = 2});

    auto barrel = world.prop_at(1, {0, 0, 500}, PropRecord::Breakable);
    CHECK(world.ahead_of({barrel, farther}) == Interactable{.prop = 1});
    world.simulation->props()[0].turn(true, world.now);
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.prop = 2});
}

TEST_CASE("the use key sees a prop with an emitter by the bounding sphere of its model, and any other by its height") {
    WorldToUse world;
    // All over a height of 3,000 units is solid.
    world.bsp.planes.push_back({{0, 1, 0}, 3000.0F / units, 1});
    world.bsp.nodes[0].plane = static_cast<std::int32_t>(world.bsp.planes.size() - 1);
    world.bsp.nodes[0].children = {-1, -2};
    auto gate = world.prop_at(1, {0, 0, 1000}, PropRecord::Sized);
    gate.kind.height = 4096.0F;
    model::Drawable drawable;
    drawable.models.push_back({"gate", {}});
    model::Mesh mesh;
    mesh.vertices.resize(3);
    mesh.vertices[1].position = {0, 0, 200};
    mesh.vertices[2].position = {0, 200, 0};
    drawable.meshes.push_back(mesh);
    gate.model.drawable = &drawable;
    CHECK(world.ahead_of({gate}) == Interactable{});
    gate.kind.emitter = 1;
    CHECK(world.ahead_of({gate}) == Interactable{.prop = 1});
}

TEST_CASE("a container and a prop that says so are used from the front, which is narrower in segment 46") {
    WorldToUse world;
    const auto is_used = [&](float heading, std::uint32_t prop_flags, bool is_from_front, std::size_t in_segment = 5) {
        auto prop = world.prop_at(1, {0, 0, 1000}, prop_flags);
        prop.prop.angles.y = heading;
        prop.prop.is_front_only = is_from_front;
        world.ahead_of({prop});
        world.simulation->set_scene_rules(world.rules, in_segment);
        return world.simulation->interaction_target(0.0F) == Interactable{.prop = 1};
    };
    // At 512 it faces the player.
    for (const bool is_container : {false, true}) {
        CAPTURE(is_container);
        const std::uint32_t prop_flags = is_container ? std::uint32_t{PropRecord::Container} : 0U;
        CHECK(is_used(512.0F, prop_flags, !is_container));
        CHECK(is_used(512.0F - 250.0F, prop_flags, !is_container));
        CHECK(!is_used(512.0F - 260.0F, prop_flags, !is_container));
        CHECK(!is_used(0.0F, prop_flags, !is_container));
        CHECK(is_used(512.0F + 90.0F, prop_flags, !is_container, 46));
        CHECK(!is_used(512.0F + 100.0F, prop_flags, !is_container, 46));
    }
    CHECK(is_used(0.0F, 0, false));
}

TEST_CASE("an item at the feet goes before everything else, and one farther away counts as a prop does") {
    WorldToUse world;
    const auto crate = world.prop_at(1, {0, 0, 700});
    world.ahead_of({crate});
    const auto farther = world.lay(world.sword, {0, 0, 750});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.prop = 1});
    const auto nearer = world.lay(world.sword, {0, 0, 650});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.item = nearer});
    world.lay(world.altar, {0, 0, -100});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.item = nearer});
    const auto at_feet = world.lay(world.potion, {0, 0, -500});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.item = at_feet});
    const auto before_feet = world.lay(world.key, {0, 0, 300});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.item = before_feet});
    for (const auto id : {before_feet, at_feet, nearer}) {
        CHECK(world.simulation->pick_up(id));
    }
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.prop = 1});
    CHECK(world.simulation->items().find(farther) != nullptr);

    // At a tie an item goes before a prop.
    world.ahead_of({crate});
    const auto beside_target = world.lay(world.sword, {0, 0, 700});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.item = beside_target});

    world.feet = creature_at(-20, 0, 0).position;
    world.ahead_of({});
    world.lay(world.sword, {480, 0, 0});
    CHECK(world.simulation->interaction_target(256.0F) == Interactable{});
}

TEST_CASE("the use key finds an NPC within 4,096 units that listens and that nothing has provoked") {
    constexpr std::uint8_t set_bit = 0x69, attack = 0x14;
    const auto finds = [&](const Vec3& place, std::int32_t number = 0, const ScriptBuilder& script = ScriptBuilder(),
                           std::int16_t radius = 0) {
        WorldToUse world;
        world.stand();
        const auto npc = world.add_npc(place, number, script, radius);
        world.live(frame);
        const auto ahead = world.simulation->interaction_target(0.0F);
        CHECK((ahead == Interactable{} || ahead == Interactable{.creature = npc}));
        return ahead.creature.has_value();
    };
    CHECK(finds({0, 0, 4090}));
    CHECK(!finds({0, 0, 4100}));
    CHECK(finds({0, 0, 5000}, 0, ScriptBuilder(), 1512));
    CHECK(finds({0, 0, 2040}, 139));
    CHECK(!finds({0, 0, 2060}, 139));
    CHECK(!finds({0, 0, 1000}, 0, ScriptBuilder().then(set_bit, {3, 1})));
    CHECK(!finds({0, 0, 1000}, 0, ScriptBuilder().then(attack)));

    WorldToUse world;
    world.stand();
    world.add(creature_at(-1500, 50, 1));
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{});
    const auto crate = world.prop_at(1, {0, 0, 1000});
    world.simulation->add_props(std::vector{crate});
    const auto npc = world.add_npc({0, 0, 990});
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.creature = npc});
    world.feet.z -= 2000.0F;
    world.stand();
    CHECK(world.simulation->interaction_target(0.0F) == Interactable{.creature = npc});
    world.feet.z += 5500.0F;
    world.stand();
    CHECK(world.simulation->interaction_target(512.0F) == Interactable{.creature = npc});
}

TEST_CASE("the use key finds the NPCs of a few scripts behind a wall") {
    const auto finds = [&](std::int32_t number, bool flag = false) {
        WorldToUse world;
        world.feet = creature_at(-50, 0, 0).position;
        world.stand();
        world.flags.set(36, 1, flag ? 1 : 0);
        world.add_npc({100.0F * units, 0, 0}, number);
        return world.simulation->interaction_target(256.0F).creature.has_value();
    };
    CHECK(!finds(0));
    CHECK(finds(90));
    CHECK(!finds(8));
    CHECK(!finds(24));
    CHECK(finds(24, true));
}

TEST_CASE("a player moves as in the version that the rules of the movement are of, from the next update on") {
    WorldWithTreasure world;
    world.begin(false);
    const auto& movement = world.simulation->player()->movement;
    CHECK(!movement.is_steam_version());
    world.simulation->set_rulesets({.steam_movement = true});
    CHECK(movement.is_steam_version());
    // Rules that stay as they are leave the view of the player alone.
    simulation::Steering steering;
    steering.pitch = 20.0F;
    world.simulation->set_steering(steering);
    world.live(frame);
    const float pitch = movement.pitch();
    world.simulation->set_rulesets({.steam_movement = true, .steam_loot = true});
    CHECK(movement.pitch() == pitch);
    world.simulation->set_rulesets({});
    CHECK(!movement.is_steam_version());
}

TEST_CASE("the Athletics of a player in the numbers of its version gives it the moves that ask for it") {
    constexpr std::uint8_t collectors_athletics = 18;
    constexpr std::uint8_t steam_athletics = 32;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto rolls_with = [&](std::uint8_t skill) {
            World world;
            world.start();
            const data::ItemTable no_items;
            world.simulation->set_combat_rules(rules::CombatRules(steam), no_items);
            data::Character character;
            character.hit_points = 100;
            character.skills[skill] = 3;
            world.simulation->set_player({30, creature_at(-2000, 0, 0).position, 0.0F, world.actions});
            world.simulation->player()->character = &character;
            world.live(0.5F);
            simulation::Steering steering;
            steering.rolls = simulation::Roll::Left;
            world.simulation->set_steering(steering);
            world.live(frame);
            CHECK(world.simulation->player()->movement.is_steam_version() == steam);
            return world.simulation->player()->movement.motion() == simulation::PlayerMovement::Motion::RollsLeft;
        };
        CHECK(rolls_with(collectors_athletics) == !steam);
        CHECK(rolls_with(steam_athletics) == steam);
    }
}
