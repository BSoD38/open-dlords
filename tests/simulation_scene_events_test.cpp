#include "engine/simulation/scene_events.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using formats::EventScripts;
using formats::SceneBounds;
using formats::SceneObjectId;
using formats::SceneRepeat;
using formats::SceneSpecials;
using formats::SceneSwitches;
using formats::SceneTraps;
using formats::SceneTriggers;
using simulation::Notice;
using simulation::SceneEvents;
using Watch = SceneBounds::Watch;
using Condition = SceneTriggers::Condition;

namespace {

constexpr std::int32_t segment = 5;
constexpr std::int32_t this_level = 2;
constexpr SceneObjectId sleeper{200007};
constexpr SceneObjectId prop{200020};

EventScripts::Instruction instruction(std::uint16_t opcode, std::vector<std::uint16_t> arguments = {},
                                      std::optional<std::size_t> jump = std::nullopt) {
    return {opcode, false, std::move(arguments), jump};
}

// An instruction that takes time.
EventScripts::Instruction waits(std::uint16_t opcode, std::vector<std::uint16_t> arguments) {
    return {opcode, true, std::move(arguments), std::nullopt};
}

// Every event does one thing with the arguments of its trigger.
EventScripts events() {
    EventScripts scripts;
    const auto add = [&](std::string name, std::vector<EventScripts::Instruction> instructions) {
        scripts.events.push_back({std::move(name), {}, {}, std::move(instructions)});
    };
    add("wake", {instruction(EventScripts::WakeCreatures, {0, 1, 2, 3}), instruction(EventScripts::End)});
    add("set", {instruction(EventScripts::SetState, {0, 1})});
    add("toggle", {instruction(EventScripts::ToggleState, {0})});
    add("switch", {instruction(EventScripts::SetSwitch, {0, 1})});
    add("turn", {instruction(EventScripts::ToggleSwitch, {0})});
    add("trigger on", {instruction(EventScripts::EnableTrigger, {0})});
    add("trigger off", {instruction(EventScripts::DisableTrigger, {0})});
    add("area on", {instruction(EventScripts::EnableArea, {0})});
    add("area off", {instruction(EventScripts::DisableArea, {0})});
    add("switch on", {instruction(EventScripts::EnableSwitch, {0})});
    add("switch off", {instruction(EventScripts::DisableSwitch, {0})});
    add("run", {instruction(EventScripts::RunTrigger, {0})});
    add("run and set", {instruction(EventScripts::RunTrigger, {0}), instruction(EventScripts::SetState, {1, 2})});
    // Unless flag 0 is set, sets flag 1 and leaves early; then flag 2.
    add("jump if set", {instruction(EventScripts::JumpIfState, {0}, 3), instruction(EventScripts::SetState, {1, 3}),
                        instruction(EventScripts::Stop), instruction(EventScripts::SetState, {2, 3})});
    add("jump if inside", {instruction(EventScripts::JumpIfPartyInArea, {0}, 3),
                           instruction(EventScripts::SetState, {1, 3}), instruction(EventScripts::End),
                           instruction(EventScripts::SetState, {2, 3})});
    // Skips an unknown opcode, then jumps forward.
    add("jump", {instruction(29, {0, 1}), instruction(EventScripts::Jump, {}, 3),
                 instruction(EventScripts::SetState, {1, 3}), instruction(EventScripts::SetState, {2, 3})});
    // Each sets a flag once it resumes. `wait` sets one flag before the wait and one after.
    add("wait", {instruction(EventScripts::SetState, {1, 3}), waits(EventScripts::Wait, {0}),
                 instruction(EventScripts::SetState, {2, 3})});
    add("open", {waits(EventScripts::OpenDoor, {0, 1, 2, 3}), instruction(EventScripts::SetState, {4, 5})});
    add("shut", {waits(EventScripts::ShutDoor, {0, 1, 2, 3}), instruction(EventScripts::SetState, {4, 5})});
    add("open two", {waits(EventScripts::OpenDoors, {0, 1, 2, 3, 4}), instruction(EventScripts::SetState, {5, 6})});
    add("move", {waits(EventScripts::MoveDoor, {0, 1, 2, 3, 4, 5, 6}), instruction(EventScripts::SetState, {7, 8})});
    add("rotate", {waits(EventScripts::RotateDoor, {0, 1, 2, 3, 4}), instruction(EventScripts::SetState, {5, 6})});
    add("go", {instruction(EventScripts::MoveActor, {0, 1, 2, 3, 4})});
    add("all go", {instruction(EventScripts::MoveParty, {0, 1, 2, 3, 4})});
    add("leave", {instruction(EventScripts::ChangeSegment, {0, 1, 2, 3, 4, 5, 6, 7})});
    add("change", {instruction(EventScripts::ChangeProp, {0, 1, 2, 3})});
    add("walk", {instruction(EventScripts::WalkProp, {0, 1, 2, 3, 4, 5})});
    add("turn prop", {instruction(EventScripts::TurnProp, {0, 1})});
    add("break prop", {instruction(EventScripts::BreakProp, {0})});
    add("usable", {instruction(EventScripts::SetUsable, {0, 1})});
    add("swap props", {instruction(EventScripts::SwapProps, {0, 1})});
    add("circle", {instruction(EventScripts::CircleProp, {0, 1, 2, 3, 4, 5, 6, 7})});
    add("push out", {instruction(EventScripts::PushOut, {0, 1, 2, 3})});
    add("at prop", {instruction(EventScripts::LaunchAtProp, {0, 1, 2, 3, 4})});
    add("from place", {instruction(EventScripts::LaunchFromPlace, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9})});
    add("from prop", {instruction(EventScripts::LaunchFromProp, {0, 1, 2, 3, 4})});
    add("light", {instruction(EventScripts::AddLight, {0, 1, 2, 3, 4})});
    add("beam", {instruction(EventScripts::JoinWithBeam, {0, 1, 2, 3, 4, 5, 6})});
    add("give", {instruction(EventScripts::GiveToPlayer, {0, 1, 2})});
    add("status", {instruction(EventScripts::SetGameStatus, {0, 1})});
    add("end", {instruction(EventScripts::EndGame, {0})});
    add("area to prop", {instruction(EventScripts::MoveAreaToProp, {0, 1, 2})});
    add("spawn", {instruction(EventScripts::SpawnCreatures, {0, 1, 2, 3, 4, 5, 6, 7, 8})});
    add("spawn one", {instruction(EventScripts::SpawnCreature, {0, 1, 2, 3, 4, 5, 6, 7, 8})});
    add("spawner", {instruction(EventScripts::StartSpawner,
                                {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18})});
    add("encounters", {instruction(EventScripts::SetEncounters, {0, 1, 2})});
    // Sets one flag unless the actor has the item, and another if it has.
    add("jump if item", {instruction(EventScripts::JumpIfHasItem, {0}, 3), instruction(EventScripts::ToggleState, {1}),
                         instruction(EventScripts::End), instruction(EventScripts::ToggleState, {2})});
    add("take", {instruction(EventScripts::TakeItem, {0})});
    add("take too", {instruction(EventScripts::TakeItemToo, {0})});
    add("swap", {instruction(EventScripts::SwapItem, {0, 1})});
    add("attach", {instruction(EventScripts::AttachItem, {0, 1, 2, 3})});
    add("quest", {instruction(EventScripts::SetQuest, {0, 1, 2})});
    // Sets one flag unless the quest has the value, and another if it has.
    add("jump if quest", {instruction(EventScripts::JumpIfQuest, {0, 1}, 3),
                          instruction(EventScripts::ToggleState, {2}), instruction(EventScripts::End),
                          instruction(EventScripts::ToggleState, {3})});
    // Sets one flag unless the switch is on, and another if it is.
    add("jump if switch", {instruction(EventScripts::JumpIfSwitch, {0}, 3), instruction(EventScripts::SetState, {1, 3}),
                           instruction(EventScripts::End), instruction(EventScripts::SetState, {2, 3})});
    add("match", {instruction(EventScripts::MatchFlags, {0, 1, 2, 3, 4, 5, 6})});
    add("runes", {instruction(EventScripts::CheckRunes, {0, 1, 2, 3, 4, 5, 6, 7})});
    add("place", {instruction(EventScripts::AdvancePlace, {0, 1, 2, 3, 4, 5})});
    add("hurt", {instruction(EventScripts::SetCanBeHurt, {0, 1})});
    add("quest later", {waits(EventScripts::Wait, {3}), instruction(EventScripts::SetQuest, {0, 1, 2})});
    return scripts;
}

struct Scene {
    simulation::SceneTables tables;
    EventScripts scripts = events();
    simulation::WorldFlags flags;
    std::optional<SceneEvents> running;
    std::vector<SceneEvents::Occupant> occupants;
    std::set<std::uint32_t> gone;
    data::Character* character = nullptr;

    // `trigger` and `area` return the number of the new record.
    std::int16_t trigger(std::string event, std::initializer_list<std::int32_t> arguments, std::int16_t state = 0,
                         SceneRepeat repeat = SceneRepeat::Always, Condition condition = Condition::Always) {
        SceneTriggers::Trigger made;
        made.event = std::move(event);
        made.state = state;
        made.active = true;
        made.repeat = repeat;
        made.condition = condition;
        std::copy(arguments.begin(), arguments.end(), made.arguments.begin());
        tables.triggers.triggers.push_back(made);
        return static_cast<std::int16_t>(tables.triggers.triggers.size());
    }
    // The area spans 0 to 100 on every axis.
    std::int16_t area(std::int16_t state, std::int16_t trigger_number, Watch watch = Watch::Player,
                      SceneRepeat repeat = SceneRepeat::Always) {
        SceneBounds::Area made;
        made.state = state;
        made.level = this_level;
        made.trigger = trigger_number;
        made.active = true;
        made.repeat = repeat;
        made.watch = watch;
        made.max = {100, 100, 100};
        made.creature = sleeper;
        tables.bounds.areas.push_back(made);
        return static_cast<std::int16_t>(tables.bounds.areas.size());
    }
    std::int16_t add_switch(SceneObjectId object, std::int16_t target, std::uint32_t next = 0, bool on = false) {
        SceneSwitches::Switch made;
        made.object = object;
        made.target = target;
        made.next = next;
        made.enabled = true;
        made.on = on;
        made.flags = SceneSwitches::Switch::turns_prop;
        tables.switches.switches.push_back(made);
        return static_cast<std::int16_t>(tables.switches.switches.size());
    }

    void start(const data::SegmentState* state = nullptr) { running.emplace(segment, tables, scripts, flags, state); }
    // Restarts from the current state of the segment, as when the player comes back to it.
    void start_again() {
        const auto state = running->state();
        start(&state);
        CHECK(running->state() == state);
    }
    void update(std::int32_t level = this_level, float seconds = 0.0F) {
        if (!running) {
            start();
        }
        running->update(
            seconds, level, occupants, [&](SceneObjectId id) { return gone.contains(id.value); }, character);
    }
    // Toggles a flag, which runs the triggers that follow it.
    void change(std::int32_t number) {
        flags.set(segment, number, flag(number) == 0 ? 1 : 0);
        update();
    }
    void player_at(float x) { occupants = {{{x, 50, 50}, std::nullopt}}; }
    std::int32_t flag(std::int32_t number) const { return flags.get(segment, number); }
    std::vector<std::uint32_t> woken(std::uint32_t level = this_level) {
        std::vector<std::uint32_t> ids;
        for (const auto id : running->take_outcome(level).woken) {
            ids.push_back(id.value);
        }
        return ids;
    }
    std::vector<std::pair<std::uint32_t, bool>> switched() {
        std::vector<std::pair<std::uint32_t, bool>> props;
        for (const auto& one : running->take_outcome(this_level).switched) {
            props.emplace_back(one.prop.value, one.on);
        }
        return props;
    }
};

using Ids = std::vector<std::uint32_t>;

} // namespace

TEST_CASE("a player character who comes into an area wakes a creature") {
    Scene scene;
    scene.area(0, scene.trigger("wake", {200007, 0, 200009, -1}, 0, SceneRepeat::Once));
    scene.update();
    CHECK(scene.woken().empty());
    scene.player_at(100);
    scene.update();
    CHECK(scene.woken().empty());
    scene.player_at(0);
    scene.update(this_level + 1);
    CHECK(scene.woken().empty());
    scene.update();
    CHECK(scene.woken() == Ids{200007, 200009});
    CHECK(scene.woken().empty());
    // It does not happen again.
    scene.update();
    CHECK(scene.woken().empty());
}

TEST_CASE("an area without a trigger has its flag say whether someone is inside") {
    Scene scene;
    scene.area(3, 0);
    scene.area(4, 0, Watch::Player, SceneRepeat::Once);
    scene.trigger("wake", {200007}, 3, SceneRepeat::Always, Condition::Rising);
    scene.trigger("wake", {200008}, 3, SceneRepeat::Always, Condition::Falling);
    scene.trigger("wake", {200009}, 3);
    scene.trigger("wake", {200010}, 3, SceneRepeat::Once);
    scene.update();
    CHECK(scene.woken().empty());
    scene.player_at(50);
    scene.update();
    CHECK(scene.flag(3) == 1);
    CHECK(scene.flag(4) == 1);
    CHECK(scene.woken() == Ids{200007, 200009, 200010});
    scene.update();
    CHECK(scene.woken().empty());
    scene.player_at(500);
    scene.update();
    CHECK(scene.flag(3) == 0);
    // Flag 4 is set: the area is off because someone was inside.
    CHECK(scene.flag(4) == 1);
    CHECK(scene.woken() == Ids{200008, 200009});
}

TEST_CASE("whom an area watches") {
    const auto occupied = [](Watch watch, std::optional<SceneObjectId> creature) {
        Scene scene;
        scene.area(3, 0, watch);
        scene.occupants = {{{50, 50, 50}, creature}};
        scene.update();
        return scene.flag(3) != 0;
    };
    constexpr SceneObjectId another{200008};
    for (const auto watch : {Watch::Player, Watch::PlayerSlot, Watch::WholeParty}) {
        CHECK(occupied(watch, std::nullopt));
        CHECK(!occupied(watch, sleeper));
    }
    for (const auto watch : {Watch::Creature, Watch::CreatureUnfiltered}) {
        CHECK(occupied(watch, std::nullopt));
        CHECK(occupied(watch, sleeper));
    }
    CHECK(!occupied(Watch::OtherCreature, std::nullopt));
    CHECK(occupied(Watch::OtherCreature, sleeper));
    CHECK(!occupied(Watch::NamedCreature, std::nullopt));
    CHECK(!occupied(Watch::NamedCreature, another));
    CHECK(occupied(Watch::NamedCreature, sleeper));
}

TEST_CASE("an object without a level is of the terrain in segment 0, and of the first level in any other") {
    CHECK(SceneObjectId::in_segment(0, 7).value == 7);
    CHECK(SceneObjectId::in_segment(3, 7).value == 100007);
    CHECK(SceneObjectId::in_segment(3, 200007).value == 200007);
}

TEST_CASE("an area runs its trigger for everyone inside, or for a player only as they come in") {
    Scene scene;
    scene.area(0, scene.trigger("wake", {1}), Watch::Creature);
    scene.area(0, scene.trigger("wake", {2}, 0, SceneRepeat::Always, Condition::Rising));
    scene.occupants = {{{50, 50, 50}, std::nullopt}, {{60, 50, 50}, sleeper}, {{600, 50, 50}, prop}};
    scene.update();
    CHECK(scene.woken(1) == Ids{100001, 100001, 100002});
    scene.update();
    CHECK(scene.woken(1) == Ids{100001, 100001});
    scene.player_at(500);
    scene.update();
    CHECK(scene.woken().empty());
    scene.player_at(50);
    scene.update();
    CHECK(scene.woken(1) == Ids{100001, 100002});
}

TEST_CASE("a special holds once every creature that it names is gone") {
    Scene scene;
    SceneSpecials::Special special;
    special.kind = SceneSpecials::Kind::CreaturesGone;
    special.active = true;
    special.values = {200007, 200008, 0, 0};
    special.state = 6;
    scene.tables.specials.specials.push_back(special);
    special.trigger = scene.trigger("wake", {200009});
    special.once = true;
    scene.tables.specials.specials.push_back(special);
    special.kind = SceneSpecials::Kind::PartyItem;
    scene.tables.specials.specials.push_back(special);
    scene.gone = {200007};
    scene.update();
    CHECK(scene.flag(6) == 0);
    CHECK(scene.woken().empty());
    scene.gone.insert(200008);
    scene.update();
    CHECK(scene.flag(6) == 1);
    CHECK(scene.woken() == Ids{200009});
    scene.update();
    CHECK(scene.woken().empty());
}

TEST_CASE("a switch has its flag follow it, or runs its trigger, and turns its ring with it") {
    Scene scene;
    const auto waking = scene.trigger("wake", {200007});
    scene.trigger("wake", {200008}, 7, SceneRepeat::Always, Condition::Rising);
    scene.add_switch(prop, 7, 2);
    scene.add_switch({200021}, 8, 3);
    scene.add_switch({200022}, 9, 1);
    scene.add_switch({200023}, static_cast<std::int16_t>(-waking));
    scene.start();

    CHECK(!scene.running->can_operate({200099}));
    CHECK(!scene.running->operate({200099}));
    CHECK(scene.running->can_operate(prop));
    CHECK(scene.running->operate(prop));
    CHECK(scene.switched() == std::vector<std::pair<std::uint32_t, bool>>{{200020, true}, {200021, true}, {200022, true}});
    CHECK(scene.flag(7) == 1);
    CHECK(scene.flag(8) == 0);
    scene.update();
    CHECK(scene.woken() == Ids{200008});
    CHECK(scene.running->operate({200021}));
    CHECK(scene.flag(7) == 1);
    CHECK(scene.switched().size() == 3);

    CHECK(scene.running->operate({200023}));
    CHECK(scene.woken() == Ids{200007});
}

TEST_CASE("a switch turns its prop only where its record says so") {
    Scene scene;
    scene.add_switch(prop, 7, 2);
    scene.add_switch({200021}, 8, 1);
    scene.tables.switches.switches[0].flags = 0x10;
    scene.start();
    CHECK(scene.running->operate(prop));
    CHECK(scene.flag(7) == 1);
    CHECK(scene.switched() == std::vector<std::pair<std::uint32_t, bool>>{{200021, true}});
}

TEST_CASE("each prop of a ring is heard as it turns, with the sound of its switch or its own") {
    using Sounds = std::vector<SceneEvents::Sound>;
    Scene scene;
    scene.add_switch(prop, 7, 2);
    scene.add_switch({200021}, 8, 3);
    scene.add_switch({200022}, 9, 1);
    scene.tables.switches.switches[1].sound = 44;
    scene.tables.switches.switches[2].level_part = true;
    scene.start();
    CHECK(scene.running->operate(prop));
    const Sounds ring_sounds{{0, prop}, {44, SceneObjectId{200021}}};
    CHECK(scene.running->take_outcome(this_level).sounds == ring_sounds);
    scene.running->turn_switch(1, true);
    CHECK(scene.running->take_outcome(this_level).sounds.empty());
    scene.running->turn_switch(1, false);
    CHECK(scene.running->take_outcome(this_level + 1).sounds.empty());
    CHECK(scene.running->take_outcome(this_level).sounds.empty());
}

TEST_CASE("a switch that starts on sets its flag, one that works once stays, and one that is off does nothing") {
    Scene scene;
    scene.add_switch(prop, 7, 0, true);
    scene.add_switch({200021}, 8);
    scene.tables.switches.switches[1].once = true;
    scene.add_switch({200022}, 9);
    scene.tables.switches.switches[2].enabled = false;
    scene.trigger("wake", {200007}, 7);
    scene.start();
    CHECK(scene.flag(7) == 1);
    scene.update();
    CHECK(scene.woken() == Ids{200007});
    CHECK(scene.running->operate({200021}));
    CHECK(scene.running->operate({200021}));
    CHECK(scene.switched().size() == 1);
    CHECK(scene.flag(8) == 1);
    CHECK(scene.running->operate({200022}));
    CHECK(scene.switched().empty());
}

namespace {

constexpr std::int16_t key = 40;

// A switch with a key, whose flag is flag 7, and a player who may carry the key.
struct SceneWithALock : Scene {
    data::Character character;

    SceneWithALock(int lock_flags, bool has_key) {
        add_switch(prop, 7);
        lock().key = key;
        lock().flags = static_cast<std::uint8_t>(lock_flags);
        if (has_key) {
            character.give(key);
        }
    }
    SceneSwitches::Switch& lock() { return tables.switches.switches.front(); }
    // With no effects, the prop is a plain container.
    void add_trap(std::uint32_t effects = 1) {
        SceneTraps::Trap trap;
        trap.object = prop;
        trap.effects = effects;
        trap.armed = true;
        tables.traps.traps.push_back(trap);
    }
    // Returns whether a lock was there to open.
    bool open_lock() {
        return running->take_attempt() &&
               running->conclude(prop, rules::LockAttempt::Outcome::Solved, false, &character);
    }
    // Returns whether the switch is on afterwards.
    bool use() {
        if (!running) {
            start();
        }
        CHECK(running->operate(prop, &character));
        return flag(7) != 0;
    }
    std::vector<SceneEvents::AttachedItem> attached() { return running->take_outcome(this_level).attached; }
    // What the player is told since the last call, every time of the key.
    std::vector<Notice::Kind> told() {
        std::vector<Notice::Kind> kinds;
        for (const auto& notice : running->take_notices()) {
            CHECK(notice.item == data::Character::Carried{.item = key});
            kinds.push_back(notice.kind);
        }
        return kinds;
    }
};

using Told = std::vector<Notice::Kind>;

} // namespace

TEST_CASE("a switch with a key works for a player who carries it, and needs it only to go on") {
    SceneWithALock scene(0, false);
    CHECK(!scene.use());
    CHECK(scene.told() == Told{Notice::Kind::KeyMissing});
    CHECK(scene.running->operate(prop));
    CHECK(scene.told().empty());
    CHECK(scene.flag(7) == 0);
    CHECK(scene.running->can_operate(prop));
    scene.character.give(key);
    CHECK(scene.use());
    CHECK(scene.told() == Told{Notice::Kind::KeyUsed});
    CHECK(scene.character.carries(key));
    scene.character.take(key);
    CHECK(!scene.use());
    CHECK(scene.told().empty());
    CHECK(!scene.use());

    SceneWithALock both_ways(SceneSwitches::LockedBothWays, true);
    CHECK(both_ways.use());
    both_ways.character.take(key);
    CHECK(both_ways.use());
    both_ways.character.give(key);
    CHECK(!both_ways.use());
}

TEST_CASE("a switch that is disabled leaves the key alone") {
    SceneWithALock scene(SceneSwitches::ConsumesKey, true);
    scene.lock().enabled = false;
    CHECK(!scene.use());
    CHECK(scene.character.carries(key));
    CHECK(scene.told().empty());
}

TEST_CASE("a switch uses up one key, gives it back or stays unlocked as its record says") {
    SceneWithALock consuming(SceneSwitches::ConsumesKey, true);
    consuming.character.give(key);
    CHECK(consuming.use());
    CHECK(consuming.character.carries(key));
    CHECK(!consuming.use());
    CHECK(consuming.use());
    CHECK(!consuming.character.carries(key));
    CHECK(!consuming.use());
    CHECK(!consuming.use());

    SceneWithALock returning(SceneSwitches::ConsumesKey | SceneSwitches::GivesKeyBack, true);
    CHECK(returning.use());
    CHECK(!returning.character.carries(key));
    CHECK(!returning.use());
    CHECK(returning.character.carries(key));
    CHECK(returning.told() == Told{Notice::Kind::KeyUsed, Notice::Kind::Item});

    SceneWithALock staying(SceneSwitches::ConsumesKey | SceneSwitches::StaysUnlocked, true);
    CHECK(staying.use());
    CHECK(!staying.character.carries(key));
    staying.start_again();
    CHECK(!staying.use());
    CHECK(staying.use());
}

TEST_CASE("a lock that is dealt with stands in for the key of its switch") {
    constexpr int stands_in = SceneSwitches::StaysUnlocked | SceneSwitches::LockStandsIn;
    SceneWithALock forced(stands_in, false);
    forced.add_trap();
    CHECK(!forced.use());
    CHECK(forced.open_lock());
    CHECK(forced.flag(7) == 1);
    CHECK(!forced.use());
    CHECK(forced.use());

    // The key passes the lock, which then stands in for nothing: the switch keeps asking for the key.
    SceneWithALock passed(stands_in, true);
    passed.add_trap();
    CHECK(passed.use());
    CHECK_FALSE(passed.open_lock());
    passed.character.take(key);
    CHECK(!passed.use());
    CHECK(!passed.use());

    SceneWithALock plain(stands_in, false);
    plain.add_trap(0);
    CHECK(plain.use());

    SceneWithALock apart(0, false);
    apart.add_trap();
    CHECK(!apart.use());
    CHECK(apart.open_lock());
    CHECK(apart.running->take_outcome(this_level).opened == std::vector{prop});
    CHECK(apart.flag(7) == 0);
}

TEST_CASE("a switch holds the key that it has used up until it goes off, by whatever turns it") {
    using Attached = std::vector<SceneEvents::AttachedItem>;
    constexpr int holds = SceneSwitches::ConsumesKey | SceneSwitches::HoldsKey;
    SceneWithALock scene(holds, true);
    scene.lock().next = 2;
    scene.add_switch({200021}, 8, 1);
    CHECK(scene.use());
    CHECK(scene.attached() == Attached{{prop, key, true}});

    SUBCASE("a player") { CHECK(!scene.use()); }
    SUBCASE("its ring") { scene.running->operate({200021}, &scene.character); }
    SUBCASE("an event") { scene.running->turn_switch(1, false); }
    CHECK(scene.attached() == Attached{{prop, 0, false}});
    CHECK(!scene.character.carries(key));
}

TEST_CASE("the trap of a prop that is opened sets its flag, once") {
    Scene scene;
    SceneTraps::Trap trap;
    trap.object = prop;
    trap.state = 5;
    trap.armed = true;
    scene.tables.traps.traps.push_back(trap);
    trap.object = {200021};
    trap.armed = false;
    scene.tables.traps.traps.push_back(trap);
    scene.trigger("wake", {200007}, 5, SceneRepeat::Once);
    scene.update();
    CHECK(scene.running->can_operate(prop));
    CHECK(!scene.running->can_operate({200021}));
    CHECK(!scene.running->operate({200021}));
    CHECK(scene.flag(5) == 0);
    CHECK(scene.running->operate(prop));
    scene.update();
    const auto outcome = scene.running->take_outcome(this_level);
    CHECK(outcome.opened == std::vector{prop});
    CHECK(outcome.woken == std::vector<SceneObjectId>{{200007}});
    scene.flags.set(segment, 5, 0);
    CHECK(!scene.running->can_operate(prop));
    CHECK(!scene.running->operate(prop));
    CHECK(scene.flag(5) == 0);
}

namespace {

using Result = odl::rules::LockAttempt::Outcome;

SceneTraps::Trap trap_with(std::uint32_t effects, std::int8_t level, SceneObjectId object = prop) {
    SceneTraps::Trap trap;
    trap.object = object;
    trap.effects = effects;
    trap.level = level;
    trap.armed = true;
    return trap;
}

} // namespace

TEST_CASE("the first use of a prop rolls its lock or its trap, which then waits for an attempt") {
    using Attempt = SceneEvents::Attempt;
    Scene scene;
    const auto add = [&](std::uint32_t object, std::uint32_t effects, std::int8_t harmless_chance) {
        auto trap = trap_with(effects, 4, {object});
        trap.state = static_cast<std::int16_t>(object - 200000);
        trap.harmless_chance = harmless_chance;
        scene.tables.traps.traps.push_back(trap);
    };
    add(200021, 1U << 3, 0);
    add(200022, 1U, 0);
    add(200023, 1U << 3, 100);
    // The game knows 14 effects.
    add(200024, 1U << 14, 0);
    scene.start();

    for (int use = 0; use < 2; ++use) {
        CHECK(scene.running->operate({200021}));
        CHECK(scene.running->take_attempt() == Attempt{{200021}, 3, 4, false});
        CHECK_FALSE(scene.running->take_attempt());
        CHECK(scene.running->operate({200022}));
        CHECK(scene.running->take_attempt() == Attempt{{200022}, 0, 4, false});
    }
    CHECK(scene.running->can_operate({200021}));
    CHECK(scene.flag(21) == 0);
    CHECK(scene.running->take_outcome(this_level).opened.empty());

    CHECK(scene.running->operate({200023}));
    CHECK(scene.running->operate({200024}));
    CHECK_FALSE(scene.running->take_attempt());
    CHECK(scene.flag(23) == 1);
    CHECK(scene.running->take_outcome(this_level).opened == std::vector<SceneObjectId>{{200023}, {200024}});
    CHECK_FALSE(scene.running->can_operate({200023}));
}

TEST_CASE("a trap that is left without an effect spawns its ambush monster, with the ambush chance") {
    using Ambush = SceneEvents::Ambush;
    struct Given {
        std::uint32_t object;
        std::uint32_t effects;
        std::int8_t harmless_chance;
        std::int8_t ambush_chance;
        std::int16_t monster;
        std::uint8_t flags;
    };
    Scene scene;
    for (const auto& given : {Given{200021, 1U, 100, 100, 568, 1}, Given{200022, 0, 0, 100, 9, 0},
                              Given{200023, 1U, 100, 0, 9, 1}, Given{200024, 1U, 100, 100, 0, 1},
                              Given{200025, 1U << 3, 0, 100, 9, 1}}) {
        auto trap = trap_with(given.effects, 2, {given.object});
        trap.harmless_chance = given.harmless_chance;
        trap.ambush_chance = given.ambush_chance;
        trap.ambush_monster = given.monster;
        trap.flags = given.flags;
        scene.tables.traps.traps.push_back(trap);
    }
    scene.start();

    for (std::uint32_t object = 200021; object <= 200024; ++object) {
        CHECK(scene.running->operate({object}));
        CHECK_FALSE(scene.running->take_attempt());
    }
    CHECK(scene.running->operate({200025}));
    CHECK(scene.running->take_attempt());
    CHECK(scene.running->take_outcome(this_level + 1).ambushes.empty());
    const auto outcome = scene.running->take_outcome(this_level);
    CHECK(outcome.ambushes == std::vector<Ambush>{{{200021}, 568, true}, {{200022}, 9, false}});
    CHECK(outcome.opened == std::vector<SceneObjectId>{{200021}, {200022}, {200023}, {200024}});

    CHECK(scene.running->conclude({200025}, rules::LockAttempt::Outcome::Solved, false));
    CHECK(scene.running->take_outcome(this_level).ambushes.empty());
}

TEST_CASE("a record of several effects keeps one of them for good, whichever") {
    std::set<int> kept;
    for (int time = 0; time < 200; ++time) {
        Scene scene;
        scene.tables.traps.traps.push_back(trap_with(1U | 1U << 5 | 1U << 13, 2));
        scene.start();
        scene.running->operate(prop);
        const auto first = scene.running->take_attempt();
        REQUIRE(first);
        scene.running->operate(prop);
        CHECK(scene.running->take_attempt() == first);
        kept.insert(first->effect);
    }
    CHECK(kept == std::set{0, 5, 13});
}

TEST_CASE("what an attempt at a lock or a trap comes to") {
    struct Case {
        Result result;
        bool steam;
        bool lock;
        bool opens;
        bool goes_off;
        bool jams;
    };
    for (const auto& given : {Case{Result::Solved, false, true, true, false, false},
                              Case{Result::Missed, false, true, false, false, false},
                              Case{Result::Failed, false, true, false, false, true},
                              Case{Result::BashFailed, false, true, false, false, false},
                              Case{Result::Bashed, false, true, true, false, false},
                              Case{Result::Failed, true, true, false, false, true},
                              Case{Result::BashFailed, true, true, false, false, false},
                              Case{Result::Bashed, true, true, true, false, false},
                              Case{Result::Solved, false, false, true, false, false},
                              Case{Result::Missed, false, false, false, false, false},
                              Case{Result::Failed, false, false, false, true, false},
                              Case{Result::BashFailed, false, false, false, true, false},
                              Case{Result::Bashed, false, false, true, true, false},
                              Case{Result::Solved, true, false, true, false, false},
                              Case{Result::Failed, true, false, false, true, false},
                              Case{Result::BashFailed, true, false, false, true, false},
                              Case{Result::Bashed, true, false, true, false, false}}) {
        CAPTURE(static_cast<int>(given.result));
        CAPTURE(given.steam);
        CAPTURE(given.lock);
        Scene scene;
        auto trap = trap_with(given.lock ? 1U : 1U << 7, 3);
        trap.state = 5;
        trap.treasure = 9;
        scene.tables.traps.traps.push_back(trap);
        scene.start();
        scene.running->conclude(prop, Result::Solved, given.steam);
        CHECK(scene.running->can_operate(prop));

        scene.running->operate(prop);
        REQUIRE(scene.running->take_attempt());
        scene.running->conclude(prop, given.result, given.steam);
        const auto outcome = scene.running->take_outcome(this_level);
        CHECK(outcome.opened == (given.opens ? std::vector{prop} : std::vector<SceneObjectId>{}));
        CHECK(outcome.treasures.size() == (given.opens ? 1 : 0));
        CHECK(outcome.sprung == (given.goes_off ? std::vector{SceneEvents::Sprung{prop, 7, 3}}
                                                : std::vector<SceneEvents::Sprung>{}));
        CHECK(scene.flag(5) == (given.opens ? 1 : 0));
        CHECK(scene.running->can_operate(prop) == !given.opens);
        scene.running->operate(prop);
        const auto again = scene.running->take_attempt();
        CHECK(again.has_value() == !given.opens);
        CHECK((again && again->jammed) == given.jams);
    }
}

TEST_CASE("a trap that wears out is dealt with once it has gone off more than twice its level") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Scene scene;
        auto trap = trap_with(1U << 2, 1);
        trap.has_wear = true;
        scene.tables.traps.traps.push_back(trap);
        scene.tables.traps.traps.push_back(trap_with(1U << 2, 1, {200021}));
        scene.start();
        scene.running->operate(prop);
        scene.running->operate({200021});
        const auto opens_by = [&](Result result, SceneObjectId object = prop) {
            scene.running->conclude(object, result, steam);
            const auto outcome = scene.running->take_outcome(this_level);
            CHECK(outcome.sprung.size() == 1);
            return !outcome.opened.empty();
        };
        // A Bash that fails counts in Steam alone.
        CHECK_FALSE(opens_by(Result::BashFailed));
        for (int time = steam ? 1 : 0; time < 3; ++time) {
            CHECK_FALSE(opens_by(Result::Failed));
        }
        CHECK(opens_by(Result::Failed));

        for (int time = 0; time < 10; ++time) {
            CHECK_FALSE(opens_by(Result::Failed, {200021}));
        }
    }
}

TEST_CASE("a lock or a trap that waits is as it was rolled when the player comes back to the segment") {
    using Attempt = SceneEvents::Attempt;
    using Rolled = data::SegmentState::RolledTrap;
    constexpr std::uint32_t several_flags = 1U << 2 | 1U << 5 | 1U << 9 | 1U << 13;
    Scene scene;
    scene.tables.traps.traps.push_back(trap_with(several_flags, 2));
    auto wearing = trap_with(1U << 2, 1, {200021});
    wearing.has_wear = true;
    scene.tables.traps.traps.push_back(wearing);
    scene.tables.traps.traps.push_back(trap_with(1U, 3, {200022}));
    scene.tables.traps.traps.push_back(trap_with(1U << 4, 3, {200023}));
    scene.tables.traps.traps.push_back(trap_with(1U << 4, 3, {200024}));
    scene.start();
    scene.running->operate(prop);
    const auto kept = scene.running->take_attempt();
    REQUIRE(kept);
    for (const std::uint32_t object : {200021U, 200021U, 200022U}) {
        scene.running->operate({object});
        scene.running->conclude({object}, Result::Failed, false);
    }
    // Trap 3 is not used, and trap 4 is dealt with.
    scene.running->operate({200024});
    scene.running->conclude({200024}, Result::Solved, false);
    scene.running->take_outcome(this_level);
    CHECK(scene.running->state().rolled_traps ==
          std::vector<Rolled>{{0, kept->effect, false, 0}, {1, 2, false, 2}, {2, 0, true, 0}});

    for (int time = 0; time < 20; ++time) {
        scene.start_again();
        scene.running->operate(prop);
        CHECK(scene.running->take_attempt() == kept);
    }
    scene.running->operate({200022});
    CHECK(scene.running->take_attempt() == Attempt{{200022}, 0, 3, true});
    // The trap of level 1 has gone off twice, and gives way when it goes off after the third time.
    scene.running->take_outcome(this_level);
    scene.running->conclude({200021}, Result::Failed, false);
    CHECK(scene.running->take_outcome(this_level).opened.empty());
    scene.running->conclude({200021}, Result::Failed, false);
    CHECK(scene.running->take_outcome(this_level).opened == std::vector<SceneObjectId>{{200021}});

    // What the tables do not have is passed over: an effect that is not of the record, a trap that is not there,
    // one that is dealt with, and an effect that the game does not know.
    data::SegmentState odd;
    odd.traps = {3};
    odd.rolled_traps = {{0, 3, false, 0}, {9, 2, false, 0}, {3, 4, false, 0}, {4, 14, false, 0}, {4, -1, false, 0},
                        {1, 2, false, -5}};
    scene.start(&odd);
    CHECK(scene.running->state().rolled_traps == std::vector<Rolled>{{1, 2, false, 0}});
}

TEST_CASE("a switch behind a lock is operated once the lock is dealt with") {
    Scene scene;
    scene.add_switch(prop, 7);
    scene.tables.traps.traps.push_back(trap_with(1U, 2));
    scene.start();
    CHECK(scene.running->operate(prop));
    CHECK(scene.flag(7) == 0);
    scene.running->conclude(prop, Result::Missed, false);
    CHECK(scene.flag(7) == 0);
    scene.running->conclude(prop, Result::Solved, false);
    CHECK(scene.flag(7) == 1);
    scene.running->take_attempt();

    CHECK(scene.running->operate(prop));
    CHECK(scene.flag(7) == 0);
    CHECK_FALSE(scene.running->take_attempt());
}

TEST_CASE("a switch that is a part of the level is no prop of the same number") {
    Scene scene;
    scene.add_switch(prop, 7);
    scene.tables.switches.switches.back().level_part = true;
    scene.start();
    CHECK(!scene.running->can_operate(prop));
    CHECK(!scene.running->operate(prop));
}

TEST_CASE("an event sets flags, and triggers that follow them run") {
    Scene scene;
    const auto first = scene.trigger("set", {10, 1});
    scene.trigger("toggle", {11}, 10);
    scene.trigger("run", {1}, 11, SceneRepeat::Once);
    scene.trigger("wake", {200007}, 11);
    scene.area(0, first, Watch::Player, SceneRepeat::Once);
    scene.player_at(50);
    scene.update();
    CHECK(scene.flag(10) == 1);
    CHECK(scene.flag(11) == 1);
    CHECK(scene.woken() == Ids{200007});
    scene.update();
    CHECK(scene.woken().empty());
}

TEST_CASE("a creature in an area runs a trigger again and again that a player runs only as they come in") {
    Scene scene;
    scene.area(0, scene.trigger("wake", {200007}, 0, SceneRepeat::Always, Condition::Rising), Watch::OtherCreature);
    scene.occupants = {{{50, 50, 50}, sleeper}};
    scene.update();
    CHECK(scene.woken() == Ids{200007});
    scene.update();
    CHECK(scene.woken() == Ids{200007});
}

TEST_CASE("an area that works once runs its trigger once, and an event that runs a trigger uses that up too") {
    Scene scene;
    const auto waking = scene.trigger("wake", {200007}, 5, SceneRepeat::Once);
    scene.area(0, scene.trigger("run", {waking}), Watch::Player, SceneRepeat::Once);
    scene.player_at(50);
    scene.update();
    CHECK(scene.woken() == Ids{200007});
    scene.update();
    CHECK(scene.woken().empty());
    scene.flags.set(segment, 5, 1);
    scene.update();
    CHECK(scene.woken().empty());
}

TEST_CASE("an event goes on once the trigger that it runs is over") {
    Scene scene;
    const auto innermost = scene.trigger("toggle", {4});
    const auto inner = scene.trigger("run and set", {innermost, 3, 7});
    scene.trigger("run and set", {inner, 3, 8}, 9);
    scene.change(9);
    CHECK(scene.flag(4) == 1);
    CHECK(scene.flag(3) == 8);
}

TEST_CASE("an event jumps by a flag or by where the player is, and passes over what is not known") {
    const auto sets = [](const std::string& event, bool flag_is_set, float player) {
        Scene scene;
        const auto one = scene.area(0, 0, Watch::NamedCreature);
        CHECK(one == 1);
        // The arguments are a flag or the area, and the two flags with what they are set to.
        const auto called = scene.trigger(event, {1, 21, 22, 1});
        scene.tables.bounds.areas.push_back(scene.tables.bounds.areas[0]);
        scene.tables.bounds.areas[1].trigger = called;
        scene.tables.bounds.areas[1].watch = Watch::Player;
        scene.tables.bounds.areas[1].min.x = -1000;
        scene.flags.set(segment, 1, flag_is_set ? 1 : 0);
        scene.player_at(player);
        scene.update();
        return std::pair(scene.flag(21), scene.flag(22));
    };
    CHECK(sets("jump if set", false, -500) == std::pair(1, 0));
    CHECK(sets("jump if set", true, -500) == std::pair(0, 1));
    CHECK(sets("jump if inside", false, -500) == std::pair(1, 0));
    CHECK(sets("jump if inside", false, 50) == std::pair(0, 1));
    CHECK(sets("jump", false, -500) == std::pair(0, 1));
}

TEST_CASE("an event turns records of the scene on and off") {
    Scene scene;
    const auto on = scene.trigger("trigger on", {4}, 1);
    const auto off = scene.trigger("trigger off", {4}, 2);
    CHECK(on + off == 3);
    scene.trigger("area off", {1}, 3);
    scene.trigger("wake", {200007}, 4);
    scene.trigger("area on", {1}, 5);
    scene.trigger("switch off", {1}, 6);
    scene.trigger("switch on", {1}, 7);
    scene.area(8, 0);
    scene.add_switch(prop, 9);
    scene.player_at(50);
    const auto change = [&](std::int32_t flag, std::int32_t value) {
        scene.flags.set(segment, flag, value);
        scene.update();
    };
    scene.update();
    change(2, 1);
    change(4, 1);
    CHECK(scene.woken().empty());
    change(1, 1);
    scene.update();
    CHECK(scene.woken() == Ids{200007});

    change(3, 1);
    scene.player_at(500);
    scene.update();
    CHECK(scene.flag(8) == 1);
    change(5, 1);
    scene.update();
    CHECK(scene.flag(8) == 0);

    change(6, 1);
    scene.running->operate(prop);
    CHECK(scene.flag(9) == 0);
    change(7, 1);
    scene.running->operate(prop);
    CHECK(scene.flag(9) == 1);
}

TEST_CASE("an event that sets a switch has the triggers of its flag run even if nothing changes") {
    Scene scene;
    scene.trigger("switch", {1, 1}, 1);
    scene.trigger("turn", {1}, 2);
    scene.trigger("wake", {200007}, 9, SceneRepeat::Always, Condition::Rising);
    scene.add_switch(prop, 9, 0, true);
    scene.update();
    CHECK(scene.woken() == Ids{200007});
    scene.flags.set(segment, 1, 1);
    scene.update();
    const auto outcome = scene.running->take_outcome(this_level);
    CHECK(outcome.switched.empty());
    CHECK(outcome.woken.size() == 1);
    scene.flags.set(segment, 2, 1);
    scene.update();
    CHECK(scene.flag(9) == 0);
    CHECK(scene.switched() == std::vector<std::pair<std::uint32_t, bool>>{{200020, false}});
}

TEST_CASE("scene logic that is broken or runs in circles comes to an end") {
    Scene scene;
    // A trigger that runs itself, and areas that name records that do not exist.
    scene.area(0, scene.trigger("run", {1}));
    scene.area(0, 99);
    scene.area(-7, 0);
    scene.area(300, 0);
    scene.trigger("no such event", {}, 0);
    for (const auto* event : {"switch", "turn", "trigger on", "area off", "switch off", "run", "jump if inside", "walk",
                              "area to prop", "jump if switch", "match", "runes", "place", "hurt"}) {
        scene.area(0, scene.trigger(event, {-5, 1, 1, 1}));
        scene.area(0, scene.trigger(event, {5000, 1, 1, 1}));
    }
    // A loop of switches that never leads back to the first one.
    scene.add_switch(prop, 7, 2);
    scene.add_switch({200021}, 8, 3);
    scene.add_switch({200022}, 8, 2);
    scene.add_switch({200023}, -99, 77);
    // Arguments out of range.
    scene.scripts.events[0].instructions[0].arguments = {31, 32, 60000};
    scene.area(0, scene.trigger("wake", {1}));
    scene.player_at(50);
    scene.update();
    scene.running->operate(prop);
    scene.running->operate({200023});
    CHECK(scene.flag(7) == 1);
    CHECK(scene.woken(1).empty());
}

TEST_CASE("an event waits for as long as it says, and then goes on") {
    Scene scene;
    scene.trigger("wait", {500, 1, 2, 1}, 9);
    scene.change(9);
    CHECK(scene.flag(1) == 1);
    scene.update(this_level, 0.4F);
    CHECK(scene.flag(2) == 0);
    scene.update(this_level, 0.2F);
    CHECK(scene.flag(2) == 1);
}

TEST_CASE("an event sends a door on its way and goes on once it has arrived") {
    constexpr SceneObjectId door{200031};
    for (const bool opens : {true, false}) {
        Scene scene;
        scene.trigger(opens ? "open" : "shut", {200031, 6, 12, 34, 5, 1}, 9);
        scene.change(9);
        CHECK(scene.running->take_outcome(1).doors.empty());
        CHECK(scene.running->take_outcome(this_level).doors ==
              std::vector<SceneEvents::SentDoor>{{door, std::nullopt, opens, 6.0F, std::nullopt, false, 34}});
        scene.update(this_level, 10.0F);
        CHECK(scene.flag(5) == 0);
        scene.running->door_arrived({200099}, opens, true);
        CHECK(scene.flag(5) == 0);
        scene.running->door_arrived(door, opens, true);
        CHECK(scene.flag(5) == 1);
        // The waypoint at the door closes with it.
        CHECK(scene.running->take_outcome(this_level).waypoints ==
              std::vector<SceneEvents::DoorWaypoint>{{door, 12, !opens}});
    }
}

TEST_CASE("two doors go together, the second in the level of the first") {
    Scene scene;
    scene.trigger("open two", {200031, 700032, 4, 12, 2, 5, 1}, 9);
    scene.change(9);
    CHECK(scene.running->take_outcome(this_level).doors ==
          std::vector<SceneEvents::SentDoor>{{{200031}, SceneObjectId{200032}, true, 4.0F, std::nullopt, false, 2}});
    scene.running->door_arrived({200032}, true, true);
    CHECK(scene.flag(5) == 0);
    scene.running->door_arrived({200031}, true, true);
    CHECK(scene.flag(5) == 1);
    CHECK(scene.running->take_outcome(this_level).waypoints ==
          std::vector<SceneEvents::DoorWaypoint>{{{200031}, 12, false}});
}

TEST_CASE("an event that sends a door takes it from the event that was waiting for it") {
    Scene scene;
    scene.trigger("open", {200031, 4, 0, 0, 5, 1}, 9);
    scene.trigger("shut", {200031, 4, 0, 0, 6, 1}, 10);
    scene.change(9);
    scene.change(10);
    scene.running->door_arrived({200031}, false, true);
    CHECK(scene.flag(6) == 1);
    scene.running->door_arrived({200031}, true, true);
    CHECK(scene.flag(5) == 0);
    CHECK(scene.running->take_outcome(this_level).waypoints.empty());
}

TEST_CASE("a door is moved a limited way, and the other way once it is at an end") {
    constexpr SceneObjectId door{200031};
    Scene scene;
    scene.trigger("move", {200031, 3, 12, 8, 0, 0, 3, 5, 1}, 9);
    const auto sent = [&] {
        scene.change(9);
        const auto doors = scene.running->take_outcome(this_level).doors;
        REQUIRE(doors.size() == 1);
        return doors.front();
    };
    // As far as three frames of the game take it at 35 ms each.
    CHECK(sent() == SceneEvents::SentDoor{door, std::nullopt, true, 3.0F, 9.0F, false, 3});
    scene.running->door_arrived(door, true, false);
    CHECK(scene.flag(5) == 1);
    CHECK(scene.running->take_outcome(this_level).waypoints.empty());
    CHECK(sent().open);
    scene.running->door_arrived(door, true, true);
    CHECK(scene.running->take_outcome(this_level).waypoints ==
          std::vector<SceneEvents::DoorWaypoint>{{door, 12, false}});
    CHECK(!sent().open);
    // A door that was blocked turns round again.
    scene.running->door_arrived(door, true, false);
    CHECK(sent().open);
}

TEST_CASE("an event puts whoever set it off elsewhere in the segment, or every player") {
    Scene scene;
    const auto level_trigger = scene.trigger("go", {100, 200, 300, 3, 1}, 9);
    scene.area(0, level_trigger, Watch::Creature);
    scene.trigger("all go", {1, 2, 3, -1, 0}, 10);
    const SceneEvents::Teleport there{std::nullopt, 3, {100, 200, 300}, true};

    // No player character ran this trigger.
    scene.change(9);
    CHECK(!scene.running->take_player_teleport());
    CHECK(scene.running->take_outcome(this_level).teleports.empty());

    scene.player_at(50);
    scene.update();
    CHECK(scene.running->take_player_teleport() == there);
    CHECK(!scene.running->take_player_teleport());

    scene.occupants = {{{50, 50, 50}, sleeper}};
    scene.update();
    CHECK(!scene.running->take_player_teleport());
    auto creature_case = there;
    creature_case.creature = sleeper;
    CHECK(scene.running->take_outcome(this_level).teleports == std::vector{creature_case});

    scene.occupants.clear();
    scene.change(10);
    CHECK(scene.running->take_player_teleport() ==
          SceneEvents::Teleport{std::nullopt, SceneBounds::terrain, {1, 2, 3}, false});
}

TEST_CASE("an event shows and hides a prop of its level, and a change that no trigger of the game asks for does "
          "nothing") {
    Scene scene;
    scene.trigger("change", {200020, 1, 0, 0}, 9);
    scene.trigger("change", {200020, 1, 7, 0}, 10);
    scene.trigger("change", {300004, 1, 1, 0}, 11);
    for (const std::int32_t change : {0, 3, 4, 5, 9}) {
        scene.trigger("change", {200020, change, 1, 1}, 12);
    }
    scene.trigger("change", {0, 1, 1, 0}, 12);
    using Shown = std::vector<SceneEvents::ShownProp>;

    scene.change(9);
    scene.change(10);
    scene.change(11);
    scene.change(12);
    const auto outcome = scene.running->take_outcome(this_level);
    CHECK(outcome.shown == Shown{{prop, false}, {prop, true}});
    CHECK(outcome.changed.empty());
    CHECK(scene.running->take_outcome(this_level).shown.empty());
    CHECK(scene.running->take_outcome(3).shown == Shown{{SceneObjectId{300004}, true}});
}

TEST_CASE("an event takes a prop out of the way, and fades it by 64 of 255 a second") {
    Scene scene;
    scene.trigger("change", {200020, 2, 0, 0}, 9);
    scene.trigger("change", {200020, 6, 96, 0}, 10);
    scene.trigger("change", {200020, 7, 255, 0}, 11);
    scene.trigger("change", {200021, 8, 0, 0}, 12, SceneRepeat::Always, Condition::Rising);
    scene.trigger("change", {200021, 8, 1, 0}, 12, SceneRepeat::Always, Condition::Falling);
    scene.trigger("change", {200021, 6, 96, 0}, 13);
    const SceneObjectId door{200021};
    const auto changed = [&] { return scene.running->take_outcome(this_level).changed; };
    const auto transparency = [&](SceneObjectId of) { return doctest::Approx(scene.running->transparency(of)); };

    scene.change(9);
    CHECK(scene.running->is_passable(prop));
    CHECK(changed() == std::vector{prop});
    CHECK(scene.running->moving_objects() == std::set<std::uint32_t>{prop.value, door.value});

    // An opaque prop cannot be faded down.
    scene.change(10);
    scene.update(this_level, 1.0F);
    CHECK(transparency(prop) == 0);
    CHECK(changed().empty());

    scene.change(11);
    scene.update(this_level, 1.0F);
    CHECK(transparency(prop) == 64);
    CHECK(changed() == std::vector{prop});
    scene.start_again();
    CHECK(scene.running->is_passable(prop));
    CHECK(changed() == std::vector{prop});
    scene.update(this_level, 3.5F);
    CHECK(transparency(prop) == SceneEvents::not_drawn);
    changed();
    scene.update(this_level, 1.0F);
    CHECK(changed().empty());

    scene.change(12);
    CHECK(scene.running->is_passable(door));
    scene.change(12);
    CHECK(!scene.running->is_passable(door));

    scene.running->set_made_transparency(door, SceneEvents::not_drawn);
    CHECK(transparency(door) == SceneEvents::not_drawn);
    scene.change(13);
    scene.update(this_level, 1.0F);
    CHECK(transparency(door) == 191);
    scene.update(this_level, 2.0F);
    CHECK(transparency(door) == 96);
}

TEST_CASE("in the shadow ruins a flag is set once two others are, and the areas 255 to 266 count a dead player") {
    constexpr std::int32_t shadow_ruins = 45;
    for (const auto in_segment : {segment, shadow_ruins}) {
        CAPTURE(in_segment);
        Scene scene;
        // The areas 254, 255, 266 and 267 set the flags 1 to 4.
        for (int number = 1; number <= 267; ++number) {
            scene.area(number == 254 ? 1 : number == 255 ? 2 : number == 266 ? 3 : number == 267 ? 4 : 5, 0);
        }
        scene.running.emplace(in_segment, scene.tables, scene.scripts, scene.flags);
        const auto flag = [&](std::int32_t number) { return scene.flags.get(in_segment, number); };
        const auto update = [&](const std::optional<formats::Vec3>& dead_player) {
            scene.running->update(
                0.0F, this_level, {}, [](SceneObjectId) { return false; }, nullptr, dead_player);
        };

        update(formats::Vec3{50, 50, 50});
        const int counted = in_segment == shadow_ruins ? 1 : 0;
        CHECK(flag(1) == 0);
        CHECK(flag(2) == counted);
        CHECK(flag(3) == counted);
        CHECK(flag(4) == 0);
        update(std::nullopt);
        CHECK(flag(2) == 0);

        scene.flags.set(in_segment, 126, 1);
        update(std::nullopt);
        CHECK(flag(137) == 0);
        scene.flags.set(in_segment, 136, 1);
        update(std::nullopt);
        CHECK(flag(137) == counted);
    }
}

TEST_CASE("an event sends a prop on a walk, from where it is or from where its walk would end") {
    Scene scene;
    // 30 up at 10 a second.
    scene.trigger("walk", {200020, 0, 30, 0, -2, 10}, 9);
    scene.trigger("walk", {0, 0, 30, 0, -2, 10}, 9);
    const auto up = [&] { return doctest::Approx(scene.running->prop_offset(prop).y); };

    scene.change(9);
    CHECK(up() == 0);
    scene.update(this_level, 1.0F);
    CHECK(up() == 10);
    CHECK(scene.running->take_outcome(1).walked.empty());
    CHECK(scene.running->take_outcome(this_level).walked == std::vector{prop});

    scene.change(9);
    scene.update(this_level, 4.0F);
    CHECK(up() == 50);
    // With less than one unit left, the prop is at its destination.
    scene.update(this_level, 0.95F);
    CHECK(scene.running->prop_offset(prop) == formats::Vec3{0, 60, 0});
    scene.running->take_outcome(this_level);
    scene.update(this_level, 1.0F);
    CHECK(scene.running->take_outcome(this_level).walked.empty());

    scene.change(9);
    scene.update(this_level, 100.0F);
    CHECK(scene.running->prop_offset(prop) == formats::Vec3{0, 90, 0});
    CHECK(scene.running->prop_offset({200021}) == formats::Vec3{});
}

TEST_CASE("a prop walks to a place of the level once the scene has said where it was made") {
    Scene scene;
    scene.trigger("walk", {200020, 100, 200, 300, 2, 1000}, 9);
    scene.change(9);
    scene.update(this_level, 1.0F);
    CHECK(scene.running->prop_offset(prop) == formats::Vec3{});

    scene.running->place_prop(prop, {100, 150, 320});
    scene.change(9);
    scene.update(this_level, 1.0F);
    CHECK(scene.running->prop_offset(prop) == formats::Vec3{0, 50, -20});
}

TEST_CASE("an event turns a prop on and off, or breaks it, also for a scene that starts later") {
    Scene scene;
    scene.trigger("turn prop", {200020, 19}, 8);
    scene.trigger("turn prop", {200020, 21}, 9);
    scene.trigger("turn prop", {200020, 22}, 10);
    scene.trigger("break prop", {200021}, 10);
    using Switched = std::vector<std::pair<std::uint32_t, bool>>;
    CHECK_FALSE((scene.start(), scene.running->has_turned_on(prop, false)));
    scene.change(8);
    CHECK(scene.switched() == Switched{{prop.value, true}});
    CHECK(scene.running->has_turned_on(prop, false));
    scene.start_again();
    CHECK(scene.running->has_turned_on(prop, false));
    CHECK(scene.switched() == Switched{{prop.value, true}});
    scene.change(9);
    CHECK(scene.switched() == Switched{{prop.value, false}});
    CHECK_FALSE(scene.running->has_turned_on(prop, false));
    scene.change(10);
    CHECK(scene.switched() == Switched{{200021, true}});
}

TEST_CASE("nobody uses a prop that an event has said nobody can, until another says otherwise") {
    Scene scene;
    scene.add_switch(prop, 3);
    scene.trigger("usable", {200020, 0}, 8);
    scene.trigger("usable", {200020, 1}, 9);
    scene.start();
    CHECK(!scene.running->usable(prop));
    scene.change(8);
    CHECK(scene.running->usable(prop) == false);
    scene.start_again();
    CHECK_FALSE(scene.running->operate(prop));
    CHECK(scene.flag(3) == 0);
    scene.change(9);
    CHECK(scene.running->usable(prop) == true);
    CHECK(scene.running->operate(prop));
    CHECK(scene.flag(3) == 1);
}

TEST_CASE("two props that an event swaps have each other's place, also where nobody has been yet") {
    constexpr SceneObjectId other{200021}, third{200022};
    Scene scene;
    scene.trigger("swap props", {200020, 200021}, 8);
    scene.trigger("swap props", {200021, 200022}, 9);
    scene.trigger("walk", {200020, 0, 30, 0, -2, 1000}, 10);
    const formats::Vec3 first_place{100, 0, 0}, second_place{0, 50, 7}, third_place{1, 2, 3};
    const auto place_men = [&] {
        scene.running->place_prop(prop, first_place);
        scene.running->place_prop(other, second_place);
        scene.running->place_prop(third, third_place);
    };
    const auto are_at = [&](const formats::Vec3& one, const formats::Vec3& two, const formats::Vec3& three) {
        CHECK(scene.running->prop_position(prop) == one);
        CHECK(scene.running->prop_position(other) == two);
        CHECK(scene.running->prop_position(third) == three);
    };
    scene.start();
    CHECK(scene.running->moving_objects() == std::set<std::uint32_t>{200020, 200021, 200022});
    scene.change(8);
    CHECK(!scene.running->prop_position(prop));
    CHECK(scene.running->prop_offset(prop) == formats::Vec3{});
    CHECK(scene.running->take_outcome(this_level).walked == std::vector{prop, other});
    place_men();
    are_at(second_place, first_place, third_place);
    CHECK(scene.running->prop_offset(prop) == second_place - first_place);

    scene.change(9);
    are_at(second_place, third_place, first_place);
    scene.start_again();
    CHECK(scene.running->take_outcome(this_level).walked == std::vector{prop, other, third});
    place_men();
    are_at(second_place, third_place, first_place);
    scene.change(10);
    scene.update(this_level, 1.0F);
    are_at(second_place + formats::Vec3{0, 30, 0}, third_place, first_place);

    // Back where it was placed.
    scene.change(8);
    scene.change(9);
    scene.change(8);
    CHECK(scene.running->prop_position(prop) == first_place);
}

TEST_CASE("a prop that an event sets circling goes round a point for good, the more tilted the later it began") {
    Scene scene;
    // A quarter of a turn a second one way, and half a turn the other way.
    scene.trigger("circle", {200020, 1000, 50, 2000, 2, 256, 100, 0}, 9);
    scene.trigger("circle", {200021, 1000, 80, 2000, 2, -512, 10, 256}, 9);
    scene.start();
    scene.running->place_prop(prop, {7, 7, 7});
    scene.change(9);
    const auto is_at = [&](SceneObjectId object, const formats::Vec3& place, float tilt) {
        const auto at = scene.running->prop_position(object);
        REQUIRE(at);
        CHECK(length(*at - place) < 0.01F);
        REQUIRE(scene.running->circle_of(object) != nullptr);
        CHECK(scene.running->circle_of(object)->tilt() == tilt);
    };
    is_at(prop, {1000, 50, 2100}, 0);
    is_at({200021}, {1010, 80, 2000}, 256 + 128);
    CHECK(scene.running->circle_of({200022}) == nullptr);
    scene.update(this_level, 1.0F);
    scene.update(this_level, 0.0F);
    is_at(prop, {1100, 50, 2000}, 256);
    is_at({200021}, {990, 80, 2000}, -256 + 128);
    CHECK(scene.running->prop_offset(prop) == *scene.running->prop_position(prop) - formats::Vec3{7, 7, 7});
    CHECK(scene.running->take_outcome(this_level).walked == std::vector<SceneObjectId>{prop, {200021}});
    scene.start_again();
    CHECK(scene.running->take_outcome(this_level).walked == std::vector<SceneObjectId>{prop, {200021}});
    is_at(prop, {1100, 50, 2000}, 256);
}

TEST_CASE("an event launches an effect at a prop, from its bone along an angle, or from a place to another") {
    using Launched = SceneEvents::Launched;
    constexpr std::int32_t terrain = formats::SceneBounds::terrain;
    Scene scene;
    scene.trigger("at prop", {121, 63, -1, 200020, 2078}, 7);
    scene.trigger("from prop", {25, 19, 18, 200020, 256}, 8);
    scene.trigger("from place", {123, 54, 0, 10, 20, 30, 11, 40, 30, 2}, 9);
    scene.trigger("from place", {33, 36, 38, 10, 0, 30, 0, 128, 0, terrain}, 10);
    // No effect, no such kind, no prop.
    scene.trigger("from place", {-1, -1, -1, 10, 20, 30, 11, 40, 30, 2}, 11);
    scene.trigger("at prop", {256, 0, 0, 200020, 1}, 11);
    scene.trigger("at prop", {121, 0, 0, 0, 1}, 11);
    scene.start();
    const auto launched_by = [&](std::int32_t flag, std::uint32_t level) {
        scene.change(flag);
        return scene.running->take_outcome(level).launched;
    };
    CHECK(launched_by(7, this_level) ==
          std::vector{Launched{.kind = 121, .sound = 63, .level = 2, .prop = prop, .direction = {0, 2078, 0}}});
    const auto fire = launched_by(8, this_level);
    REQUIRE(fire.size() == 1);
    CHECK(fire[0].spell == 18);
    CHECK(fire[0].sound == 19);
    CHECK(fire[0].is_from_bone);
    CHECK(length(fire[0].direction - formats::Vec3{2048, 0, 0}) < 0.01F);
    CHECK(launched_by(9, this_level) ==
          std::vector{Launched{.kind = 123, .sound = 54, .level = 2, .from = {10, 20, 30}, .direction = {1, 20, 0}}});
    CHECK(launched_by(10, 0) ==
          std::vector{Launched{.kind = 33,
                               .sound = 36,
                               .spell = 38,
                               .from = {10, 0, 30},
                               .snaps_to_ground = true,
                               .direction = {0, 128, 0}}});
    CHECK(launched_by(11, this_level).empty());
    // Nobody sees what is launched on another level, and it does not wait for the player.
    CHECK(launched_by(7, 3).empty());
    CHECK(scene.running->take_outcome(this_level).launched.empty());
}

TEST_CASE("an event gives a prop a light and joins props with beams, which it ends by their number") {
    using Beam = data::SegmentState::Beam;
    Scene scene;
    scene.trigger("light", {200020, 160, 255, 180, 300}, 7);
    scene.trigger("beam", {0, 5, 200020, 20, 200021, 7, 256}, 8);
    scene.trigger("beam", {1, 6, 200020, 7, 200021, 7, 0}, 8);
    scene.trigger("beam", {1, 5, 200020, 20, 0, 7, 0}, 8);
    scene.trigger("beam", {-1, 5, 0, 0, 0, 0, 0}, 9);
    scene.start();
    CHECK(scene.running->light_of(prop) == nullptr);
    scene.change(7);
    scene.change(8);
    scene.start_again();
    REQUIRE(scene.running->light_of(prop) != nullptr);
    CHECK(*scene.running->light_of(prop) == data::SegmentState::AddedLight{160, {255, 180, 255}});
    CHECK(scene.running->light_of({200021}) == nullptr);
    const Beam blue{0, 5, prop, 20, {200021}, 7, 256}, yellow{1, 6, prop, 7, {200021}, 7, 0};
    const auto beams = [&] { return std::vector(scene.running->beams().begin(), scene.running->beams().end()); };
    CHECK(beams() == std::vector{blue, yellow});
    scene.change(9);
    CHECK(beams() == std::vector{yellow});
    for (int i = 0; i < 40; ++i) {
        scene.change(8);
    }
    CHECK(beams().size() == 32);
}

TEST_CASE("whoever is in the box of a doorway is pushed out of it for as long as an event has the door on its way") {
    using Pushes = std::vector<SceneEvents::Push>;
    Scene scene;
    constexpr SceneObjectId door{200003};
    // The box spans 0 to 100. 400 units a second along x, or along z.
    const auto along_x = scene.trigger("push out", {200003, 1, 400, 1});
    const auto along_z = scene.trigger("push out", {200003, 2, 400, 0});
    scene.area(0, along_x, Watch::Creature);
    scene.area(0, along_z, Watch::Creature);
    scene.trigger("shut", {200003, 1, 0, 0, 20, 1}, 9);
    scene.occupants = {{{75, 50, 50}, std::nullopt}, {{48, 50, 10}, sleeper}, {{0.5F, 50, 50}, SceneObjectId{200008}}};
    scene.update(this_level, 0.1F);
    CHECK(scene.running->take_pushes().empty());

    scene.change(9);
    scene.running->take_pushes();
    scene.update(this_level, 0.1F);
    // Halfway out: (2 - 0.5) of the speed, but no farther than the edge. One in the middle or at the edge stays.
    const auto pushes = scene.running->take_pushes();
    REQUIRE(pushes.size() == 3);
    CHECK(pushes[0] == SceneEvents::Push{std::nullopt, {25, 0, 0}});
    CHECK(pushes[1] == SceneEvents::Push{sleeper, {-48, 0, 0}});
    CHECK(pushes[2].creature == sleeper);
    CHECK(pushes[2].by.x == 0.0F);
    CHECK(pushes[2].by.z == doctest::Approx(-10.0F));
    scene.update(this_level, 0.01F);
    CHECK(scene.running->take_pushes().front().by.x == doctest::Approx(6.0F));

    scene.running->door_arrived(door, false, true);
    scene.update(this_level, 0.1F);
    CHECK(scene.running->take_pushes() == Pushes{});
}

TEST_CASE("an event takes the box of an area to a height over a prop, and the box stays as high as it was") {
    Scene scene;
    CHECK(scene.area(0, 0, Watch::NamedCreature) == 1);
    scene.trigger("walk", {200020, 0, 100, 0, -2, 1000}, 8);
    // The area moves to the prop. Then flag 21 is set for a player outside the area, or flag 22 for one inside.
    scene.trigger("area to prop", {200020, 1, -20}, 9);
    scene.trigger("jump if inside", {1, 21, 22, 1}, 9);
    const auto player_is_inside = [&](float height) {
        scene.occupants = {{{50, height, 50}, std::nullopt}};
        scene.flags.set(segment, 21, 0);
        scene.flags.set(segment, 22, 0);
        scene.change(9);
        CHECK(scene.flag(21) + scene.flag(22) == 1);
        return scene.flag(22) == 1;
    };
    scene.start();

    // The position of the prop is unknown, so the area stays at 0 to 100.
    CHECK(player_is_inside(50));
    scene.running->place_prop(prop, {0, 500, 0});
    CHECK_FALSE(player_is_inside(50));
    CHECK(player_is_inside(480));
    CHECK_FALSE(player_is_inside(580));

    scene.change(8);
    scene.update(this_level, 1.0F);
    CHECK_FALSE(player_is_inside(570));
    CHECK(player_is_inside(580));
    CHECK(player_is_inside(679));
}

TEST_CASE("an event sends the player to another segment, where a switch takes a position as it arrives") {
    Scene scene;
    scene.trigger("leave", {36, 1, 5, 0, 1, -45056, 1024, 4736}, 9);
    scene.trigger("leave", {0, -1, -1, 1, 1, 329216, 0, 1402112}, 10);
    scene.update();
    CHECK(!scene.running->take_segment_change());
    scene.change(9);
    CHECK(scene.running->take_segment_change() == SceneEvents::SegmentChange{36, 1, {-45056, 1024, 4736}, 5, false});
    CHECK(!scene.running->take_segment_change());
    scene.change(10);
    CHECK(scene.running->take_segment_change() ==
          SceneEvents::SegmentChange{0, SceneBounds::terrain, {329216, 0, 1402112}, std::nullopt, true});

    scene.add_switch(prop, 7, 0, true);
    scene.start();
    CHECK(scene.flag(7) == 1);
    scene.running->turn_switch(1, false);
    CHECK(scene.flag(7) == 0);
    CHECK(scene.switched() == std::vector<std::pair<std::uint32_t, bool>>{{prop.value, false}});
}

TEST_CASE("a door loops while a flag is set, and the event goes on once that is clear") {
    constexpr SceneObjectId door{200031};
    Scene scene;
    // Towards open at a speed of 6, for as long as flag 4 is set.
    scene.trigger("rotate", {200031, 6, 4, 0, 0, 5, 1}, 9);
    scene.flags.set(segment, 4, 1);
    scene.change(9);
    CHECK(scene.running->take_outcome(this_level).doors ==
          std::vector<SceneEvents::SentDoor>{{door, std::nullopt, true, 6.0F, std::nullopt, true}});
    scene.update(this_level, 10.0F);
    CHECK(scene.flag(5) == 0);
    CHECK(scene.running->take_outcome(this_level).stopped.empty());
    scene.flags.set(segment, 4, 0);
    scene.update();
    CHECK(scene.running->take_outcome(this_level).stopped == std::vector{door});
    CHECK(scene.flag(5) == 1);

    // With the flag clear the door stays, and the event does not wait.
    scene.flags.set(segment, 5, 0);
    scene.change(9);
    const auto outcome = scene.running->take_outcome(this_level);
    CHECK(outcome.doors.empty());
    CHECK(outcome.stopped == std::vector{door});
    CHECK(scene.flag(5) == 1);
}

TEST_CASE("a segment goes on from its state: what is over stays over, and what is set fires nothing again") {
    Scene scene;
    scene.trigger("wake", {200007}, 9, SceneRepeat::Always, Condition::Rising);
    const auto once = scene.trigger("toggle", {20}, 0, SceneRepeat::Once);
    scene.area(0, once);
    const auto always = scene.trigger("toggle", {21}, 0, SceneRepeat::Always, Condition::Rising);
    scene.area(0, always);
    scene.start();
    CHECK(scene.running->state() == data::SegmentState{});
    scene.player_at(50);
    scene.change(9);
    CHECK(scene.woken() == Ids{sleeper.value});
    CHECK(scene.flag(20) == 1);
    CHECK(scene.flag(21) == 1);

    // In a segment that starts anew, everything would happen again.
    scene.start_again();
    scene.update();
    CHECK(scene.woken().empty());
    CHECK(scene.flag(20) == 1);
    CHECK(scene.flag(21) == 1);
    scene.player_at(500);
    scene.update();
    scene.player_at(50);
    scene.update();
    CHECK(scene.flag(20) == 1);
    CHECK(scene.flag(21) == 0);

    scene.start();
    scene.update();
    CHECK(scene.woken() == Ids{sleeper.value});
}

TEST_CASE("a segment goes on with its switches, traps and props as they were, and shows them so") {
    Scene scene;
    scene.add_switch(prop, 30);
    // The switch is on in the table, and the game has to clear its flag.
    scene.add_switch({200021}, 31, 0, true);
    formats::SceneTraps::Trap trap;
    trap.object = {200022};
    trap.state = 32;
    trap.armed = true;
    scene.tables.traps.traps.push_back(trap);
    scene.trigger("change", {200023, 1, 0, 0}, 9);
    scene.start();
    CHECK(scene.flag(31) == 1);
    CHECK(scene.running->operate(prop));
    CHECK(scene.running->operate({200022}));
    scene.change(9);
    scene.flags.set(segment, 31, 0);
    const auto before = scene.running->state();
    CHECK(before.switches.size() == 1);
    CHECK(before.traps == std::vector<std::size_t>{0});

    scene.start_again();
    CHECK(scene.flag(31) == 0);
    const auto outcome = scene.running->take_outcome(this_level);
    REQUIRE(outcome.switched.size() == 1);
    CHECK(outcome.switched.front().prop == prop);
    CHECK(outcome.switched.front().on);
    CHECK(outcome.opened == std::vector<SceneObjectId>{{200022}});
    CHECK(outcome.shown == std::vector<SceneEvents::ShownProp>{{{200023}, false}});
}

TEST_CASE("an event that waits goes on once a segment has come back, for as long as was left") {
    Scene scene;
    scene.trigger("wait", {500, 1, 2, 1}, 9);
    scene.start();
    scene.change(9);
    scene.update(this_level, 0.4F);
    scene.start_again();
    scene.update(this_level, 0.05F);
    CHECK(scene.flag(2) == 0);
    scene.update(this_level, 0.1F);
    CHECK(scene.flag(2) == 1);
}

TEST_CASE("the state of a segment that its tables do not have is passed over") {
    Scene scene;
    scene.trigger("set", {20, 1}, 9);
    data::SegmentState state;
    state.triggers = {{0, false, 1, {}}, {2, false, 1, {}}, {-1, false, 1, {}}, {1, true, 0, {1, 2}}};
    state.areas = {{1, true, true}};
    state.switches = {{7, true, true}};
    state.specials = {1};
    state.traps = {0, std::size_t{1} << 40};
    state.waiting = {{5, 0, {}, 0, {}, {}}, {0, 9, {}, 0, {}, {}}, {0, 0, {}, 0, {}, 3}};
    scene.start(&state);
    CHECK(scene.running->state() == data::SegmentState{});
    scene.change(9);
    CHECK(scene.flag(20) == 1);
}

TEST_CASE("an event asks for creatures on a level of the segment or on the terrain") {
    Scene scene;
    scene.trigger("spawn", {7, 100, 200, 300, this_level, 0x28, 9, 3, 1}, 3, SceneRepeat::Always, Condition::Rising);
    scene.trigger("spawn", {-1, 4, 5, 6, SceneBounds::terrain}, 3, SceneRepeat::Always, Condition::Rising);
    scene.change(3);
    using Request = SceneEvents::SpawnRequest;
    CHECK(scene.running->take_outcome(this_level + 1).spawn_requests.empty());
    CHECK(scene.running->take_outcome(this_level).spawn_requests ==
          std::vector<Request>{{7, this_level, {100.0F, 200.0F, 300.0F}, 0x28, 9, 3, false}});
    CHECK(scene.running->take_outcome(this_level).spawn_requests.empty());
    CHECK(scene.running->take_outcome(0).spawn_requests ==
          std::vector<Request>{{-1, SceneBounds::terrain, {4.0F, 5.0F, 6.0F}, 0, 0, 0, true}});
}

TEST_CASE("an event asks for one creature on a level of the segment or on the terrain") {
    Scene scene;
    scene.trigger("spawn one", {7, 100, 200, 300, this_level, 512, 90, 0xA8, 60}, 3);
    scene.trigger("spawn one", {8, 4, 5, 6, SceneBounds::terrain}, 3);
    scene.change(3);
    using New = SceneEvents::NewCreature;
    CHECK(scene.running->take_outcome(this_level + 1).new_creatures.empty());
    CHECK(scene.running->take_outcome(this_level).new_creatures ==
          std::vector<New>{{7, this_level, {100.0F, 200.0F, 300.0F}, 512.0F, 90.0F, 0xA8, false, 60}});
    CHECK(scene.running->take_outcome(this_level).new_creatures.empty());
    CHECK(scene.running->take_outcome(0).new_creatures ==
          std::vector<New>{{8, SceneBounds::terrain, {4.0F, 5.0F, 6.0F}, 0.0F, 0.0F, 0, true}});
}

TEST_CASE("an event starts a spawner, which asks whether anybody is in its area, on or off") {
    Scene scene;
    const auto box = scene.area(0, 0);
    scene.tables.bounds.areas[0].active = false;
    scene.trigger("spawner", {box, 7, 100, 200, 300, this_level, 512, 90, 0x80, 1, 40, 2, 20, -64, 1500, 250, 9, 0, 1},
                  3);
    scene.trigger("spawner", {box, 7, 100, 200, 300, this_level, 512, 90, 0, 1, -1, 2, 0, 0, 0, 0, 0, 26, 0}, 3);
    scene.trigger("spawner", {box, 7, 100, 200, 300, this_level, 512, 90, 0, 1, -1, 2, 0, 0, 0, 0, 0, -1, 0}, 3);
    scene.change(3);
    SceneEvents::Spawner expected;
    expected.next = {7, this_level, {100.0F, 200.0F, 300.0F}, 512.0F, 90.0F, 0x80, false, 1};
    expected.area = box;
    expected.effect = 40;
    expected.effect_sound = 2;
    expected.prop = SceneObjectId::in_segment(segment, 20);
    expected.effect_height = -64.0F;
    expected.delay = 1.5F;
    expected.pause = 0.25F;
    expected.flag = 9;
    expected.counts = true;
    REQUIRE(scene.running->spawners().size() == 3);
    CHECK(scene.running->spawners()[0] == expected);
    CHECK(scene.running->spawners()[1].limit == 25);
    CHECK(scene.running->spawners()[2].limit == 25);
    scene.start_again();
    CHECK(scene.running->spawners().size() == 3);

    scene.update();
    const std::vector<SceneEvents::Occupant> inside{{{50, 50, 50}, sleeper}};
    const std::vector<SceneEvents::Occupant> outside{{{150, 50, 50}, std::nullopt}};
    CHECK(scene.running->is_occupied(box, inside));
    CHECK_FALSE(scene.running->is_occupied(box, outside));
    CHECK_FALSE(scene.running->is_occupied(0, inside));
    CHECK_FALSE(scene.running->is_occupied(box + 1, inside));
    scene.update(this_level + 1);
    CHECK_FALSE(scene.running->is_occupied(box, inside));
}

TEST_CASE("an event turns the random encounters of its segment on or off and gives its levels a table") {
    using Given = std::vector<data::GivenEncounterTable>;
    const auto given = [](const Scene& scene) {
        const auto tables = scene.running->encounter_tables();
        return Given(tables.begin(), tables.end());
    };
    Scene scene;
    scene.trigger("encounters", {0, -1, -1}, 3, SceneRepeat::Always, Condition::Rising);
    scene.trigger("encounters", {-1, 12, 2}, 4, SceneRepeat::Always, Condition::Rising);
    scene.trigger("encounters", {1, 13, -1}, 5, SceneRepeat::Always, Condition::Rising);
    // No entry of the game's list has level 0, so that one gets nothing.
    scene.trigger("encounters", {-1, 7, 2}, 6, SceneRepeat::Always, Condition::Rising);
    scene.trigger("encounters", {-1, 9, 0}, 6, SceneRepeat::Always, Condition::Rising);
    scene.update();
    CHECK(!scene.running->encounters_on());

    scene.change(3);
    CHECK(scene.running->encounters_on() == false);
    CHECK(given(scene).empty());
    scene.change(4);
    CHECK(scene.running->encounters_on() == false);
    CHECK(given(scene) == Given{{2, 12}});
    // A table for every entry takes the place of what the entries were given before.
    scene.change(5);
    CHECK(scene.running->encounters_on() == true);
    CHECK(given(scene) == Given{{std::nullopt, 13}});
    scene.change(6);
    CHECK(given(scene) == Given{{std::nullopt, 13}, {2, 7}});

    scene.start_again();
    CHECK(scene.running->encounters_on() == true);
    CHECK(given(scene) == Given{{std::nullopt, 13}, {2, 7}});
    scene.running->enable_encounters();
    CHECK(scene.running->encounters_on() == true);
}

TEST_CASE("an event asks for an item of the player who set it off, takes it or swaps it for another") {
    constexpr std::int32_t gem = 293;
    constexpr std::int32_t ring = 297;
    Scene scene;
    data::Character character;
    character.give(gem);
    scene.character = &character;
    const auto runs_for_player = [&](std::string event, std::initializer_list<std::int32_t> arguments) {
        scene.tables = {};
        scene.area(0, scene.trigger(std::move(event), arguments));
        scene.player_at(50);
        scene.start();
        scene.update();
    };
    runs_for_player("jump if item", {gem, 20, 21});
    CHECK(scene.flag(20) == 0);
    CHECK(scene.flag(21) == 1);
    runs_for_player("jump if item", {ring, 22, 23});
    CHECK(scene.flag(22) == 1);
    CHECK(scene.flag(23) == 0);

    runs_for_player("take", {ring});
    runs_for_player("swap", {ring, 5});
    CHECK(character.carries(gem));
    CHECK(character.carried.size() == 1);
    CHECK(scene.running->take_notices().empty());
    runs_for_player("swap", {gem, ring});
    CHECK(scene.running->take_notices() ==
          std::vector<Notice>{{.kind = Notice::Kind::Item, .item = {.item = ring}}});
    CHECK(!character.carries(gem));
    CHECK(character.carries(ring));
    runs_for_player("take", {ring});
    CHECK(character.carried.empty());
    character.give(gem);
    runs_for_player("take too", {gem});
    CHECK(character.carried.empty());

    // A creature that sets it off carries nothing.
    character.give(gem);
    scene.tables = {};
    scene.area(0, scene.trigger("take", {gem}), Watch::OtherCreature);
    scene.occupants = {{{50, 50, 50}, sleeper}};
    scene.start();
    scene.update();
    CHECK(character.carries(gem));
}

TEST_CASE("an event attaches an item to a prop, which waits for the player to come to the prop's level") {
    Scene scene;
    scene.trigger("attach", {293, static_cast<std::int32_t>(prop.value), 20, 0}, 3);
    scene.trigger("attach", {294, 300009, 20, 0}, 3);
    scene.trigger("attach", {294, 0, 20, 0}, 3);
    scene.change(3);
    using Attached = std::vector<SceneEvents::AttachedItem>;
    CHECK(scene.running->take_outcome(this_level).attached == Attached{{prop, 293, false}});
    CHECK(scene.running->take_outcome(this_level).attached.empty());
    scene.start_again();
    CHECK(scene.running->take_outcome(3).attached == Attached{{{300009}, 294, false}});
}

TEST_CASE("an event asks for a quest of the player who set it off, and sets it") {
    constexpr std::size_t quest = 24;
    Scene scene;
    data::Character character;
    character.quests[quest] = 1;
    scene.character = &character;

    SUBCASE("a jump holds for that value alone") {
        scene.area(0, scene.trigger("jump if quest", {quest, 1, 20, 21}));
        scene.area(0, scene.trigger("jump if quest", {quest, 2, 22, 23}));
        scene.player_at(50);
        scene.update();
        CHECK(scene.flag(20) == 0);
        CHECK(scene.flag(21) == 1);
        CHECK(scene.flag(22) == 1);
        CHECK(scene.flag(23) == 0);
    }
    SUBCASE("a value changes only from the one that the event names") {
        scene.area(0, scene.trigger("quest", {quest, 0, 7}));
        scene.player_at(50);
        scene.update();
        CHECK(character.quests[quest] == 1);
        scene.area(0, scene.trigger("quest", {quest, 1, 2}));
        scene.start();
        scene.update();
        CHECK(character.quests[quest] == 2);
    }
    SUBCASE("a switch counts as used by the player") {
        scene.add_switch(prop, static_cast<std::int16_t>(-scene.trigger("quest", {quest, 1, 2})));
        scene.start();
        CHECK(scene.running->operate(prop, &character));
        CHECK(character.quests[quest] == 2);
    }
    SUBCASE("an event that waited goes on for the player that there is then") {
        scene.area(0, scene.trigger("quest later", {quest, 1, 2, 500}), Watch::Player, SceneRepeat::Once);
        scene.player_at(50);
        scene.update();
        data::Character loaded = character;
        scene.character = &loaded;
        scene.update(this_level, 0.6F);
        CHECK(character.quests[quest] == 1);
        CHECK(loaded.quests[quest] == 2);
    }
    SUBCASE("a creature and nobody have no quests, and there is none of such a number") {
        const auto jumps = scene.trigger("jump if quest", {quest, 1, 20, 21}, 9);
        const auto sets = scene.trigger("quest", {quest, 1, 2}, 9);
        scene.area(0, jumps, Watch::OtherCreature);
        scene.area(0, sets, Watch::OtherCreature);
        scene.occupants = {{{50, 50, 50}, sleeper}};
        scene.update();
        CHECK(scene.flag(20) == 1);
        scene.occupants.clear();
        scene.change(9);
        CHECK(scene.flag(20) == 0);
        CHECK(scene.flag(21) == 0);
        CHECK(character.quests[quest] == 1);

        for (const std::int32_t number : {-1, 256}) {
            scene.area(0, scene.trigger("quest", {number, 0, 5}));
            scene.area(0, scene.trigger("jump if quest", {number, 0, 30, 31}));
        }
        const auto before = character;
        scene.start();
        scene.player_at(50);
        scene.update();
        CHECK(character == before);
        CHECK(scene.flag(31) == 0);
    }
}

TEST_CASE("an event jumps if a switch is on") {
    for (const bool on : {false, true}) {
        CAPTURE(on);
        Scene scene;
        scene.add_switch(prop, 30, 0, on);
        scene.trigger("jump if switch", {1, 20, 21, 1}, 9);
        scene.change(9);
        CHECK(scene.flag(20) == (on ? 0 : 1));
        CHECK(scene.flag(21) == (on ? 1 : 0));
    }
}

TEST_CASE("an event sets a flag once four others are the digits of its number, and does not clear it again") {
    Scene scene;
    for (const auto digit : std::initializer_list<std::int16_t>{10, 11, 12, 13}) {
        scene.trigger("match", {10, 11, 12, 13, 101, 20, 1}, digit);
    }
    scene.change(11);
    CHECK(scene.flag(20) == 0);
    scene.change(10);
    scene.change(13);
    CHECK(scene.flag(20) == 0);
    scene.change(10);
    CHECK(scene.flag(20) == 1);
    scene.change(12);
    CHECK(scene.flag(20) == 1);
}

TEST_CASE("an event sets a flag when one of the first runes is not lit") {
    const auto wrong = [](std::int32_t count, std::initializer_list<std::int32_t> lit) {
        Scene scene;
        scene.trigger("runes", {count, 10, 11, 12, 13, 14, 20, 1}, 9);
        for (const auto rune : lit) {
            scene.flags.set(segment, rune, 1);
        }
        scene.change(9);
        return scene.flag(20) == 1;
    };
    CHECK(!wrong(2, {10, 11}));
    CHECK(wrong(3, {10, 11}));
    CHECK(wrong(2, {11, 12, 13, 14}));
    CHECK(!wrong(5, {10, 11, 12, 13, 14}));
    // The count is held between 1 and 5.
    CHECK(!wrong(0, {10}));
    CHECK(wrong(0, {11}));
    CHECK(!wrong(9, {10, 11, 12, 13, 14}));
}

TEST_CASE("five places are stepped on in turn, and a wrong one starts them again") {
    constexpr std::int32_t puzzle_is_on = 98;
    Scene scene;
    // Flag 30 + n runs the trigger of place n, and flag 29 that of a wrong place.
    for (std::int16_t place = -1; place < 5; ++place) {
        scene.trigger("place", {place, 10, 11, 12, 13, 14}, static_cast<std::int16_t>(30 + place));
    }
    const auto step = [&](std::int32_t place) {
        scene.change(30 + place);
        std::vector<std::int32_t> set;
        for (std::int32_t each = 0; each < 5; ++each) {
            if (scene.flag(10 + each) != 0) {
                set.push_back(each);
            }
        }
        return set;
    };
    using Places = std::vector<std::int32_t>;
    CHECK(step(-1).empty());
    scene.flags.set(segment, puzzle_is_on, 1);
    CHECK(step(-1) == Places{0});
    CHECK(step(0) == Places{1});
    CHECK(step(1) == Places{2});
    CHECK(step(3) == Places{0});
    CHECK(step(0) == Places{1});
    CHECK(step(-1) == Places{0});
    for (std::int32_t place = 0; place < 4; ++place) {
        CHECK(step(place) == Places{place + 1});
    }
    CHECK(step(4) == Places{4});
    CHECK(step(-1) == Places{4});
}

TEST_CASE("an event says whether a creature can be hurt, also on a level where nobody has been since") {
    using Set = std::vector<SceneEvents::Vulnerability>;
    Scene scene;
    scene.trigger("hurt", {200007, 1}, 9);
    scene.trigger("hurt", {300007, 1}, 9);
    scene.trigger("hurt", {0, 1}, 9);
    scene.trigger("hurt", {300007, 0}, 8);
    scene.change(9);
    CHECK(scene.running->take_outcome(this_level).vulnerabilities == Set{{{200007}, false}});
    CHECK(scene.running->take_outcome(this_level).vulnerabilities.empty());
    scene.change(8);
    scene.start_again();
    CHECK(scene.running->take_outcome(3).vulnerabilities == Set{{{300007}, false}, {{300007}, true}});
}

TEST_CASE("an event gives the player who set it off an attribute, a heraldry or a skill, and once if a quest says so") {
    constexpr std::int32_t attribute = 2;
    constexpr std::int32_t heraldry = 3;
    constexpr std::int32_t skill = 4;
    constexpr std::int32_t quest = 7;
    Scene scene;
    data::Character character;
    character.hit_points = 10;
    character.attributes.fill(20);
    character.skills[5] = 2;
    scene.character = &character;
    scene.area(0, scene.trigger("give", {attribute, data::Dexterity, 0}));
    scene.area(0, scene.trigger("give", {skill, 5, quest}));
    scene.update();
    CHECK(character.attributes[data::Dexterity] == 20);
    scene.player_at(50);
    scene.update();
    CHECK(character.attributes[data::Dexterity] == 21);
    CHECK(character.skills[5] == 3);
    CHECK(character.quests[quest] == 1);
    CHECK(!scene.running->take_healing());
    // The skill was given once, and from now on that event heals.
    scene.update();
    CHECK(character.attributes[data::Dexterity] == 22);
    CHECK(character.skills[5] == 3);
    CHECK(scene.running->take_healing());
    CHECK(!scene.running->take_healing());

    character.hit_points = 0;
    scene.update();
    CHECK(character.attributes[data::Dexterity] == 22);

    // One time in two it is Honor instead.
    Scene other;
    character.hit_points = 10;
    other.character = &character;
    other.player_at(50);
    other.area(0, other.trigger("give", {heraldry, 17, 0}));
    for (int i = 0; i < 64; ++i) {
        other.update();
    }
    CHECK(character.heraldries == std::uint64_t{1} << 17);
    CHECK(character.attributes[data::Honor] > 20);
    CHECK(character.attributes[data::Honor] < 84);
    CHECK(other.running->take_healing());
}

TEST_CASE("an event stops healing until another allows it, and the end of the game is not saved") {
    Scene scene;
    scene.trigger("status", {1, 1}, 1);
    scene.trigger("status", {1, 0}, 2);
    scene.trigger("end", {1}, 3);
    scene.start();
    CHECK(!scene.running->stops_healing());
    scene.change(1);
    CHECK(scene.running->stops_healing());
    scene.start_again();
    CHECK(scene.running->stops_healing());
    scene.change(2);
    CHECK(!scene.running->stops_healing());
    CHECK(!scene.running->game_is_over());
    scene.change(3);
    CHECK(scene.running->game_is_over());
    CHECK(scene.running->has_ending_films());
    scene.start_again();
    CHECK(!scene.running->game_is_over());
    for (const std::int32_t type : {2, 3}) {
        Scene other;
        other.trigger("status", {type, 0}, 1);
        other.start();
        other.change(1);
        CHECK(other.running->game_is_over());
        CHECK(other.running->has_ending_films() == (type == 2));
    }
}
