#include "script_builder.h"

#include "engine/simulation/character_script.h"

#include <doctest/doctest.h>

#include <array>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <vector>

using namespace odl;
using simulation::Behaviour;
using simulation::CharacterScript;
using Destination = CharacterScript::Destination;

namespace {

enum Opcode : std::uint8_t {
    End = formats::npc_opcode_end,
    Message = 0x08,
    SetFlag = 0x0B,
    GiveItem = 0x0C,
    TakeItem = 0x0D,
    Attack = 0x14,
    HandleEvent = 0x18,
    SetMemberBit = 0x1A,
    SetWorldFlag = 0x1B,
    AskedAbout = 0x20,
    DropWaits = 0x24,
    Ignore = 0x27,
    HoldTopics = 0x28,
    BePassive = 0x29,
    FightFoe = 0x2B,
    FindTarget = 0x2C,
    TakeBackMessages = 0x33,
    SetMemberBitWithOthers = 0x35,
    SetQuest = 0x37,
    SetGreetingRange = 0x3D,
    SetGoodbyeRange = 0x3E,
    Goodbye = 0x3F,
    SetBitOfParty = 0x40,
    Talk = 0x48,
    Blurb = 0x4D,
    StartMessage = 0x4E,
    AddToMessage = 0x4F,
    OutMessage = 0x50,
    OfferTopic = 0x51,
    OfferNoTopics = 0x53,
    Greet = 0x5B,
    TeachTopic = 0x5C,
    Flee = 0x5D,
    ShowQuest = 0x66,
    Fade = 0x6F,
    SetMemberFlag = 0x73,
    AddToMemberFlag = 0x74,
    SubtractFromMemberFlag = 0x75,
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
};

struct Running {
    CharacterScript script;
    float from_destination = 1e9F;
    std::minstd_rand random;
    Behaviour behaviour;
    simulation::WorldFlags flags;
    std::optional<CharacterScript::Member> member;
    data::Character sheet;

    explicit Running(const ScriptBuilder& builder, std::int32_t instance = 0, std::int32_t number = 0,
                     CharacterScript::Texts texts = {})
        : script(builder.code, instance, number, std::move(texts)) {}

    // Brings a member with a sheet near enough to be heard, but too far to be greeted.
    void meet() { member = CharacterScript::Member{5000.0F, true, false, &sheet}; }

    const CharacterScript::Orders& after(float seconds) {
        script.update(seconds, {behaviour, flags, random,
                                [&](float range) { return from_destination <= range; }, member});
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

TEST_CASE("a character's script runs up to a delay, and goes on when that is over") {
    Running running(
        ScriptBuilder().then(SetMode, {-1}).then(Delay, {500}).then(SetMode, {8}).then(End).then(SetMode, {9}));
    CHECK(running.behaviour.mode == Behaviour::goes_about);
    CHECK(running.mode_after(0.0F) == -1);
    CHECK(running.mode_after(0.4F) == -1);
    CHECK(running.mode_after(0.2F) == 8);
    CHECK(running.mode_after(100.0F) == 8);
}

TEST_CASE("a character's script waits for a player where it talks to one") {
    for (const std::uint8_t talk : std::array<std::uint8_t, 4>{0x08, 0x09, 0x50, 0x61}) {
        CAPTURE(talk);
        Running running(ScriptBuilder().then(talk, {0}).then(SetMode, {-1}));
        CHECK(running.mode_after(0.0F) == Behaviour::goes_about);
        CHECK(running.mode_after(100.0F) == Behaviour::goes_about);
    }
    // A line said to nobody does not block the script, which goes on a moment later.
    Running aside(ScriptBuilder().then(0x4D, {0}).then(SetMode, {-1}));
    CHECK(aside.mode_after(0.0F) == Behaviour::goes_about);
    CHECK(aside.mode_after(0.1F) == -1);
}

TEST_CASE("a character's script counts and compares, and jumps by it") {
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

TEST_CASE("a character's script jumps to the case of a value, or else to the first target") {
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

TEST_CASE("a character's script asks about itself, and finds nobody near") {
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
    // The party counts as farther away than any distance that the script can ask about.
    ScriptBuilder far;
    far.when(ScriptBuilder::call(0x2F), 3, std::numeric_limits<std::int16_t>::max()).go_to(3).then(PlayAction, {5});
    Running running(far);
    running.after(0.0F);
    CHECK(running.script.take_action() == 5);
}

TEST_CASE("a character's script draws every number below the one it gives") {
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

TEST_CASE("a character's script gives it a destination, and takes it back") {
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

TEST_CASE("a character's script has it turn, run, do an action and go away") {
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
    lost.script = CharacterScript({{0, 3, 0x07, {{formats::NpcOperand::Kind::Target, 7, 0, {}}}},
                                   {10, 3, 0x26, {{formats::NpcOperand::Kind::Word, -1, 0, {}}}}}, 0);
    CHECK(lost.mode_after(0.0F) == Behaviour::goes_about);
    CHECK(lost.mode_after(1.0F) == Behaviour::goes_about);

    CHECK(Running(ScriptBuilder()).mode_after(0.0F) == Behaviour::goes_about);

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
constexpr CharacterScript::Member near{1000.0F, true, true};
constexpr CharacterScript::Member far_away{50000.0F, true, false};

// Does action 1 and waits; does action 2 when the member is gone, and lets them go; does 3 once nobody is left.
ScriptBuilder that_greets() {
    ScriptBuilder script;
    script.then(HandleEvent, {1, 60}).then(HandleEvent, {11, 90}).then(PlayAction, {1}).then(Delay, {30000});
    script.then(PlayAction, {4}).then(End);
    script.then(PlayAction, {2}).then(Goodbye).then(End);
    script.then(PlayAction, {3}).then(End);
    return script;
}

} // namespace

TEST_CASE("a character's script starts over for a member of the party who comes near, and minds that they go") {
    Running running(that_greets());
    CHECK(running.actions_in(3) == Actions{1});
    CHECK(!running.script.is_with_member());
    running.member = near;
    CHECK(running.actions_in(3).empty());
    CHECK(running.script.is_with_member());
    SUBCASE("once the wait before theirs is over") {
        CHECK(running.actions_in(1, 30.0F) == Actions{4});
        CHECK(running.actions_in(2) == Actions{1});
    }
    SUBCASE("which drops that wait") {
        running.member = far_away;
        CHECK(running.actions_in(3) == Actions{2, 3});
        CHECK(!running.script.is_with_member());
        CHECK(running.actions_in(400).empty());
        running.member = near;
        CHECK(running.actions_in(3) == Actions{1});
    }
    SUBCASE("even when they are nowhere") {
        running.member.reset();
        CHECK(running.actions_in(3) == Actions{2, 3});
    }
}

TEST_CASE("whom a character's script greets depends on how near they are, and whether it sees them") {
    const auto greets = [](CharacterScript::Member member, std::int32_t number = 0, Behaviour behaviour = {},
                           const ScriptBuilder& script = that_greets()) {
        Running running(script, 0, number);
        running.behaviour = behaviour;
        running.member = member;
        running.after(0.0F);
        running.after(0.0F);
        return running.script.is_with_member();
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

TEST_CASE("a character's script lets go of a member beyond its range, and some never do") {
    const auto lets_go = [](float distance, std::int32_t number, const ScriptBuilder& script) {
        Running running(script, 0, number);
        running.member = near;
        running.after(0.0F);
        running.member->distance = distance;
        running.after(0.0F);
        return !running.script.is_with_member();
    };
    CHECK(lets_go(10241.0F, 0, {}));
    CHECK(!lets_go(10240.0F, 0, {}));
    CHECK(lets_go(3001.0F, 0, ScriptBuilder().then(SetGoodbyeRange, {3000})));
    for (const auto number : {7, 9, 52, 101, 103}) {
        CHECK(!lets_go(10241.0F, number, {}));
    }
}

TEST_CASE("a character's script drops its waits when told to") {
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
    running.member = near;
    running.after(0.05F);
    CHECK(running.script.is_with_member());
    CHECK(running.actions_in(5) == Actions{2});
    dropping.code[2].operands[0].value = 3;
    Running of_another(dropping);
    of_another.after(0.0F);
    of_another.script.take_action();
    of_another.member = near;
    of_another.after(0.05F);
    CHECK(of_another.actions_in(5) == Actions{2, 1, 2});
}

TEST_CASE("a character's script reads and sets what has happened in the world") {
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

TEST_CASE("a character's script does not wake one that is dormant by its mode alone") {
    for (const auto mode : {Behaviour::dormant, Behaviour::waking}) {
        CAPTURE(mode);
        Running running(ScriptBuilder().then(SetMode, {-1}).then(Delay, {100}).then(SetMode, {0}));
        running.behaviour.mode = mode;
        CHECK(running.mode_after(0.0F) == mode);
        CHECK(running.behaviour.stays_awake_in_place);
        CHECK(running.mode_after(0.2F) == mode);
        CHECK(!running.behaviour.stays_awake_in_place);
    }
    // An awake creature whose mode changes stands up from what it does (action 0).
    Running awake(ScriptBuilder().then(SetMode, {0}).then(Delay, {100}).then(SetMode, {-1}));
    awake.after(0.0F);
    CHECK(awake.script.take_action() == std::nullopt);
    awake.after(0.2F);
    CHECK(awake.script.take_action() == 0);
}

TEST_CASE("a character's script sets it on the member of the party, and calls it off") {
    const auto after = [](const ScriptBuilder& script, std::optional<CharacterScript::Member> member,
                          Behaviour behaviour = {}) {
        Running running(ScriptBuilder().then(End));
        running.script = CharacterScript(script.code, 0, 0);
        running.behaviour = behaviour;
        running.member = member;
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

    // `FindTarget` finds a member within that many cells, seen or not.
    CHECK(after(ScriptBuilder().then(FindTarget, {0, 5}), CharacterScript::Member{5119.0F}).has_target);
    CHECK(!after(ScriptBuilder().then(FindTarget, {0, 5}), CharacterScript::Member{5120.0F}).has_target);
    // Nobody so near leaves it the target that it had.
    CHECK(after(ScriptBuilder().then(FindTarget, {0, 5}), CharacterScript::Member{5120.0F}, fighting).has_target);
    CHECK(!after(ScriptBuilder().then(FindTarget, {12, 5}), near).has_target);
    // With -2, it targets whoever is noticed.
    const auto noticing = after(ScriptBuilder().then(FindTarget, {-2, 0}), near, ignoring);
    CHECK(noticing.has_target);
    CHECK(noticing.provoked);
    CHECK(!noticing.ignores);
    CHECK(!after(ScriptBuilder().then(FindTarget, {-2, 0}), far_away).has_target);
    CHECK(after(ScriptBuilder().then(FindTarget, {-2, 0}), far_away, fighting).has_target);
}

TEST_CASE("a character's script asks about the member of the party") {
    const auto answers = [](std::uint8_t function, std::vector<std::int16_t> arguments, std::int32_t expected,
                            Behaviour behaviour = {}, const ScriptBuilder& before = {}) {
        auto builder = before;
        const auto start = static_cast<std::int32_t>(builder.code.size());
        builder.when(ScriptBuilder::call(function, std::move(arguments)), 0, expected).go_to(start + 3);
        builder.then(PlayAction, {5});
        Running running(builder);
        running.behaviour = behaviour;
        running.member = CharacterScript::Member{5200.0F, true, true, &running.sheet};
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
    CHECK(answers(0x09, {3}, 1, {}, ScriptBuilder().then(SetMemberBit, {3, 1})));
    CHECK(answers(0x09, {3}, 1, {}, ScriptBuilder().then(SetBitOfParty, {3, 1})));
    CHECK(answers(0x09, {3}, 0, {}, ScriptBuilder().then(SetBit, {3, 1})));
    CHECK(answers(0x31, {2}, 4, {}, ScriptBuilder().then(SetMemberFlag, {2, 3}).then(AddToMemberFlag, {2, 1})));
    CHECK(answers(0x31, {2}, 2, {},
                  ScriptBuilder().then(SetMemberFlag, {2, 3}).then(SubtractFromMemberFlag, {2, 1})));
}

TEST_CASE("a character hears a member who speaks to it in its reach and sight, unless it does not listen") {
    const auto hears = [](CharacterScript::Member member, std::int32_t number = 0, const ScriptBuilder& before = {}) {
        auto script = before;
        const auto handler = static_cast<std::int32_t>(10 * script.code.size() + 30);
        script.then(HandleEvent, {12, handler}).then(Delay, {30000}).then(End).then(PlayAction, {5}).then(End);
        Running running(script, 0, number);
        // Too far away to be greeted, but not gone.
        running.member = CharacterScript::Member{5000.0F, true, false};
        CHECK(running.actions_in(2).empty());
        const bool heard = running.script.speak(member);
        CHECK(running.actions_in(3) == (heard ? Actions{5} : Actions{}));
        CHECK(running.script.is_with_member() == heard);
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

    // A script with nothing to say accepts `speak` but does not stay with the member.
    Running silent(ScriptBuilder().then(End));
    silent.after(0.0F);
    CHECK(silent.script.speak(near));
    silent.after(0.0F);
    CHECK(!silent.script.is_with_member());
}

TEST_CASE("a passive character minds nobody any more once it has said goodbye") {
    for (const bool provoked : {false, true}) {
        CAPTURE(provoked);
        Running running(ScriptBuilder().then(Greet).then(FightFoe).then(Goodbye).then(End));
        running.behaviour.provoked = provoked;
        running.member = far_away;
        running.after(0.0F);
        CHECK(running.behaviour.has_target == provoked);
        CHECK(!running.script.is_with_member());
    }
}

namespace {

using Line = CharacterScript::Line;
using Topic = CharacterScript::Topic;
using Lines = std::vector<Line>;
using Topics = std::vector<Topic>;

ScriptBuilder::Operand message(std::int32_t number) { return {ScriptBuilder::Operand::Kind::Message, number, 0, {}}; }
ScriptBuilder::Operand keyword(std::int32_t number) { return {ScriptBuilder::Operand::Kind::Keyword, number, 0, {}}; }
ScriptBuilder::Operand word(std::int32_t number) { return {ScriptBuilder::Operand::Kind::Word, number, 0, {}}; }

} // namespace

TEST_CASE("a character's script says a message, and goes on once the member has read it") {
    const CharacterScript::Texts texts{{"I carry a ~Letter~ for ~Fargrove~, and no ~more", "a", "~b~", "c"}, {}};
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
    CHECK(running.mode_after(0.0F) == Behaviour::goes_about);
    CHECK(running.script.waits_to_be_read());
    CHECK(running.script.take_lines() == Lines{{"I carry a Letter for Fargrove, and no more", false}});
    CHECK(running.script.take_lines().empty());
    CHECK(running.mode_after(100.0F) == Behaviour::goes_about);
    const auto& known = running.sheet.acquaintances[37].topics;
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
    CHECK(running.script.take_lines() == Lines{{"", false}});
    CHECK(running.script.waits_to_be_read());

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
    REQUIRE(taken.script.waits_to_be_read());
    REQUIRE(taken.script.speak({1000.0F, true, false}));
    taken.after(0.0F);
    CHECK(!taken.script.waits_to_be_read());
    taken.script.read_on();
    CHECK(taken.mode_after(0.0F) == Behaviour::goes_about);

    // Having read on before there was anything to read does not count.
    Running hasty(ScriptBuilder().then(Message, {message(0)}).then(SetMode, {-1}), 0, 37, texts);
    hasty.meet();
    hasty.script.read_on();
    CHECK(hasty.mode_after(0.0F) == Behaviour::goes_about);
    CHECK(hasty.mode_after(0.0F) == Behaviour::goes_about);
}

TEST_CASE("what a character says over its head it goes on from by itself") {
    Running running(ScriptBuilder().then(Blurb, {message(0)}).then(SetMode, {-1}), 0, 87,
                    {{"Closed, by order of ~Lord Davenmor~!"}, {}});
    running.meet();
    CHECK(running.mode_after(0.0F) == Behaviour::goes_about);
    CHECK(!running.script.waits_to_be_read());
    CHECK(running.script.take_lines() == Lines{{"Closed, by order of Lord Davenmor!", true}});
    CHECK(running.sheet.acquaintances[87].topics.front().word == "Lord Davenmor");
    CHECK(running.mode_after(0.1F) == -1);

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
    CHECK(kept.back() == Line{"b", true});
}

TEST_CASE("a character's script is told of each blow of the member's, and can have none strike it") {
    ScriptBuilder script;
    script.then(HandleEvent, {0, 40}).then(SetBit, {2, 1}).then(Delay, {30000}).then(End);
    script.then(BePassive).then(Blurb, {message(0)}).then(End);
    Running running(script, 0, 0, {{"I mean you no harm!"}, {}});
    // Too far away to be greeted.
    running.member = CharacterScript::Member{5000.0F, true, false};
    CHECK(running.script.can_be_struck());
    running.after(0.0F);
    CHECK(!running.script.can_be_struck());
    CHECK(!running.script.is_with_member());
    for (int blow = 0; blow < 2; ++blow) {
        running.behaviour.has_target = true;
        running.script.be_attacked();
        running.after(0.0F);
        CHECK(running.script.take_lines() == Lines{{"I mean you no harm!", true}});
        CHECK(!running.behaviour.has_target);
        CHECK(running.script.is_with_member());
        running.after(0.1F);
        CHECK(running.script.take_lines().empty());
    }

    // A script without a handler ignores the attack.
    Running silent(ScriptBuilder().then(Delay, {30000}));
    silent.member = running.member;
    silent.script.be_attacked();
    silent.after(0.0F);
    CHECK(silent.script.can_be_struck());
    CHECK(!silent.script.is_with_member());
}

TEST_CASE("a member asks a character about what it has spoken of, and ends the conversation") {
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
                     {"Letter", "FARGROVE"}});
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
    CHECK(running.script.waits_to_be_read());
    CHECK(running.script.topics(running.sheet).empty());
    running.script.read_on();
    running.after(0.0F);
    CHECK(!running.script.waits_to_be_read());
    // Topics: first what the script offers itself, then the member's words that it has an answer for, in alphabetical
    // order.
    CHECK(running.script.topics(running.sheet) == Topics{{"Rumours", false}, {"FARGROVE", false}, {"Letter", false}});

    running.script.ask("fargrove");
    running.after(0.0F);
    CHECK(running.script.take_lines().back() == Line{"A town.", false});
    CHECK(running.script.topics(running.sheet) == Topics{{"Rumours", false}, {"Letter", false}, {"FARGROVE", true}});
    // Asking counts as having read what was said.
    running.script.ask("LETTER");
    running.after(0.0F);
    CHECK(!running.script.waits_to_be_read());
    CHECK(running.sheet.carries(120));
    running.script.ask("Rumours");
    running.after(0.0F);
    CHECK(running.script.talks());
    CHECK(running.behaviour.mode == Behaviour::goes_about);

    running.script.leave();
    running.after(0.0F);
    CHECK(running.behaviour.mode == 7);
    CHECK(!running.script.talks());
    CHECK(!running.script.is_with_member());
    CHECK(running.script.topics(running.sheet).empty());
    // Another member has yet to hear of anything.
    data::Character stranger;
    REQUIRE(running.script.speak({1000.0F, true, false}));
    running.after(0.0F);
    running.script.read_on();
    running.after(0.0F);
    CHECK(running.script.topics(stranger) == Topics{{"Rumours", false}});
}

TEST_CASE("a character's script teaches a member topics for other characters too") {
    Running running(ScriptBuilder().then(TeachTopic, {word(-1), word(-2), message(0)}).then(
                        TeachTopic, {word(-1), word(52), message(1)}),
                    0, 37, {{"Seers", "Ellowyn"}, {}});
    running.meet();
    running.after(0.0F);
    CHECK(running.sheet.acquaintances[37].topics.front().word == "Seers");
    CHECK(running.sheet.acquaintances[52].topics.front().word == "Ellowyn");
}

TEST_CASE("a character's script gives and takes items and sets quests, and asks about them") {
    const auto answers = [](std::uint8_t function, std::vector<std::int16_t> arguments, std::int32_t expected,
                            const ScriptBuilder& before = {}, bool with_a_sheet = true) {
        auto builder = before;
        const auto start = static_cast<std::int32_t>(builder.code.size());
        builder.when(ScriptBuilder::call(function, std::move(arguments)), 0, expected).go_to(start + 3);
        builder.then(PlayAction, {5});
        Running running(builder, 0, 37);
        running.sheet.race = 3;
        running.sheet.woman = true;
        running.sheet.classes = {2, 9, 0, 0, 0};
        running.member = CharacterScript::Member{5000.0F, true, false, with_a_sheet ? &running.sheet : nullptr};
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

    // Member bits that a script keeps for itself, and for another character.
    CHECK(answers(0x09, {3}, 1, ScriptBuilder().then(SetMemberBitWithOthers, {-2, 3, 1})));
    CHECK(answers(0x20, {-2, 3}, 1, ScriptBuilder().then(SetMemberBit, {3, 1})));
    CHECK(answers(0x20, {52, 3}, 1, ScriptBuilder().then(SetMemberBitWithOthers, {52, 3, 1})));
    CHECK(answers(0x09, {3}, 0, ScriptBuilder().then(SetMemberBitWithOthers, {52, 3, 1})));
    CHECK(answers(0x09, {3}, 0, ScriptBuilder().then(SetMemberBit, {3, 1}).then(SetMemberBit, {3, 0})));
    CHECK(answers(0x09, {3}, 0, ScriptBuilder().then(SetMemberBit, {3, 1}), false));

    CHECK(answers(0x02, {-1}, 1));
    CHECK(answers(0x03, {-1}, 3));
    CHECK(answers(0x04, {1}, 9));
    CHECK(answers(0x03, {-1}, 0, {}, false));
}

TEST_CASE("a character's script shows the member a quest, and what it keeps of them is in their sheet") {
    Running running(ScriptBuilder().then(ShowQuest, {83}).then(SetMemberBit, {1, 1}).then(GiveItem, {120}), 0, 37);
    running.meet();
    running.after(0.0F);
    CHECK(running.script.take_shown_quest() == 83);
    CHECK(!running.script.take_shown_quest());
    CHECK(running.sheet.acquaintances[37].flags == 2);
    CHECK(running.sheet.carried == std::vector<data::Character::Carried>{{120, 1, false}});
}

TEST_CASE("a character's script has it fade until it is unseen, and come back") {
    Running running(ScriptBuilder().then(Fade, {0}).then(Delay, {1000}).then(Fade, {1}));
    CHECK(!running.script.orders().unseen);
    CHECK(running.after(0.0F).unseen);
    CHECK(!running.after(1.0F).unseen);
}
