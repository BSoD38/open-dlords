#include "character_rules_data.h"
#include "installs.h"
#include "script_builder.h"

#include "engine/formats/io.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/text.h"
#include "engine/level/gear.h"
#include "engine/simulation/npc_script.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;
using simulation::Behaviour;
using simulation::NpcScript;
using Destination = NpcScript::Destination;

namespace {

enum Opcode : std::uint8_t {
    End = formats::npc_opcode_end,
    Message = 0x08,
    Question = 0x09,
    ContinueByReply = 0x0A,
    SetFlag = 0x0B,
    GiveItem = 0x0C,
    TakeItem = 0x0D,
    GiveGold = 0x0E,
    TakeGold = 0x0F,
    Attack = 0x14,
    HandleEvent = 0x18,
    SetPlayerBit = 0x1A,
    SetWorldFlag = 0x1B,
    ChangeStat = 0x1C,
    AskedAbout = 0x20,
    DropWaits = 0x24,
    Ignore = 0x27,
    HoldTopics = 0x28,
    BePassive = 0x29,
    FightFoe = 0x2B,
    FindTarget = 0x2C,
    TakeBackMessages = 0x33,
    SetPlayerBitWithOthers = 0x35,
    SetQuest = 0x37,
    SetGreetingRange = 0x3D,
    SetGoodbyeRange = 0x3E,
    Goodbye = 0x3F,
    SetBitOfParty = 0x40,
    GiveExperience = 0x43,
    Talk = 0x48,
    Blurb = 0x4D,
    StartMessage = 0x4E,
    AddToMessage = 0x4F,
    OutMessage = 0x50,
    OfferTopic = 0x51,
    WithholdTopic = 0x52,
    OfferNoTopics = 0x53,
    OfferAgain = 0x54,
    SideWith = 0x59,
    Greet = 0x5B,
    TeachTopic = 0x5C,
    Flee = 0x5D,
    ClearConversation = 0x60,
    ShowQuest = 0x66,
    Fade = 0x6F,
    SetPlayerFlag = 0x73,
    AddToPlayerFlag = 0x74,
    SubtractFromPlayerFlag = 0x75,
    OfferHeraldry = 0x7B,
    Delay = 0x21,
    Vanish = 0x22,
    GoToWaypoint = 0x25,
    SetMode = 0x26,
    Choose = 0x2D,
    AddToFlag = 0x2F,
    SubtractFromFlag = 0x30,
    SetFacing = 0x5A,
    PlayAction = 0x5E,
    Run = 0x68,
    SetBit = 0x69,
    GoToPosition = 0x6E,
    SetTimer = 0x72,
    SetNpcBit = 0x47,
    StartWorldTimer = 0x62,
    SetGlobalFlag = 0x63,
};

struct Running {
    NpcScript script;
    float from_destination = 1e9F;
    std::minstd_rand random;
    Behaviour behaviour;
    simulation::WorldFlags flags;
    std::optional<NpcScript::Player> player;
    data::Character sheet;
    // The creatures of the scene. The NPC itself is number 8 of them, when it is among them.
    std::vector<simulation::Fellow> creatures;
    // The numbers of the creatures that it does not see.
    std::set<std::uint32_t> out_of_sight;
    std::int32_t player_level = -1;

    explicit Running(const ScriptBuilder& builder, std::int32_t instance = 0, std::int32_t number = 0,
                     NpcScript::Texts texts = {}, std::int32_t gold = 0)
        : script(builder.code, instance, number, std::move(texts), gold) {}

    // Brings a player with a sheet near enough to be heard, but too far to be greeted.
    void meet() { player = NpcScript::Player{5000.0F, true, false, &sheet}; }

    const NpcScript::Orders& after(float seconds) {
        script.update(seconds, {behaviour, flags, random, [&](float range) { return from_destination <= range; },
                                player, creatures, 8,
                                [&](const simulation::Fellow& other) { return !out_of_sight.contains(other.number); },
                                player_level});
        return script.orders();
    }
    std::int32_t mode_after(float seconds) {
        after(seconds);
        return behaviour.mode;
    }
    // Returns the actions that the script requests over `updates` updates.
    std::vector<std::size_t> actions_in(int updates, float seconds = 0.1F) {
        std::vector<std::size_t> actions;
        for (int i = 0; i < updates; ++i) {
            after(seconds);
            if (const auto action = script.take_action()) {
                actions.push_back(*action);
            }
        }
        return actions;
    }
};

// Returns `flag(0)` after the script: appended code sets the mode to the flag's value.
std::int32_t mode_by(ScriptBuilder builder) {
    const auto set = static_cast<std::int32_t>(builder.code.size());
    for (std::int32_t value = -3; value <= 3; ++value) {
        builder.when(ScriptBuilder::call(0x00, {0}), 0, value).go_to(set + 4 * (value + 3) + 4);
        builder.then(SetMode, {value}).then(End);
    }
    return Running(builder).mode_after(0.0F);
}

} // namespace

TEST_CASE("an NPC's script runs up to a delay, and goes on when that is over") {
    Running running(
        ScriptBuilder().then(SetMode, {-1}).then(Delay, {500}).then(SetMode, {8}).then(End).then(SetMode, {9}));
    CHECK(running.behaviour.mode == Behaviour::roaming);
    CHECK(running.mode_after(0.0F) == -1);
    CHECK(running.mode_after(0.4F) == -1);
    CHECK(running.mode_after(0.2F) == 8);
    CHECK(running.mode_after(100.0F) == 8);
}

TEST_CASE("an NPC's script waits for a player where it talks to one") {
    for (const std::uint8_t talk : std::array<std::uint8_t, 4>{0x08, 0x09, 0x50, 0x61}) {
        CAPTURE(talk);
        Running running(ScriptBuilder().then(talk, {0}).then(SetMode, {-1}));
        CHECK(running.mode_after(0.0F) == Behaviour::roaming);
        CHECK(running.mode_after(100.0F) == Behaviour::roaming);
    }
    // A line said to nobody does not block the script, which goes on a moment later.
    Running aside(ScriptBuilder().then(0x4D, {0}).then(SetMode, {-1}));
    CHECK(aside.mode_after(0.0F) == Behaviour::roaming);
    CHECK(aside.mode_after(0.1F) == -1);
}

TEST_CASE("an NPC's script counts and compares, and jumps by it") {
    const auto flag = [] { return ScriptBuilder::call(0x00, {0}); };
    CHECK(mode_by(ScriptBuilder().then(SetFlag, {0, 2})) == 2);
    CHECK(mode_by(ScriptBuilder().then(SetFlag, {0, 2}).then(AddToFlag, {0, 1})) == 3);
    CHECK(mode_by(ScriptBuilder().then(SetFlag, {0, 2}).then(SubtractFromFlag, {0, 3})) == -1);
    CHECK(mode_by(ScriptBuilder().then(SetFlag, {1, 2})) == 0);

    // Adds 1 while the comparison holds.
    const auto counted = [&](std::int32_t comparison, std::int32_t right) {
        return mode_by(
            ScriptBuilder().when(flag(), comparison, right).go_to(4).then(AddToFlag, {0, 1}).go_to(0));
    };
    CHECK(counted(0, 0) == 1);
    CHECK(counted(1, 3) == 3);
    CHECK(counted(2, 2) == 2);
    CHECK(counted(3, 0) == 0);
    // Counts down from 2 while there is more than that.
    CHECK(mode_by(ScriptBuilder()
                      .then(SetFlag, {0, 2})
                      .when(flag(), 3, 0)
                      .go_to(5)
                      .then(SubtractFromFlag, {0, 1})
                      .go_to(1)) == 0);

    // `ifnot` does what follows it when the condition holds.
    CHECK(mode_by(ScriptBuilder()
                      .then(0x04, {flag(), {formats::NpcOperand::Kind::Comparison, 0, 0, {}},
                                   {formats::NpcOperand::Kind::Word, 0, 0, {}}})
                      .go_to(3)
                      .then(SetFlag, {0, 1})
                      .then(AddToFlag, {0, 2})) == 2);
}

TEST_CASE("an NPC's script jumps to the case of a value, or else to the first target") {
    using Kind = formats::NpcOperand::Kind;
    for (const auto& [value, expected] : {std::pair{0, 1}, {1, 2}, {2, 3}, {-1, 3}, {-2, 3}}) {
        CAPTURE(value);
        ScriptBuilder builder;
        builder.then(SetFlag, {1, value});
        builder.then(Choose, {ScriptBuilder::call(0x00, {1}), {Kind::Target, 60, 0, {}}, {Kind::Target, 20, 0, {}},
                              {Kind::Target, 40, 0, {}}});
        builder.then(SetFlag, {0, 1}).go_to(7).then(SetFlag, {0, 2}).go_to(7).then(SetFlag, {0, 3});
        CHECK(mode_by(builder) == expected);
    }
}

TEST_CASE("an NPC's script asks about itself, and finds nobody near") {
    // Returns whether script function `function` returns `expected`: the script plays action 5 if so.
    const auto answers = [](std::uint8_t function, std::vector<std::int16_t> arguments, std::int32_t expected,
                            const ScriptBuilder& before = {}, float later = 0.0F) {
        auto builder = before;
        const auto start = static_cast<std::int32_t>(builder.code.size());
        builder.when(ScriptBuilder::call(function, std::move(arguments)), 0, expected).go_to(start + 3);
        builder.then(PlayAction, {5});
        Running running(builder, 7);
        running.from_destination = 300.0F;
        running.after(0.0F);
        running.after(later);
        return running.script.take_action() == 5;
    };
    CHECK(answers(0x2D, {}, 7));
    CHECK(answers(0x15, {}, 0));
    CHECK(answers(0x15, {}, 8, ScriptBuilder().then(SetMode, {8})));
    CHECK(answers(0x13, {300}, 1));
    CHECK(answers(0x13, {299}, 0));
    CHECK(answers(0x34, {3}, 0));
    CHECK(answers(0x34, {3}, 1, ScriptBuilder().then(SetBit, {3, 1})));
    CHECK(answers(0x34, {3}, 0, ScriptBuilder().then(SetBit, {3, 1}).then(SetBit, {3, 0})));
    CHECK(answers(0x34, {2}, 0, ScriptBuilder().then(SetBit, {3, 1})));
    CHECK(answers(0x30, {1}, 2000, ScriptBuilder().then(SetTimer, {1, 2})));
    CHECK(answers(0x30, {1}, 1500, ScriptBuilder().then(SetTimer, {1, 2}).then(Delay, {500}), 0.5F));
    CHECK(answers(0x30, {1}, 0, ScriptBuilder().then(SetTimer, {1, 2}).then(Delay, {500}), 5.0F));
    CHECK(answers(0x01, {1}, 0));
    CHECK(answers(0x01, {0}, 0));
    CHECK(answers(0x01, {-4}, 0));
    CHECK(answers(0x16, {}, -1));
    CHECK(answers(0x18, {}, 1000));
    CHECK(answers(0x1A, {-2}, 1));
    CHECK(answers(0x2A, {0}, -1));
    CHECK(answers(0x09, {0}, 0));
    // The player counts as farther away than any distance that the script can ask about.
    ScriptBuilder far;
    far.when(ScriptBuilder::call(0x2F), 3, std::numeric_limits<std::int16_t>::max()).go_to(3).then(PlayAction, {5});
    Running running(far);
    running.after(0.0F);
    CHECK(running.script.take_action() == 5);
}

TEST_CASE("an NPC's script draws every number below the one it gives") {
    ScriptBuilder builder;
    builder.when(ScriptBuilder::call(0x01, {3}), 0, 0).go_to(4).then(SetMode, {0}).go_to(12);
    builder.when(ScriptBuilder::call(0x01, {2}), 0, 0).go_to(8).then(SetMode, {1}).go_to(12);
    builder.then(SetMode, {2}).go_to(12).then(End).then(End).then(Delay, {100}).go_to(0);
    Running running(builder);
    std::set<std::int32_t> drawn;
    for (int i = 0; i < 100; ++i) {
        drawn.insert(running.mode_after(0.1F));
    }
    CHECK(drawn == std::set<std::int32_t>{0, 1, 2});
}

TEST_CASE("an NPC's script gives it a destination, and takes it back") {
    CHECK(Running(ScriptBuilder().then(GoToWaypoint, {2, 140})).after(0.0F).destination == Destination{2, 140, {}});
    CHECK(Running(ScriptBuilder().then(GoToWaypoint, {2, 140}).then(GoToWaypoint, {2, 0})).after(0.0F).destination ==
          std::nullopt);
    const auto placed = Running(ScriptBuilder().then(GoToPosition, {1, 25, 0, -10})).after(0.0F).destination;
    REQUIRE(placed);
    CHECK(placed->level == 1);
    CHECK(placed->waypoint == std::nullopt);
    // In tenths of 1024 world units.
    CHECK(placed->position.x == doctest::Approx(2560.0F));
    CHECK(placed->position.y == 0.0F);
    CHECK(placed->position.z == doctest::Approx(-1024.0F));
    CHECK(Running(ScriptBuilder().then(GoToWaypoint, {2, 140}).then(GoToPosition, {-2, 0, 0, 0}))
              .after(0.0F)
              .destination == std::nullopt);
}

TEST_CASE("an NPC's script has it turn, run, do an action and go away") {
    Running running(ScriptBuilder()
                        .then(SetFacing, {256})
                        .then(Run, {1})
                        .then(PlayAction, {77})
                        .then(Delay, {100})
                        .then(Run, {0})
                        .then(SetFacing, {-1})
                        .then(Vanish, {0})
                        .then(Run, {1}));
    CHECK(running.script.actions() == std::set<std::size_t>{77});
    CHECK(running.script.take_action() == std::nullopt);
    CHECK(running.after(0.0F).facing == 256.0F);
    CHECK(running.script.orders().runs);
    CHECK(!running.script.orders().gone);
    CHECK(running.script.take_action() == 77);
    CHECK(running.script.take_action() == std::nullopt);
    CHECK(running.after(1.0F).gone);
    CHECK(!running.after(1.0F).runs);
    CHECK(running.script.orders().facing == std::nullopt);
}

TEST_CASE("a script that is broken ends, or goes on with the next update") {
    // No instruction starts at the jump target.
    Running lost(ScriptBuilder().go_to(1).then(SetMode, {-1}));
    lost.script = NpcScript({{0, 3, 0x07, {{formats::NpcOperand::Kind::Target, 7, 0, {}}}},
                             {10, 3, 0x26, {{formats::NpcOperand::Kind::Word, -1, 0, {}}}}},
                            0);
    CHECK(lost.mode_after(0.0F) == Behaviour::roaming);
    CHECK(lost.mode_after(1.0F) == Behaviour::roaming);

    CHECK(Running(ScriptBuilder()).mode_after(0.0F) == Behaviour::roaming);

    // A loop that never waits.
    Running endless(ScriptBuilder().then(AddToFlag, {0, std::numeric_limits<std::int32_t>::max()}).go_to(0));
    for (int i = 0; i < 10; ++i) {
        endless.after(1.0F);
    }
    // Flag, bit and timer indexes out of range.
    CHECK(Running(ScriptBuilder().then(SetFlag, {-1, 1}).then(SetFlag, {4000, 1}).then(SetBit, {99, 1})
                      .then(SetTimer, {-7, 1}).then(SetMode, {-1})).mode_after(0.0F) == -1);
}

namespace {

using Actions = std::vector<std::size_t>;
constexpr NpcScript::Player near{1000.0F, true, true};
constexpr NpcScript::Player far_away{50000.0F, true, false};

// Does action 1 and waits; does action 2 when the player is gone, and lets them go; does 3 once nobody is left.
ScriptBuilder greeting_script() {
    ScriptBuilder script;
    script.then(HandleEvent, {1, 60}).then(HandleEvent, {11, 90}).then(PlayAction, {1}).then(Delay, {30000});
    script.then(PlayAction, {4}).then(End);
    script.then(PlayAction, {2}).then(Goodbye).then(End);
    script.then(PlayAction, {3}).then(End);
    return script;
}

} // namespace

TEST_CASE("an NPC's script starts over for a player character who comes near, and minds that they go") {
    Running running(greeting_script());
    CHECK(running.actions_in(3) == Actions{1});
    CHECK(!running.script.is_with_player());
    running.player = near;
    CHECK(running.actions_in(3).empty());
    CHECK(running.script.is_with_player());
    SUBCASE("once the wait before theirs is over") {
        CHECK(running.actions_in(1, 30.0F) == Actions{4});
        CHECK(running.actions_in(2) == Actions{1});
    }
    SUBCASE("which drops that wait") {
        running.player = far_away;
        CHECK(running.actions_in(3) == Actions{2, 3});
        CHECK(!running.script.is_with_player());
        CHECK(running.actions_in(400).empty());
        running.player = near;
        CHECK(running.actions_in(3) == Actions{1});
    }
    SUBCASE("even when they are nowhere") {
        running.player.reset();
        CHECK(running.actions_in(3) == Actions{2, 3});
    }
}

TEST_CASE("whom an NPC's script greets depends on how near they are, and whether it sees them") {
    const auto greets = [](NpcScript::Player player, std::int32_t number = 0, Behaviour behaviour = {},
                           const ScriptBuilder& script = greeting_script()) {
        Running running(script, 0, number);
        running.behaviour = behaviour;
        running.player = player;
        running.after(0.0F);
        running.after(0.0F);
        return running.script.is_with_player();
    };
    CHECK(greets({4095.0F, true, false}));
    CHECK(!greets({4096.0F, true, false}));
    CHECK(!greets({1000.0F, false, false}));
    CHECK(greets({1000.0F, false, false}, 90));
    CHECK(greets({9000.0F, true, false}, 0, {}, ScriptBuilder().then(SetGreetingRange, {9001})));
    CHECK(!greets(near, 0, {Behaviour::dormant}));
    CHECK(greets(near, 81, {Behaviour::dormant}));
    CHECK(!greets(near, 0, {17}));
    CHECK(greets(near, 0, {Behaviour::stays}));
    Behaviour provoked;
    provoked.provoked = true;
    CHECK(!greets(near, 0, provoked));
    CHECK(greets(near, 0, provoked, ScriptBuilder().then(SetBit, {0, 1})));
    // The script can also request the greeting with `Greet`.
    CHECK(greets(far_away, 101, {}, ScriptBuilder().then(Greet)));
}

TEST_CASE("an NPC's script lets go of a player beyond its range, and some never do") {
    const auto lets_go = [](float distance, std::int32_t number, const ScriptBuilder& script) {
        Running running(script, 0, number);
        running.player = near;
        running.after(0.0F);
        running.player->distance = distance;
        running.after(0.0F);
        return !running.script.is_with_player();
    };
    CHECK(lets_go(10241.0F, 0, {}));
    CHECK(!lets_go(10240.0F, 0, {}));
    CHECK(lets_go(3001.0F, 0, ScriptBuilder().then(SetGoodbyeRange, {3000})));
    for (const auto number : {7, 9, 52, 101, 103}) {
        CHECK(!lets_go(10241.0F, number, {}));
    }
}

TEST_CASE("an NPC's script drops its waits when told to") {
    const auto script = [](std::int32_t whose) {
        return ScriptBuilder().then(DropWaits, {whose}).then(Delay, {100}).then(PlayAction, {1}).then(End);
    };
    // `DropWaits` with 0 drops the character's own waits so far, but not the `Delay` after it.
    CHECK(Running(script(0)).actions_in(5) == Actions{1});
    // `DropWaits` with -1 also drops a greeting that has not happened yet.
    ScriptBuilder dropping;
    dropping.then(PlayAction, {1}).then(Delay, {100}).then(DropWaits, {-1}).then(PlayAction, {2}).then(End);
    Running running(dropping);
    running.after(0.0F);
    running.script.take_action();
    running.player = near;
    running.after(0.05F);
    CHECK(running.script.is_with_player());
    CHECK(running.actions_in(5) == Actions{2});
    dropping.code[2].operands[0].value = 3;
    Running other_script(dropping);
    other_script.after(0.0F);
    other_script.script.take_action();
    other_script.player = near;
    other_script.after(0.05F);
    CHECK(other_script.actions_in(5) == Actions{2, 1, 2});
}

TEST_CASE("an NPC's script reads and sets what has happened in the world") {
    Running running(ScriptBuilder()
                        .then(Delay, {100})
                        .when(ScriptBuilder::call(0x0A, {41, 7}), 0, 1)
                        .go_to(0)
                        .then(SetWorldFlag, {6, 11, 1})
                        .then(PlayAction, {78}));
    CHECK(running.actions_in(20).empty());
    running.flags.set(41, 8, 1);
    CHECK(running.actions_in(20).empty());
    CHECK(running.flags.get(6, 11) == 0);
    running.flags.set(41, 7, 1);
    CHECK(running.actions_in(20) == Actions{78});
    CHECK(running.flags.get(6, 11) == 1);

    Running outside(ScriptBuilder().then(SetWorldFlag, {64, 0, 1}).then(SetWorldFlag, {-1, 256, 1}));
    outside.after(0.0F);
    CHECK(outside.flags.get(64, 0) == 0);
    CHECK(outside.flags.get(-1, 256) == 0);
}

TEST_CASE("an NPC's script does not wake one that is dormant by its mode alone") {
    for (const auto mode : {Behaviour::dormant, Behaviour::waking}) {
        CAPTURE(mode);
        Running running(ScriptBuilder().then(SetMode, {-1}).then(Delay, {100}).then(SetMode, {0}));
        running.behaviour.mode = mode;
        CHECK(running.mode_after(0.0F) == mode);
        CHECK(running.behaviour.is_stationary);
        CHECK(running.mode_after(0.2F) == mode);
        CHECK(!running.behaviour.is_stationary);
    }
    // An awake creature whose mode changes stands up from what it does (action 0).
    Running awake(ScriptBuilder().then(SetMode, {0}).then(Delay, {100}).then(SetMode, {-1}));
    awake.after(0.0F);
    CHECK(awake.script.take_action() == std::nullopt);
    awake.after(0.2F);
    CHECK(awake.script.take_action() == 0);
}

TEST_CASE("an NPC's script sets it on the player character, and calls it off") {
    const auto after = [](const ScriptBuilder& script, std::optional<NpcScript::Player> player,
                          Behaviour behaviour = {}) {
        Running running(ScriptBuilder().then(End));
        running.script = NpcScript(script.code, 0, 0);
        running.behaviour = behaviour;
        running.player = player;
        running.after(0.0F);
        return running.behaviour;
    };
    Behaviour ignoring;
    ignoring.ignores = true;
    Behaviour fighting;
    fighting.has_target = true;
    fighting.provoked = true;

    const auto attacks = after(ScriptBuilder().then(Attack), far_away, ignoring);
    CHECK(attacks.has_target);
    CHECK(attacks.provoked);
    CHECK(!attacks.ignores);
    CHECK(!after(ScriptBuilder().then(Attack), std::nullopt).provoked);

    const auto passive = after(ScriptBuilder().then(BePassive), far_away, fighting);
    CHECK(!passive.has_target);
    CHECK(!passive.provoked);

    const auto ignores = after(ScriptBuilder().then(Ignore, {1}), far_away, fighting);
    CHECK(ignores.ignores);
    CHECK(!ignores.has_target);
    CHECK(!after(ScriptBuilder().then(Ignore, {0}), far_away, ignoring).ignores);
    CHECK(after(ScriptBuilder().then(Ignore, {0}), far_away, fighting).has_target);

    CHECK(after(ScriptBuilder().then(FightFoe), far_away).has_target);
    CHECK(!after(ScriptBuilder().then(FightFoe), std::nullopt).has_target);
    CHECK(Running(ScriptBuilder().then(Flee, {1})).after(0.0F).flees);

    // `FindTarget` finds a player within that many cells, seen or not.
    CHECK(after(ScriptBuilder().then(FindTarget, {0, 5}), NpcScript::Player{5119.0F}).has_target);
    CHECK(!after(ScriptBuilder().then(FindTarget, {0, 5}), NpcScript::Player{5120.0F}).has_target);
    // Nobody so near leaves it the target that it had.
    CHECK(after(ScriptBuilder().then(FindTarget, {0, 5}), NpcScript::Player{5120.0F}, fighting).has_target);
    CHECK(!after(ScriptBuilder().then(FindTarget, {12, 5}), near).has_target);
    // With -2, it targets whoever is noticed.
    const auto noticing = after(ScriptBuilder().then(FindTarget, {-2, 0}), near, ignoring);
    CHECK(noticing.has_target);
    CHECK(noticing.provoked);
    CHECK(!noticing.ignores);
    CHECK(!after(ScriptBuilder().then(FindTarget, {-2, 0}), far_away).has_target);
    CHECK(after(ScriptBuilder().then(FindTarget, {-2, 0}), far_away, fighting).has_target);
}

TEST_CASE("an NPC's script asks about the player character") {
    const auto answers = [](std::uint8_t function, std::vector<std::int16_t> arguments, std::int32_t expected,
                            Behaviour behaviour = {}, const ScriptBuilder& before = {}) {
        auto builder = before;
        const auto start = static_cast<std::int32_t>(builder.code.size());
        builder.when(ScriptBuilder::call(function, std::move(arguments)), 0, expected).go_to(start + 3);
        builder.then(PlayAction, {5});
        Running running(builder);
        running.behaviour = behaviour;
        running.player = NpcScript::Player{5200.0F, true, true, &running.sheet};
        running.after(0.0F);
        return running.script.take_action() == 5;
    };
    Behaviour fighting;
    fighting.has_target = true;
    CHECK(answers(0x2F, {}, 5));
    CHECK(answers(0x18, {}, 1000));
    CHECK(answers(0x18, {}, 5, fighting));
    CHECK(answers(0x16, {}, 0, fighting));
    CHECK(answers(0x15, {}, 13, {Behaviour::dormant}));
    CHECK(answers(0x14, {0}, 0));
    CHECK(answers(0x14, {0}, 1, {}, ScriptBuilder().then(Greet)));
    CHECK(answers(0x14, {-1}, 1, {}, ScriptBuilder().then(Greet)));
    CHECK(answers(0x14, {1}, 0, {}, ScriptBuilder().then(Greet)));
    CHECK(answers(0x09, {3}, 1, {}, ScriptBuilder().then(SetPlayerBit, {3, 1})));
    CHECK(answers(0x09, {3}, 1, {}, ScriptBuilder().then(SetBitOfParty, {3, 1})));
    CHECK(answers(0x09, {3}, 0, {}, ScriptBuilder().then(SetBit, {3, 1})));
    CHECK(answers(0x31, {2}, 4, {}, ScriptBuilder().then(SetPlayerFlag, {2, 3}).then(AddToPlayerFlag, {2, 1})));
    CHECK(answers(0x31, {2}, 2, {}, ScriptBuilder().then(SetPlayerFlag, {2, 3}).then(SubtractFromPlayerFlag, {2, 1})));
}

TEST_CASE("an NPC hears a player who speaks to it in its reach and sight, unless it does not listen") {
    const auto hears = [](NpcScript::Player player, std::int32_t number = 0, const ScriptBuilder& before = {}) {
        auto script = before;
        const auto handler = static_cast<std::int32_t>(10 * script.code.size() + 30);
        script.then(HandleEvent, {12, handler}).then(Delay, {30000}).then(End).then(PlayAction, {5}).then(End);
        Running running(script, 0, number);
        // Too far away to be greeted, but not gone.
        running.player = NpcScript::Player{5000.0F, true, false};
        CHECK(running.actions_in(2).empty());
        const bool heard = running.script.speak(player);
        CHECK(running.actions_in(3) == (heard ? Actions{5} : Actions{}));
        CHECK(running.script.is_with_player() == heard);
        return heard;
    };
    CHECK(hears({4096.0F, true, false}));
    CHECK(!hears({4097.0F, true, false}));
    CHECK(!hears({1000.0F, false, false}));
    CHECK(hears({1000.0F, false, false}, 90));
    CHECK(!hears({1000.0F, false, false}, 8));
    CHECK(hears({2048.0F, true, false}, 139));
    CHECK(!hears({2049.0F, true, false}, 139));
    CHECK(!hears(near, 0, ScriptBuilder().then(SetBit, {3, 1})));

    // A script with nothing to say accepts `speak` but does not stay with the player.
    Running silent(ScriptBuilder().then(End));
    silent.after(0.0F);
    CHECK(silent.script.speak(near));
    silent.after(0.0F);
    CHECK(!silent.script.is_with_player());
}

TEST_CASE("a passive NPC minds nobody any more once it has said goodbye") {
    for (const bool provoked : {false, true}) {
        CAPTURE(provoked);
        Running running(ScriptBuilder().then(Greet).then(FightFoe).then(Goodbye).then(End));
        running.behaviour.provoked = provoked;
        running.player = far_away;
        running.after(0.0F);
        CHECK(running.behaviour.has_target == provoked);
        CHECK(!running.script.is_with_player());
    }
}

namespace {

using Line = NpcScript::Line;
using Topic = NpcScript::Topic;
using Lines = std::vector<Line>;
using Topics = std::vector<Topic>;

ScriptBuilder::Operand message(std::int32_t number) { return {ScriptBuilder::Operand::Kind::Message, number, 0, {}}; }
ScriptBuilder::Operand keyword(std::int32_t number) { return {ScriptBuilder::Operand::Kind::Keyword, number, 0, {}}; }
ScriptBuilder::Operand word(std::int32_t number) { return {ScriptBuilder::Operand::Kind::Word, number, 0, {}}; }

} // namespace

TEST_CASE("an NPC's script says a message, and goes on once the player has read it") {
    const NpcScript::Texts texts{{"I carry a ~Letter~ for ~Fargrove~, and no ~more", "a", "~b~", "c"}, {}};
    Running running(ScriptBuilder()
                        .then(Message, {message(0)})
                        .then(SetMode, {-1})
                        .then(StartMessage, {message(1)})
                        .then(AddToMessage, {message(2)})
                        .then(OutMessage, {message(3)})
                        .then(SetMode, {8})
                        .then(Message, {message(9)}),
                    0, 37, texts);
    running.meet();
    CHECK(running.mode_after(0.0F) == Behaviour::roaming);
    CHECK(running.script.needs_reading());
    CHECK(!running.script.is_in_conversation());
    CHECK(running.script.take_lines() == Lines{{"I carry a Letter for Fargrove, and no more", false, 0}});
    CHECK(running.script.take_lines().empty());
    CHECK(running.mode_after(100.0F) == Behaviour::roaming);
    const auto& known = running.sheet.dialogue_states[37].topics;
    REQUIRE(known.size() == 2);
    CHECK(known[0].word == "Letter");
    CHECK(known[1].word == "Fargrove");
    CHECK(!known[0].asked);

    running.script.read_on();
    CHECK(running.mode_after(0.0F) == -1);
    CHECK(running.script.take_lines() == Lines{{"abc", false}});
    CHECK(known.size() == 3);
    running.script.read_on();
    CHECK(running.mode_after(0.0F) == 8);
    // A message that the script does not have gives an empty line, which still waits to be read.
    CHECK(running.script.take_lines() == Lines{{"", false, 9}});
    CHECK(running.script.needs_reading());

    // `TakeBackMessages` withdraws a message that nobody has read yet.
    Running taken(ScriptBuilder()
                      .then(HandleEvent, {12, 30})
                      .then(Message, {message(0)})
                      .then(SetMode, {-1})
                      .then(TakeBackMessages, {-1})
                      .then(End),
                  0, 37, texts);
    taken.meet();
    taken.after(0.0F);
    REQUIRE(taken.script.needs_reading());
    REQUIRE(taken.script.speak({1000.0F, true, false}));
    taken.after(0.0F);
    CHECK(!taken.script.needs_reading());
    taken.script.read_on();
    CHECK(taken.mode_after(0.0F) == Behaviour::roaming);

    // Having read on before there was anything to read does not count.
    Running hasty(ScriptBuilder().then(Message, {message(0)}).then(SetMode, {-1}), 0, 37, texts);
    hasty.meet();
    hasty.script.read_on();
    CHECK(hasty.mode_after(0.0F) == Behaviour::roaming);
    CHECK(hasty.mode_after(0.0F) == Behaviour::roaming);
}

TEST_CASE("what an NPC says over its head it goes on from by itself") {
    Running running(ScriptBuilder().then(Blurb, {message(0)}).then(SetMode, {-1}), 0, 87,
                    {{"Closed, by order of ~Lord Davenmor~!"}, {}});
    running.meet();
    CHECK(running.mode_after(0.0F) == Behaviour::roaming);
    CHECK(!running.script.needs_reading());
    CHECK(running.script.take_lines() == Lines{{"Closed, by order of Lord Davenmor!", true, 0}});
    CHECK(running.sheet.dialogue_states[87].topics.front().word == "Lord Davenmor");
    CHECK(running.mode_after(100.0F) == Behaviour::roaming);
    CHECK(running.script.overhead_lines() == 1);
    running.script.end_overhead_line();
    CHECK(running.script.overhead_lines() == 0);
    CHECK(running.mode_after(0.0F) == -1);

    // Only the latest lines are kept when nobody takes them.
    ScriptBuilder chatty;
    for (std::int32_t i = 0; i < 40; ++i) {
        chatty.then(Blurb, {message(i % 2)});
    }
    Running unheard(chatty, 0, 0, {{"a", "b"}, {}});
    for (int i = 0; i < 40; ++i) {
        unheard.after(0.1F);
    }
    const auto kept = unheard.script.take_lines();
    CHECK(kept.size() == 16);
    CHECK(kept.back() == Line{"b", true, 1});
}

TEST_CASE("an NPC's script goes on from each line over its head in turn, unless it has taken them back") {
    ScriptBuilder script;
    script.then(HandleEvent, {12, 40}).then(Blurb, {message(0)}).then(SetMode, {-1}).then(End);
    const NpcScript::Texts texts{{"a", "b"}, {}};
    const auto both_said = [&] {
        Running running(script, 0, 0, texts);
        running.meet();
        running.after(0.0F);
        CHECK(running.script.take_lines() == Lines{{"a", true, 0}});
        REQUIRE(running.script.speak({1000.0F, true, false}));
        running.after(0.0F);
        return running;
    };
    SUBCASE("in turn, also in a saved game") {
        script.then(Blurb, {message(1)}).then(SetMode, {8});
        auto said = both_said();
        CHECK(said.script.take_lines() == Lines{{"b", true, 1}});
        Running resumed(script, 0, 0, texts);
        resumed.script.resume(said.script.state());
        CHECK(resumed.script.overhead_lines() == 2);
        resumed.script.end_overhead_line();
        CHECK(resumed.mode_after(0.0F) == -1);
        resumed.script.end_overhead_line();
        resumed.script.end_overhead_line();
        CHECK(resumed.mode_after(0.0F) == 8);
        CHECK(resumed.script.overhead_lines() == 0);
    }
    SUBCASE("taken back") {
        script.then(TakeBackMessages, {-1});
        auto said = both_said();
        CHECK(said.script.overhead_lines() == 0);
        said.script.end_overhead_line();
        CHECK(said.mode_after(100.0F) == Behaviour::roaming);
    }
}

TEST_CASE("an NPC's script is told of each attack of the player's, and can have none hit it") {
    ScriptBuilder script;
    script.then(HandleEvent, {0, 40}).then(SetBit, {2, 1}).then(Delay, {30000}).then(End);
    script.then(BePassive).then(Blurb, {message(0)}).then(End);
    Running running(script, 0, 0, {{"I mean you no harm!"}, {}});
    // Too far away to be greeted.
    running.player = NpcScript::Player{5000.0F, true, false};
    CHECK(running.script.can_be_struck());
    running.after(0.0F);
    CHECK(!running.script.can_be_struck());
    CHECK(!running.script.is_with_player());
    for (int result = 0; result < 2; ++result) {
        running.behaviour.has_target = true;
        running.script.be_attacked();
        running.after(0.0F);
        CHECK(running.script.take_lines() == Lines{{"I mean you no harm!", true, 0}});
        CHECK(!running.behaviour.has_target);
        CHECK(running.script.is_with_player());
        running.after(0.1F);
        CHECK(running.script.take_lines().empty());
    }

    // A script without a handler ignores the attack.
    Running silent(ScriptBuilder().then(Delay, {30000}));
    silent.player = running.player;
    silent.script.be_attacked();
    silent.after(0.0F);
    CHECK(silent.script.can_be_struck());
    CHECK(!silent.script.is_with_player());
}

TEST_CASE("a player asks an NPC about what it has spoken of, and ends the conversation") {
    ScriptBuilder script;
    script.then(HandleEvent, {12, 70})
        .then(HandleEvent, {9, 120})
        .then(HandleEvent, {13, 210})
        .then(OfferNoTopics)
        .then(OfferTopic, {message(2)})
        .then(Delay, {30000})
        .then(End);
    script.then(Talk, {1}).then(HoldTopics, {1}).then(Message, {message(0)}).then(HoldTopics, {0}).then(End);
    script.then(AskedAbout, {keyword(0)}).go_to(16).then(GiveItem, {120}).then(End);
    script.then(AskedAbout, {keyword(1)}).go_to(20).then(Message, {message(1)}).then(End);
    script.then(End);
    script.then(SetMode, {7}).then(Goodbye).then(End);
    Running running(script, 0, 37,
                    {{"I carry a ~letter~ for ~Fargrove~, and ~nothing~ else.", "A town.", "Rumours"},
                     {"Letter", "FARGROVE", "RUMOURS"}});
    running.meet();
    running.after(0.0F);
    CHECK(!running.script.talks());
    CHECK(running.script.topics(running.sheet).empty());
    running.script.ask("Letter");
    running.after(0.0F);
    CHECK(!running.sheet.carries(120));

    REQUIRE(running.script.speak({1000.0F, true, false}));
    running.after(0.0F);
    CHECK(running.script.talks());
    CHECK(running.script.needs_reading());
    CHECK(running.script.topics(running.sheet).empty());
    running.script.read_on();
    running.after(0.0F);
    CHECK(!running.script.needs_reading());
    using Kind = Topic::Kind;
    CHECK(running.script.topics(running.sheet) ==
          Topics{{"RUMOURS", Kind::Offered}, {"FARGROVE", Kind::New}, {"Letter", Kind::New}});

    CHECK(running.script.take_lines() ==
          Lines{{.kind = Line::Kind::Cleared}, {"I carry a letter for Fargrove, and nothing else.", false, 0}});
    running.script.ask("fargrove");
    running.after(0.0F);
    CHECK(running.script.take_lines() == Lines{{.text = "Fargrove", .kind = Line::Kind::Player}, {"A town.", false, 1}});
    CHECK(running.script.topics(running.sheet) ==
          Topics{{"RUMOURS", Kind::Offered}, {"Letter", Kind::New}, {"FARGROVE", Kind::Asked}});
    // Asking counts as having read what was said.
    running.script.ask("LETTER");
    running.after(0.0F);
    CHECK(!running.script.needs_reading());
    CHECK(running.sheet.carries(120));
    CHECK(running.script.take_lines() ==
          Lines{{.text = "LETTER", .kind = Line::Kind::Player}, {.kind = Line::Kind::ItemGiven, .number = 120}});
    // Nobody has an answer for this one, and the player has asked all the same.
    running.script.ask("Rumours");
    running.after(0.0F);
    CHECK(running.script.take_lines() == Lines{{.text = "Rumours", .kind = Line::Kind::Player}});
    CHECK(running.script.talks());
    CHECK(running.behaviour.mode == Behaviour::roaming);

    running.script.leave(false);
    running.after(0.0F);
    CHECK(running.behaviour.mode == 7);
    CHECK(!running.script.talks());
    CHECK(!running.script.is_with_player());
    CHECK(running.script.topics(running.sheet).empty());
    // Another player has yet to hear of anything.
    data::Character stranger;
    REQUIRE(running.script.speak({1000.0F, true, false}));
    running.after(0.0F);
    running.script.read_on();
    running.after(0.0F);
    CHECK(running.script.topics(stranger) == Topics{{"RUMOURS", Kind::Offered}});
}

TEST_CASE("the topics of an NPC are those on offer, then the new ones from the last learned, then those asked about") {
    using Kind = Topic::Kind;
    const auto topics_after = [](const ScriptBuilder& switching, std::vector<std::string> asked = {}) {
        auto script = ScriptBuilder()
                          .then(SetGreetingRange, {0})
                          .then(OfferNoTopics)
                          .then(OfferTopic, {message(0)})
                          .then(OfferTopic, {message(1)})
                          .then(OfferTopic, {message(2)});
        script.code.insert(script.code.end(), switching.code.begin(), switching.code.end());
        script.then(Talk, {1}).then(Delay, {1000}).then(End);
        Running running(script, 0, 37,
                        {{"TRAINING", "ARMOUR", "NOT ANSWERED"}, {"Armour", "Bread", "Cheese", "Dates", "Training"}});
        for (const auto* learned : {"cheese", "armour", "bread", "dates", "gossip"}) {
            running.sheet.learn(37, learned);
        }
        running.meet();
        running.after(0.0F);
        for (const auto& topic : asked) {
            running.script.ask(topic);
            running.after(0.0F);
        }
        return running.script.topics(running.sheet);
    };
    const Topic training{"Training", Kind::Offered};
    const Topic armour{"Armour", Kind::Offered};
    const Topics learned{{"Dates", Kind::New}, {"Bread", Kind::New}, {"Cheese", Kind::New}};
    const auto with = [&](Topics offered) {
        offered.insert(offered.end(), learned.begin(), learned.end());
        return offered;
    };
    CHECK(topics_after({}) == with({training, armour}));
    CHECK(topics_after({}, {"Dates", "Armour", "Bread"}) == Topics{training,
                                                                   armour,
                                                                   {"Cheese", Kind::New},
                                                                   {"Bread", Kind::Asked},
                                                                   {"Dates", Kind::Asked}});

    // One that is held back is no learned one either, and comes back in its place.
    const auto withhold = [](std::int32_t text) {
        return ScriptBuilder()
            .then(WithholdTopic, {word(-2), message(text)})
            .then(WithholdTopic, {word(-1), message(text)});
    };
    CHECK(topics_after(withhold(1)) == with({training}));
    CHECK(topics_after(withhold(0)) == with({armour}));
    CHECK(topics_after(withhold(0).then(OfferAgain, {message(1)})) == with({armour}));
    CHECK(topics_after(withhold(0).then(OfferAgain, {message(0)})) == with({training, armour}));
    CHECK(topics_after(withhold(0).then(OfferNoTopics).then(OfferTopic, {message(0)})) ==
          Topics{training,
                 {"Dates", Kind::New},
                 {"Bread", Kind::New},
                 {"Armour", Kind::New},
                 {"Cheese", Kind::New}});
}

TEST_CASE("an NPC that takes the Sword of Flame holds back the topic that is the tenth keyword of its script") {
    const auto topics_after_taking = [](std::int32_t item) {
        Running running(ScriptBuilder()
                            .then(SetGreetingRange, {0})
                            .then(OfferTopic, {message(0)})
                            .then(OfferTopic, {message(1)})
                            .then(TakeItem, {item})
                            .then(Talk, {1})
                            .then(End),
                        0, 64, {{"J", "B"}, {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J"}});
        running.meet();
        running.after(0.0F);
        return running.script.topics(running.sheet);
    };
    CHECK(topics_after_taking(257).size() == 2);
    CHECK(topics_after_taking(258) == Topics{{"B", Topic::Kind::Offered}});
}

TEST_CASE("an NPC's script teaches a player topics for other NPCs too") {
    Running running(ScriptBuilder().then(TeachTopic, {word(-1), word(-2), message(0)}).then(
                        TeachTopic, {word(-1), word(52), message(1)}),
                    0, 37, {{"Seers", "Ellowyn"}, {}});
    running.meet();
    running.after(0.0F);
    CHECK(running.sheet.dialogue_states[37].topics.front().word == "Seers");
    CHECK(running.sheet.dialogue_states[52].topics.front().word == "Ellowyn");
}

TEST_CASE("an NPC's script gives and takes items and sets quests, and asks about them") {
    const auto answers = [](std::uint8_t function, std::vector<std::int16_t> arguments, std::int32_t expected,
                            const ScriptBuilder& before = {}, bool with_sheet = true) {
        auto builder = before;
        const auto start = static_cast<std::int32_t>(builder.code.size());
        builder.when(ScriptBuilder::call(function, std::move(arguments)), 0, expected).go_to(start + 3);
        builder.then(PlayAction, {5});
        Running running(builder, 0, 37);
        running.sheet.race = 3;
        running.sheet.is_female = true;
        running.sheet.classes = {2, 9, 0, 0, 0};
        running.player = NpcScript::Player{5000.0F, true, false, with_sheet ? &running.sheet : nullptr};
        running.after(0.0F);
        return running.script.take_action() == 5;
    };
    const auto given = ScriptBuilder().then(GiveItem, {120});
    CHECK(answers(0x0B, {120}, 1, given));
    CHECK(answers(0x1F, {120}, 1, given));
    CHECK(answers(0x0B, {121}, 0, given));
    CHECK(answers(0x0B, {120}, 0, ScriptBuilder().then(GiveItem, {120}).then(TakeItem, {120})));
    CHECK(answers(0x0B, {120}, 1, ScriptBuilder().then(GiveItem, {120}).then(GiveItem, {120}).then(TakeItem, {120})));
    CHECK(answers(0x0B, {120}, 0, given, false));

    const auto begun = ScriptBuilder().then(SetQuest, {-1, 83, 2});
    CHECK(answers(0x21, {-1, 83}, 2, begun));
    CHECK(answers(0x21, {-1, 82}, 0, begun));
    CHECK(answers(0x22, {83, 2}, 1, begun));
    CHECK(answers(0x22, {83, 1}, 0, begun));
    CHECK(answers(0x22, {82, 0}, 1, begun));
    CHECK(answers(0x22, {83, 0}, 0, begun));
    CHECK(answers(0x21, {-1, 83}, 0, begun, false));
    // No quest has such a number.
    CHECK(answers(0x21, {-1, 256}, 0, ScriptBuilder().then(SetQuest, {-1, 256, 1}).then(SetQuest, {-1, -1, 1})));

    // Player bits that a script keeps for itself, and for another NPC.
    CHECK(answers(0x09, {3}, 1, ScriptBuilder().then(SetPlayerBitWithOthers, {-2, 3, 1})));
    CHECK(answers(0x20, {-2, 3}, 1, ScriptBuilder().then(SetPlayerBit, {3, 1})));
    CHECK(answers(0x20, {52, 3}, 1, ScriptBuilder().then(SetPlayerBitWithOthers, {52, 3, 1})));
    CHECK(answers(0x09, {3}, 0, ScriptBuilder().then(SetPlayerBitWithOthers, {52, 3, 1})));
    CHECK(answers(0x09, {3}, 0, ScriptBuilder().then(SetPlayerBit, {3, 1}).then(SetPlayerBit, {3, 0})));
    CHECK(answers(0x09, {3}, 0, ScriptBuilder().then(SetPlayerBit, {3, 1}), false));

    CHECK(answers(0x02, {-1}, 1));
    CHECK(answers(0x03, {-1}, 3));
    CHECK(answers(0x04, {1}, 9));
    CHECK(answers(0x03, {-1}, 0, {}, false));
}

TEST_CASE("an NPC's script shows the player a quest, and what it keeps of them is in their sheet") {
    Running running(ScriptBuilder().then(ShowQuest, {83}).then(SetPlayerBit, {1, 1}).then(GiveItem, {120}), 0, 37);
    running.meet();
    running.after(0.0F);
    CHECK(running.script.take_shown_quest() == 83);
    CHECK(!running.script.take_shown_quest());
    CHECK(running.sheet.dialogue_states[37].flags == 2);
    CHECK(running.sheet.carried == std::vector<data::Character::Carried>{{120, 1, false}});
    CHECK(running.script.take_given() == std::vector<std::int32_t>{120});
    CHECK(running.script.take_given().empty());
}

TEST_CASE("an NPC's script offers the player a heraldry and goes on at once, also with none left to offer") {
    const auto script = ScriptBuilder().then(OfferHeraldry, {2}).then(SetPlayerBit, {1, 1});
    Running running(script, 0, 37);
    running.meet();
    running.after(0.0F);
    CHECK(running.sheet.heraldry_offer == 2);
    CHECK(running.sheet.heraldries == 0);
    CHECK(running.sheet.dialogue_states[37].flags == 2);

    // Without a quest the offer has only this one.
    Running without_lines(script, 0, 37);
    without_lines.sheet.add_heraldry(11);
    without_lines.meet();
    without_lines.after(0.0F);
    CHECK(without_lines.sheet.heraldry_offer == 0);
    CHECK(without_lines.sheet.dialogue_states[37].flags == 2);
}

TEST_CASE("an NPC's script tells the player what it gives and takes, and can empty the conversation") {
    const auto script = ScriptBuilder()
                            .then(GiveItem, {120})
                            .then(TakeItem, {120})
                            .then(GiveGold, {20})
                            .then(TakeGold, {500})
                            .then(ClearConversation)
                            .then(GiveExperience, {-1, 2500})
                            .then(GiveExperience, {0, 500});
    Running running(script, 0, 37);
    running.sheet.gold = 100;
    running.sheet.hit_points = 1;
    running.meet();
    running.after(0.0F);
    using Kind = Line::Kind;
    const Lines first_lines{{.kind = Kind::ItemGiven, .number = 120}, {.kind = Kind::ItemTaken, .number = 120},
                            {.kind = Kind::GoldGiven, .number = 20}, {.kind = Kind::GoldTaken, .number = 120},
                            {.kind = Kind::Cleared}};
    auto told = first_lines;
    told.push_back({.kind = Kind::Experience, .number = 2500});
    told.push_back({.kind = Kind::Experience, .number = 500});
    CHECK(running.script.take_lines() == told);
    CHECK(running.script.take_experience() == 3000);
    CHECK(running.script.take_experience() == 0);

    // The dead gain no experience.
    Running dead(script, 0, 37);
    dead.sheet.gold = 100;
    dead.sheet.hit_points = 0;
    dead.meet();
    dead.after(0.0F);
    CHECK(dead.script.take_lines() == first_lines);
    CHECK(dead.script.take_experience() == 0);
}

TEST_CASE("an NPC's script heals its NPC, changes an attribute of the player by a step and gives them a heraldry") {
    constexpr std::int32_t itself = -2;
    constexpr std::int32_t untold = -3;
    constexpr std::int32_t by_five = -4;
    constexpr std::int32_t hit_points = 1;
    constexpr std::int32_t raised = 3;
    constexpr std::int32_t lowered = 4;
    constexpr std::int32_t heraldry = 5;
    const auto script = ScriptBuilder()
                            .then(ChangeStat, {itself, hit_points, 0})
                            .then(ChangeStat, {itself, hit_points, 5})
                            .then(ChangeStat, {-1, raised, data::Honor})
                            .then(ChangeStat, {by_five, raised, data::Honor})
                            .then(ChangeStat, {untold, raised, data::Honor})
                            .then(ChangeStat, {-1, lowered, data::Strength})
                            .then(ChangeStat, {untold, lowered, data::Strength})
                            .then(ChangeStat, {-1, lowered, data::Agility})
                            .then(ChangeStat, {by_five, raised, data::Vitality})
                            .then(ChangeStat, {-1, raised, data::Intellect})
                            .then(ChangeStat, {-1, heraldry, 20})
                            .then(ChangeStat, {-1, heraldry, 20});
    Running running(script);
    // Strength, Intellect, Dexterity, Agility, Vitality and Honor: none goes above 1000 or below 1.
    running.sheet.attributes = {10, 1000, 10, 1, 998, 3};
    running.meet();
    running.after(0.0F);
    CHECK(running.sheet.attributes == std::array<std::int16_t, data::attribute_count>{8, 1000, 10, 1, 1000, 10});
    CHECK(running.sheet.heraldries == std::uint64_t{1} << 20U);
    using Kind = Line::Kind;
    CHECK(running.script.take_lines() ==
          Lines{{.kind = Kind::AttributeGained, .number = data::Honor, .value = 4},
                {.kind = Kind::AttributeGained, .number = data::Honor, .value = 9},
                {.kind = Kind::AttributeLost, .number = data::Strength, .value = 9},
                {.kind = Kind::AttributeGained, .number = data::Vitality, .value = 1000},
                {.kind = Kind::HeraldryGained, .number = 20}});
    const auto commands = running.script.take_commands();
    REQUIRE(commands.size() == 2);
    CHECK(std::get<NpcScript::Heal>(commands[0]).hit_points == 0);
    CHECK(std::get<NpcScript::Heal>(commands[1]).hit_points == 5);
}

TEST_CASE("an NPC's script starts a player on a class and gives it, and asks what a slot holds and who may take one") {
    constexpr std::uint8_t give_class = 0x76;
    constexpr std::uint8_t start_class_quest = 0x77;
    constexpr std::uint8_t class_in_slot = 0x04;
    constexpr std::uint8_t standing_or_level = 0x11;
    constexpr std::uint8_t class_quest_in_slot = 0x32;
    constexpr std::uint8_t can_take_class = 0x33;
    const auto keep = [](std::int32_t player_flag, std::uint8_t function, std::vector<std::int16_t> arguments = {}) {
        return std::vector{word(player_flag), ScriptBuilder::call(function, std::move(arguments))};
    };
    const auto script = ScriptBuilder()
                            .then(SetPlayerFlag, keep(4, can_take_class, {2, 3, 6}))
                            .then(SetPlayerFlag, keep(5, can_take_class, {2, 3, 7}))
                            .then(start_class_quest, {2, 6})
                            // A slot that holds a class or an open quest stays as it is.
                            .then(start_class_quest, {2, 7})
                            .then(give_class, {2, 7})
                            .then(SetPlayerFlag, keep(0, class_in_slot, {2}))
                            .then(SetPlayerFlag, keep(1, class_quest_in_slot, {2}))
                            .then(give_class, {2, 6})
                            .then(give_class, {1, 3})
                            .then(give_class, {1, 2})
                            .then(give_class, {5, 2})
                            .then(SetPlayerFlag, keep(2, class_quest_in_slot, {2}))
                            .then(SetPlayerFlag, keep(3, standing_or_level))
                            .then(SetPlayerFlag, keep(6, can_take_class, {2, 2, 6}))
                            .then(SetPlayerFlag, keep(7, class_in_slot, {5}));
    const auto met = [&](Running& running) -> const auto& {
        running.sheet.classes = {4, 0, 0, 0, 0};
        running.sheet.level = 12;
        // What the invented class 6 asks for in the Collector's Edition. Class 7 asks for more Dexterity.
        running.sheet.attributes = {20, 5, 30, 0, 15, 45};
        running.sheet.skills = {{1, 3}, {2, 6}, {4, 7}, {6, 2}};
        running.meet();
        running.after(0.0F);
        return running.script.state().player_flags;
    };
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto character_rules = test_character_rules(steam);
        Running running(script);
        running.script.set_growth_rules(rules::Growth(steam, character_rules));
        const auto& kept = met(running);
        CHECK(running.sheet.classes == std::array<std::int8_t, data::Character::class_slots>{4, 3, 6, 0, 0});
        CHECK(kept == std::array<std::int32_t, 8>{-6, 6, 0, steam ? 12 : 0, 1, steam ? 1 : 0, 0, 0});
        // The ability of one of the first four classes in Steam, which the player is told of as of any item.
        CHECK(running.script.take_given() == (steam ? std::vector<std::int32_t>{954} : std::vector<std::int32_t>{}));
        CHECK(running.sheet.carries(954) == steam);
        CHECK(running.script.take_lines().empty());
    }

    Running without_rules(script);
    const auto& kept = met(without_rules);
    CHECK(without_rules.sheet.classes == std::array<std::int8_t, data::Character::class_slots>{4, 3, 6, 0, 0});
    CHECK(kept == std::array<std::int32_t, 8>{-6, 6, 0, 0, 0, 0, 0, 0});
    CHECK(without_rules.script.take_given().empty());
}

TEST_CASE("an NPC's script asks whether a player is in a level") {
    constexpr std::uint8_t is_player_in_level = 0x2E;
    const auto answer = [](std::optional<std::int32_t> player_level) {
        Running running(ScriptBuilder().then(SetPlayerFlag, {word(0), ScriptBuilder::call(is_player_in_level, {3})}));
        if (player_level) {
            running.meet();
            running.player_level = *player_level;
        }
        running.after(0.0F);
        return running.script.state().player_flags[0];
    };
    CHECK(answer(3) == 1);
    CHECK(answer(2) == 0);
    CHECK(answer(-1) == 0);
    CHECK(answer(std::nullopt) == 0);
}

TEST_CASE("an NPC's script has a prop do an action, and names the prop by its record and its level") {
    constexpr std::uint8_t animate_prop = 0x4C;
    Running running(ScriptBuilder().then(animate_prop, {82, 1, 23}).then(animate_prop, {267, 0, 18}));
    running.after(0.0F);
    const auto commands = running.script.take_commands();
    REQUIRE(commands.size() == 2);
    const auto& in_level = std::get<NpcScript::AnimatedProp>(commands[0]);
    CHECK(in_level.object == 100082);
    CHECK(in_level.action == 23);
    const auto& without_level = std::get<NpcScript::AnimatedProp>(commands[1]);
    CHECK(without_level.object == 267);
    CHECK(without_level.action == 18);
}

TEST_CASE("an NPC's script puts an item on its NPC once, and takes it off again") {
    constexpr std::uint8_t equips = 0x6A;
    Running running(ScriptBuilder()
                        .then(equips, {7, 1})
                        .then(equips, {9, 2})
                        .then(equips, {7, 1})
                        .then(equips, {0, 1})
                        .then(equips, {-1, 1})
                        .then(Delay, {1000})
                        .then(equips, {7, 0})
                        .then(equips, {8, 0}));
    CHECK(running.script.equipped_items() == std::vector<std::uint16_t>{7, 9, 8});
    CHECK(running.after(0.0F).equipped == std::vector<std::uint16_t>{7, 9});
    CHECK(running.after(1.1F).equipped == std::vector<std::uint16_t>{9});
    CHECK(running.script.take_unknown_keywords().empty());
}

TEST_CASE("an NPC's script makes its NPC solid or passable, turns it at once, has it attack and kills it") {
    constexpr std::uint8_t is_safe = 0x45;
    constexpr std::uint8_t collides = 0x78;
    constexpr std::uint8_t turns = 0x71;
    constexpr std::uint8_t dies = 0x34;
    Running running(ScriptBuilder()
                        .then(is_safe, {1})
                        .then(collides, {0})
                        .then(turns, {768})
                        .then(Delay, {1000})
                        .then(collides, {1})
                        .then(FightFoe)
                        .then(dies));
    CHECK(!running.script.orders().collides);
    CHECK(running.after(0.0F).collides == false);
    CHECK(running.script.take_heading() == 768.0F);
    CHECK(!running.script.take_heading());
    CHECK(!running.script.take_attack());
    CHECK(!running.script.take_suicide());
    CHECK(running.script.orders().cannot_be_hurt);
    running.meet();
    CHECK(running.after(1.1F).collides == true);
    CHECK(running.script.take_attack());
    CHECK(!running.script.take_attack());
    CHECK(running.script.take_suicide());
    CHECK(!running.script.take_suicide());
    CHECK(!running.script.orders().cannot_be_hurt);
    CHECK(running.script.take_unknown_keywords().empty());
}

TEST_CASE("an NPC's script asks whether the player is in combat") {
    constexpr std::uint8_t in_combat = 0x28;
    for (const bool fights : {false, true}) {
        CAPTURE(fights);
        Running running(ScriptBuilder()
                            .when(ScriptBuilder::call(in_combat, {-1}), 0, 1)
                            .go_to(3)
                            .then(SetMode, {-1})
                            .then(End));
        running.meet();
        running.player->in_combat = fights;
        CHECK(running.mode_after(0.0F) == (fights ? -1 : Behaviour::roaming));
        CHECK(running.script.take_unknown_keywords().empty());
    }
}

TEST_CASE("an NPC's script has it fade until it is unseen, and come back") {
    Running running(ScriptBuilder().then(Fade, {0}).then(Delay, {1000}).then(Fade, {1}));
    CHECK(!running.script.orders().unseen);
    CHECK(running.after(0.0F).unseen);
    CHECK(!running.after(1.0F).unseen);
}

namespace {

ScriptBuilder::Operand target(std::int32_t instruction) {
    return {ScriptBuilder::Operand::Kind::Target, 10 * instruction, 0, {}};
}

// A vow with three replies, each of which sets a mode of its own: -1, 8 and 9.
ScriptBuilder question_script() {
    ScriptBuilder builder;
    builder.then(Question, {message(0), message(1), message(2), message(3)})
        .then(ContinueByReply, {target(4), target(6), target(8), target(2)})
        .then(SetMode, {17})
        .then(End)
        .then(SetMode, {-1})
        .then(End)
        .then(SetMode, {8})
        .then(End)
        .then(SetMode, {9})
        .then(End);
    return builder;
}
const NpcScript::Texts vow_spell{{"Do you ~vow~ it?", "YES", "NO", "NOT NOW"}, {}};

} // namespace

TEST_CASE("an NPC's script asks a question, and goes on by the reply that the player picks") {
    Running running(question_script(), 0, 17, vow_spell);
    running.meet();
    CHECK(running.script.replies().empty());
    CHECK(running.mode_after(0.0F) == Behaviour::roaming);
    CHECK(running.script.needs_reading());
    CHECK(running.script.take_lines() == Lines{{"Do you vow it?", false, 0}});
    CHECK(running.sheet.dialogue_states[17].topics.size() == 1);
    CHECK(running.script.is_in_conversation());
    REQUIRE(running.script.replies().size() == 3);
    CHECK(running.script.replies()[2] == "NOT NOW");

    // Reading on is no answer, and neither is a reply that was not offered.
    running.script.read_on();
    running.script.answer(3);
    CHECK(running.mode_after(0.0F) == Behaviour::roaming);
    CHECK(running.script.replies().size() == 3);

    SUBCASE("the second") {
        running.script.answer(1);
        CHECK(running.mode_after(0.0F) == 8);
        CHECK(running.script.take_lines() == Lines{{.text = "NO", .kind = Line::Kind::Player}});
        CHECK(running.script.replies().empty());
        CHECK(!running.script.needs_reading());
    }
    SUBCASE("the first, in a saved game") {
        Running resumed(question_script(), 0, 17, vow_spell);
        resumed.script.resume(running.script.state());
        resumed.behaviour = running.behaviour;
        resumed.meet();
        REQUIRE(resumed.script.replies().size() == 3);
        resumed.script.answer(0);
        CHECK(resumed.mode_after(0.0F) == -1);
    }
    SUBCASE("leaving picks the last") {
        running.script.leave(false);
        CHECK(running.mode_after(0.0F) == 9);
    }
    SUBCASE("leaving picks the first by the rules of Steam") {
        running.script.leave(true);
        CHECK(running.mode_after(0.0F) == -1);
    }
}

TEST_CASE("how far the player can go in a conversation of Steam depends on the script") {
    CHECK(NpcScript({}, 0, 37).conversation_range() == 4352.0F);
    CHECK(NpcScript({}, 0, 96).conversation_range() == 8448.0F);
    CHECK(NpcScript({}, 0, 147).conversation_range() == 20736.0F);
}

TEST_CASE("a question without replies is a message, and one that is taken back has no replies left") {
    Running plain(ScriptBuilder().then(Question, {message(0)}).then(SetMode, {-1}), 0, 17, vow_spell);
    plain.meet();
    plain.after(0.0F);
    CHECK(plain.script.replies().empty());
    plain.script.read_on();
    CHECK(plain.mode_after(0.0F) == -1);

    auto builder = question_script();
    builder.code[2] = ScriptBuilder().then(TakeBackMessages, {-1}).code[0];
    builder.code[2].offset = 20;
    builder.then(HandleEvent, {12, 20});
    Running taken(builder, 0, 17, vow_spell);
    // The handler is registered by hand, as the question suspends the script before its last instruction.
    auto state = taken.script.state();
    state.handlers[12] = 2;
    taken.script.resume(state);
    taken.meet();
    taken.after(0.0F);
    REQUIRE(taken.script.replies().size() == 3);
    REQUIRE(taken.script.speak({1000.0F, true, false}));
    taken.after(0.0F);
    CHECK(taken.script.replies().empty());
    CHECK(!taken.script.needs_reading());
    taken.script.answer(0);
    CHECK(taken.mode_after(0.0F) == Behaviour::roaming);
}

TEST_CASE("an NPC's script gives gold and takes it, as much as there is") {
    // Returns the gold of the player and of the NPC after the script.
    const auto gold_after = [](const ScriptBuilder& script, bool with_sheet = true) {
        auto builder = script;
        builder.then(SetFlag, {ScriptBuilder::Operand{ScriptBuilder::Operand::Kind::Word, 1, 0, {}},
                               ScriptBuilder::call(0x0D, {-2})});
        Running running(builder, 0, 17, {}, 30);
        running.sheet.gold = 100;
        running.player = NpcScript::Player{5000.0F, true, false, with_sheet ? &running.sheet : nullptr};
        running.after(0.0F);
        return std::pair(running.sheet.gold, running.script.state().flags[1]);
    };
    CHECK(gold_after({}) == std::pair(100, 30));
    CHECK(gold_after(ScriptBuilder().then(TakeGold, {40})) == std::pair(60, 70));
    CHECK(gold_after(ScriptBuilder().then(TakeGold, {250})) == std::pair(0, 130));
    CHECK(gold_after(ScriptBuilder().then(GiveGold, {20})) == std::pair(120, 10));
    // It gives what it does not have, and has nothing left then.
    CHECK(gold_after(ScriptBuilder().then(GiveGold, {500})) == std::pair(600, 0));
    CHECK(gold_after(ScriptBuilder().then(TakeGold, {40}), false) == std::pair(100, 30));

    // What the player has, by the function that scripts ask a price with.
    ScriptBuilder asks;
    asks.when(ScriptBuilder::call(0x0D, {-1}), 2, 100).go_to(3).then(SetMode, {-1});
    Running poor(asks);
    poor.sheet.gold = 99;
    poor.meet();
    CHECK(poor.mode_after(0.0F) == -1);
    Running rich(asks);
    rich.sheet.gold = 100;
    rich.meet();
    CHECK(rich.mode_after(0.0F) == Behaviour::roaming);
}

namespace {

// The NPC at the origin, with a captain of kind 416 at 3,000 units and another at 1,000, a dead one at 500, a monster
// at 2,000 and a second one, which sides with the player, at 1,500.
std::vector<simulation::Fellow> camp_fellows() {
    return {{8, 400, {0, 0, 0}, 1600, 35, true, false, false},   {9, 416, {3000, 0, 0}, 1600, 50, true, false, false},
            {12, 416, {0, 0, 1000}, 1600, 60, true, false, false}, {13, 416, {500, 0, 0}, 1600, 0, false, false, false},
            {10, 500, {0, 0, 2000}, 1600, 20, true, true, false},  {11, 501, {0, 0, 1500}, 1600, 25, true, true, true}};
}

// What a script function answers after `before`, among the creatures of the camp: -99 when it is none of -1 to 1000.
std::int32_t answer_of(std::uint8_t function, std::vector<std::int16_t> arguments, const ScriptBuilder& before,
                       const std::function<void(Running&)>& prepare = {}) {
    auto builder = before;
    builder.then(SetFlag, {ScriptBuilder::Operand{ScriptBuilder::Operand::Kind::Word, 1, 0, {}},
                           ScriptBuilder::call(function, std::move(arguments))});
    Running running(builder);
    running.creatures = camp_fellows();
    running.sheet.hit_points = 77;
    running.sheet.gold = 5;
    if (prepare) {
        prepare(running);
    }
    running.after(0.0F);
    return running.script.state().flags[1];
}

constexpr std::uint8_t target_opcode = 0x16;
constexpr std::uint8_t target_range = 0x18;
constexpr std::uint8_t hit_points_of = 0x1A;

} // namespace

TEST_CASE("an NPC's script finds the nearest creature of a kind, and says what its target is") {
    const auto finds = [](std::int32_t kind, std::int32_t cells) {
        return ScriptBuilder().then(FindTarget, {kind, cells});
    };
    CHECK(answer_of(target_opcode, {}, {}) == -1);
    // The living one within two cells, not the nearer dead one.
    CHECK(answer_of(target_opcode, {}, finds(416, 2)) == 416);
    CHECK(answer_of(hit_points_of, {-3}, finds(416, 2)) == 60);
    CHECK(answer_of(target_range, {}, finds(416, 4)) == 0);
    CHECK(answer_of(hit_points_of, {-3}, finds(500, 4)) == 20);
    CHECK(answer_of(target_range, {}, finds(500, 4)) == 1);
    // None of that kind, or none so near: it has no target, and one that it had it keeps.
    CHECK(answer_of(target_opcode, {}, finds(417, 20)) == -1);
    CHECK(answer_of(target_opcode, {}, finds(500, 1)) == -1);
    CHECK(answer_of(target_range, {}, finds(500, 1)) == 1000);
    CHECK(answer_of(target_opcode, {}, finds(416, 2).then(FindTarget, {417, 20})) == 416);
    CHECK(answer_of(hit_points_of, {-3}, finds(416, 2).then(FindTarget, {416, 1})) == 60);
    // The one that it has it keeps while that one is within the range, though another has come nearer.
    Running keeps(finds(416, 4).then(Delay, {100}).then(FindTarget, {416, 4}));
    keeps.creatures = camp_fellows();
    keeps.creatures[2].feet = {0, 0, 3500};
    keeps.after(0.0F);
    CHECK(keeps.behaviour.target == 9);
    keeps.creatures[2].feet = {0, 0, 1000};
    keeps.after(0.2F);
    CHECK(keeps.behaviour.target == 9);

    // The player character in its place, and back.
    const auto with_player = [](Running& running) { running.player = NpcScript::Player{900.0F, true, true}; };
    CHECK(answer_of(target_opcode, {}, finds(416, 2).then(FindTarget, {0, 2}), with_player) == 0);
    CHECK(answer_of(target_opcode, {}, finds(416, 2).then(Attack), with_player) == 0);
    CHECK(answer_of(target_opcode, {}, finds(416, 2).then(BePassive)) == -1);
    CHECK(answer_of(target_opcode, {}, finds(416, 2).then(Ignore, {1})) == -1);
    CHECK(answer_of(target_opcode, {}, finds(416, 2).then(FightFoe)) == 416);

    // A target that has died is none at the next update.
    Running running(finds(416, 2).then(Delay, {100}).then(
        SetFlag,
        {ScriptBuilder::Operand{ScriptBuilder::Operand::Kind::Word, 1, 0, {}}, ScriptBuilder::call(target_opcode)}));
    running.creatures = camp_fellows();
    running.after(0.0F);
    CHECK(running.behaviour.target == 12);
    CHECK(!running.behaviour.has_target);
    running.creatures[2].alive = false;
    running.after(0.2F);
    CHECK(!running.behaviour.target);
    CHECK(running.script.state().flags[1] == -1);
}

TEST_CASE("an NPC's script finds the nearest foe that it sees, and no ally of the player") {
    const auto foe = ScriptBuilder().then(FindTarget, {-1, 4});
    CHECK(answer_of(target_opcode, {}, foe) == 500);
    CHECK(answer_of(target_opcode, {}, ScriptBuilder().then(FindTarget, {-1, 1})) == -1);
    CHECK(answer_of(target_opcode, {}, foe, [](Running& running) { running.out_of_sight = {10}; }) == -1);
    CHECK(answer_of(target_opcode, {}, foe, [](Running& running) { running.creatures[5].ally = false; }) == 501);
    CHECK(answer_of(target_opcode, {}, ScriptBuilder().then(Ignore, {1}).then(FindTarget, {-1, 4})) == -1);
    // It drops the player character for it.
    Running running(ScriptBuilder().then(Attack).then(FindTarget, {-1, 1}));
    running.creatures = camp_fellows();
    running.meet();
    running.after(0.0F);
    CHECK(!running.behaviour.has_target);
    CHECK(!running.behaviour.target);
}

TEST_CASE("an NPC's script asks for the hit points and the gold of the player, of itself and of a creature") {
    CHECK(answer_of(hit_points_of, {-2}, {}) == 35);
    CHECK(answer_of(hit_points_of, {9}, {}) == 50);
    CHECK(answer_of(hit_points_of, {99}, {}) == 0);
    const auto with_player = [](Running& running) { running.meet(); };
    CHECK(answer_of(hit_points_of, {-1}, {}, with_player) == 77);
    CHECK(answer_of(hit_points_of, {0}, {}, with_player) == 77);
    CHECK(answer_of(hit_points_of, {-1}, {}) == 0);
    CHECK(answer_of(hit_points_of, {-3}, ScriptBuilder().then(Attack), with_player) == 77);
    CHECK(answer_of(hit_points_of, {-3}, {}, with_player) == 0);
    CHECK(answer_of(0x0D, {-3}, ScriptBuilder().then(Attack), with_player) == 5);
    CHECK(answer_of(0x0D, {9}, {}, with_player) == 0);
    // An NPC that is not among the creatures counts as unhurt.
    CHECK(answer_of(hit_points_of, {-2}, {}, [](Running& running) { running.creatures.clear(); }) == 1);
}

TEST_CASE("an NPC's script has it side with the player, or stay with the first creature of a kind") {
    constexpr std::uint8_t is_ally = 0x29;
    CHECK(answer_of(is_ally, {}, {}) == 0);
    CHECK(answer_of(is_ally, {}, ScriptBuilder().then(SideWith, {1})) == 1);
    CHECK(answer_of(is_ally, {}, ScriptBuilder().then(SideWith, {1}).then(SideWith, {0})) == 0);
    CHECK(answer_of(is_ally, {}, ScriptBuilder().then(SideWith, {-416})) == 0);

    const auto follows_after = [](std::int32_t whom) {
        Running running(ScriptBuilder().then(SideWith, {whom}));
        running.creatures = camp_fellows();
        running.behaviour.follows = 77;
        running.after(0.0F);
        return running.behaviour.follows;
    };
    CHECK(follows_after(-416) == 9);
    CHECK(follows_after(-500) == 10);
    CHECK(!follows_after(-417));
    CHECK(follows_after(1) == level::player_number);
    CHECK(!follows_after(0));
}

TEST_CASE("an NPC's script keeps bits for the NPCs of its number, and flags and timers for the world") {
    Running writer(ScriptBuilder()
                       .then(SetNpcBit, {3, 1})
                       .then(SetNpcBit, {5, 1})
                       .then(SetNpcBit, {5, 0})
                       .then(SetNpcBit, {32, 1})
                       .then(SetGlobalFlag, {255, -7})
                       .then(SetGlobalFlag, {256, 1})
                       .then(StartWorldTimer, {31, 30})
                       .then(StartWorldTimer, {32, 30}),
                   0, 26);
    writer.after(0.0F);
    auto& world = writer.flags;
    data::SharedScriptState kept;
    kept.npc_bits[26] = 8;
    kept.global_flags[255] = -7;
    kept.timers[31] = 30.0F;
    CHECK(world.script_state == kept);

    // What a function gives the script of an NPC of that number, in the same world.
    const auto answer = [&](std::int32_t number, std::uint8_t function, std::int16_t argument) {
        Running reader(ScriptBuilder().then(SetFlag, {word(0), ScriptBuilder::call(function, {argument})}), 0,
                       number);
        reader.flags = world;
        reader.after(0.0F);
        return reader.script.state().flags[0];
    };
    constexpr std::uint8_t npc_bit = 0x24;
    constexpr std::uint8_t world_timer = 0x2B;
    constexpr std::uint8_t global_flag = 0x2C;
    CHECK(answer(26, npc_bit, 3) == 1);
    CHECK(answer(26, npc_bit, 5) == 0);
    // Only the low five bits of the number count.
    CHECK(answer(26, npc_bit, 35) == 1);
    CHECK(answer(27, npc_bit, 3) == 0);
    CHECK(answer(27, global_flag, 255) == -7);
    CHECK(answer(27, global_flag, 254) == 0);
    CHECK(answer(27, global_flag, 256) == 0);
    CHECK(answer(27, global_flag, -1) == 0);
    // A timer is read in milliseconds, and one that never started or has run out is 0.
    CHECK(answer(27, world_timer, 31) == 30000);
    CHECK(answer(27, world_timer, 30) == 0);
    CHECK(answer(27, world_timer, 32) == 0);
    world.pass_time(12.5F);
    CHECK(answer(27, world_timer, 31) == 17500);
    world.pass_time(20.0F);
    CHECK(answer(27, world_timer, 31) == 0);
}

TEST_CASE("an NPC forgets one of its bits every ten seconds, but never the last of them") {
    Running running(ScriptBuilder().then(End), 0, 26);
    auto& bits = running.flags.script_state.npc_bits;
    bits[26] = bits[27] = 0xFFFFFFFF;
    running.after(10.0F);
    CHECK(bits[26] == 0xFFFFFFFF);
    running.after(0.5F);
    CHECK(std::popcount(bits[26]) == 31);
    for (int i = 0; i < 1000; ++i) {
        running.after(10.5F);
    }
    CHECK(bits[26] == 0x80000000);
    CHECK(bits[27] == 0xFFFFFFFF);
}

TEST_CASE("an NPC's script draws an order of digits, and counts the digits of an answer that are out of their place") {
    constexpr std::uint8_t shuffled_digits = 0x35;
    constexpr std::uint8_t digit_at_place = 0x36;
    constexpr std::uint8_t differing_digits = 0x37;
    constexpr std::uint8_t digit_of_player_flag = 0x38;
    // What a function gives while the player flags 0 and 1 have these values.
    const auto answer = [](std::array<std::int32_t, 2> player_flags, std::uint8_t function,
                           std::vector<std::int16_t> arguments) {
        Running running(ScriptBuilder()
                            .then(SetPlayerFlag, {0, player_flags[0]})
                            .then(SetPlayerFlag, {1, player_flags[1]})
                            .then(SetPlayerFlag, {word(7), ScriptBuilder::call(function, std::move(arguments))}));
        running.after(0.0F);
        return running.script.state().player_flags[7];
    };
    auto drawn = std::to_string(answer({}, shuffled_digits, {5}));
    std::ranges::sort(drawn);
    CHECK(drawn == "12345");
    CHECK(answer({}, shuffled_digits, {0}) == 0);
    // The digit of an answer, moved up by as many places as player flag 0 says.
    CHECK(answer({0}, digit_at_place, {0, 4}) == 4);
    CHECK(answer({2}, digit_at_place, {0, 4}) == 400);
    // The second and the fourth digit differ.
    CHECK(answer({31425, 35415}, differing_digits, {0, 1}) == 2);
    CHECK(answer({31425, 31425}, differing_digits, {0, 1}) == 0);
    CHECK(answer({0, 31425}, differing_digits, {0, 1}) == 0);
    // From the right, counted from 1.
    CHECK(answer({31425}, digit_of_player_flag, {0, 1}) == 5);
    CHECK(answer({31425}, digit_of_player_flag, {0, 4}) == 1);
    CHECK(answer({31425}, digit_of_player_flag, {0, 6}) == 0);
}

RELEASE_TEST_CASE("game data: the riddle of script 84 takes an attribute point for each answer out of its place, and "
                  "gives its item for the right order") {
    constexpr std::int32_t riddler = 84;
    constexpr std::int32_t prize = 313;
    for (const auto& root : install_dirs<Release>()) {
        const auto pak = formats::NpcPak::parse(formats::read_file(root / "NPCDATA.PAK"));
        ScriptBuilder script;
        script.code = formats::disassemble_npc_script(pak.bytecode(riddler));
        Running running(script, 0, riddler, {pak.messages(riddler), pak.keywords(riddler)});
        // The flag that wakes him.
        running.flags.set(48, 9, 1);
        running.sheet.attributes = {10, 10, 10, 10, 10, 10};
        running.player = NpcScript::Player{1000.0F, true, true, &running.sheet};
        const auto read_on = [&] {
            for (int i = 0; i < 32 && running.script.needs_reading() && running.script.replies().empty(); ++i) {
                running.script.read_on();
                running.after(0.0F);
            }
        };
        const auto reply = [&](std::size_t number) {
            running.script.answer(number);
            running.after(0.0F);
            read_on();
        };
        const auto order = [&] { return running.script.state().player_flags[4]; };
        // The reply to each of the five questions that is right, but for two that are swapped.
        const auto answer = [&](bool swaps_two) {
            std::array<std::size_t, 5> replies{};
            auto digits = order();
            for (auto& each : replies) {
                each = static_cast<std::size_t>(digits % 10 - 1);
                digits /= 10;
            }
            if (swaps_two) {
                std::swap(replies[1], replies[3]);
            }
            for (const auto each : replies) {
                REQUIRE(running.script.replies().size() == 5);
                reply(each);
            }
        };
        const auto attribute_points = [&] {
            return std::accumulate(running.sheet.attributes.begin(), running.sheet.attributes.end(), 0);
        };

        // He answers once the flag has brought him out, which his own flag 5 tells.
        for (int i = 0; i < 8 && running.script.state().flags[5] == 0; ++i) {
            running.after(0.6F);
        }
        REQUIRE(running.script.state().flags[5] == 1);
        REQUIRE(running.script.speak(*running.player));
        running.after(0.0F);
        read_on();
        const auto topics = running.script.topics(running.sheet);
        REQUIRE(!topics.empty());
        REQUIRE(topics.front().kind == Topic::Kind::Offered);
        running.script.ask(topics.front().text);
        running.after(0.0F);
        read_on();
        // Whether to pay the price, and whether to accept the bargain.
        reply(0);
        reply(0);
        const auto drawn = order();
        CHECK(drawn >= 12345);
        CHECK(drawn <= 54321);

        answer(true);
        CHECK(attribute_points() == 58);
        CHECK(!running.sheet.carries(prize));
        // The order stays for the next try.
        CHECK(order() == drawn);
        answer(false);
        CHECK(attribute_points() == 58);
        CHECK(running.sheet.carries(prize));
    }
}

RELEASE_TEST_CASE("game data: the keeper of the Hall of Weapons starts a member of the guild on the Knight, and gives "
                  "the class once its quest is done") {
    constexpr std::int32_t keeper = 64;
    constexpr std::size_t member_quest = 22;
    constexpr std::size_t knight_quest = 24;
    const bool steam = std::string_view(Release::variable) == SteamEdition::variable;
    const auto character_rules = test_character_rules(steam);
    for (const auto& root : install_dirs<Release>()) {
        const auto pak = formats::NpcPak::parse(formats::read_file(root / "NPCDATA.PAK"));
        ScriptBuilder script;
        script.code = formats::disassemble_npc_script(pak.bytecode(keeper));
        Running running(script, 0, keeper, {pak.messages(keeper), pak.keywords(keeper)});
        running.script.set_growth_rules(rules::Growth(steam, character_rules));
        auto& sheet = running.sheet;
        sheet.classes = {1, 0, 0, 0, 0};
        sheet.quests[member_quest] = 1;
        // Steam asks for level 10, the Collector's Edition for what the class asks for: here the invented class 5.
        sheet.level = 10;
        sheet.attributes = {20, 5, 25, 0, 15, 45};
        sheet.skills = {{1, 3}, {2, 5}, {4, 7}, {5, 2}};
        running.player = NpcScript::Player{1000.0F, true, true, &sheet};
        const auto read_on = [&] {
            for (int i = 0; i < 32 && running.script.needs_reading() && running.script.replies().empty(); ++i) {
                running.script.read_on();
                running.after(0.0F);
            }
        };
        const auto speak = [&] {
            REQUIRE(running.script.speak(*running.player));
            running.after(0.0F);
            read_on();
        };
        const auto offers_knight = [&] {
            return std::ranges::any_of(running.script.topics(sheet), [](const Topic& topic) {
                return topic.kind == Topic::Kind::Offered && formats::same_ignoring_case(topic.text, "KNIGHT CLASS");
            });
        };

        running.after(0.0F);
        speak();
        REQUIRE(offers_knight());
        running.script.ask("KNIGHT CLASS");
        running.after(0.0F);
        read_on();
        // Whether to go on the quest.
        REQUIRE(running.script.replies().size() == 2);
        running.script.answer(0);
        running.after(0.0F);
        read_on();
        CHECK(sheet.classes[2] == -5);
        CHECK(sheet.quests[knight_quest] == 1);

        // The death of the knight's foe settles the quest.
        sheet.quests[knight_quest] = 2;
        speak();
        CHECK(!offers_knight());
        CHECK(sheet.classes[2] == 5);
        CHECK(sheet.quests[knight_quest] == 3);
    }
}

TEST_CASE("an NPC's script notes once what the interpreter does not know, but not what does nothing in the game") {
    constexpr std::uint8_t no_instruction = 0x7F;
    constexpr std::uint8_t no_function = 0x3F;
    ScriptBuilder builder;
    for (int i = 0; i < 2; ++i) {
        builder.then(no_instruction).then(SetFlag, {word(0), ScriptBuilder::call(no_function)});
    }
    // Training, the jail, a mark on the map, and whether the NPC trades.
    builder.then(0x55, {1002, 100, 10}).then(0x57).then(0x58).then(0x5F, {1}).then(0x67, {40, 3}).then(0x3A, {1});
    Running running(builder.then(SetMode, {-1}));
    CHECK(running.mode_after(0.0F) == -1);
    CHECK(running.script.take_unknown_keywords() == std::vector<std::string>{"instruction 127", "function 63"});
    CHECK(running.script.take_unknown_keywords().empty());
}

// The list of what is left to build of the interpreter: take a keyword out of it with the case that knows it.
RELEASE_TEST_CASE("game data: the scripts of the NPCs use these instructions and functions that the interpreter does "
                  "not know") {
    for (const auto& root : install_dirs<Release>()) {
        // For each keyword, the number of scripts that use it.
        std::map<std::string, std::size_t> expected{{"actitem", 17}, {"inventory", 17}, {"tradepc", 17}};
        const auto scripts = formats::NpcPak::parse(formats::read_file(root / "NPCDATA.PAK"));
        std::map<std::string, std::size_t> unknown;
        for (std::size_t number = 1; number <= scripts.script_capacity(); ++number) {
            std::set<std::string> unknown_here;
            // Runs one instruction by itself, whatever the script does around it.
            const auto run = [&](formats::NpcInstruction instruction) {
                ScriptBuilder alone;
                alone.code.push_back(std::move(instruction));
                Running running(alone, 0, static_cast<std::int32_t>(number));
                running.after(0.0F);
                std::ranges::move(running.script.take_unknown_keywords(),
                                  std::inserter(unknown_here, unknown_here.end()));
            };
            std::set<std::uint8_t> opcodes;
            std::set<std::uint8_t> functions;
            for (const auto& instruction : formats::disassemble_npc_script(scripts.bytecode(number))) {
                if (opcodes.insert(instruction.opcode).second) {
                    run(instruction);
                }
                for (const auto& operand : instruction.operands) {
                    if (operand.kind == formats::NpcOperand::Kind::Call && functions.insert(operand.function).second) {
                        run({0, 0, SetFlag, {word(0), operand}});
                    }
                }
            }
            for (const auto& name : unknown_here) {
                ++unknown[name];
            }
        }
        const auto listed = [](const std::map<std::string, std::size_t>& uses) {
            std::string text;
            for (const auto& [name, count] : uses) {
                text += name + ' ' + std::to_string(count) + '\n';
            }
            return text;
        };
        CHECK(listed(unknown) == listed(expected));
    }
}
