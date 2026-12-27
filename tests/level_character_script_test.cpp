#include "script_builder.h"

#include "engine/level/character_script.h"

#include <doctest/doctest.h>

#include <array>
#include <limits>
#include <optional>
#include <random>
#include <set>

using namespace odl;
using level::CharacterScript;
using Destination = CharacterScript::Destination;

namespace {

enum Opcode : std::uint8_t {
    End = formats::npc_opcode_end,
    SetFlag = 0x0B,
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

    explicit Running(const ScriptBuilder& builder, std::int32_t instance = 0) : script(builder.code, instance) {}

    const CharacterScript::Orders& after(float seconds) {
        script.update(seconds, [&](float range) { return from_destination <= range; }, random);
        return script.orders();
    }
};

// What `flag(0)` is after a script: the mode that it sets in the end.
std::int32_t mode_by(ScriptBuilder builder) {
    const auto set = static_cast<std::int32_t>(builder.code.size());
    for (std::int32_t value = -3; value <= 3; ++value) {
        builder.when(ScriptBuilder::call(0x00, {0}), 0, value).go_to(set + 4 * (value + 3) + 4);
        builder.then(SetMode, {value}).then(End);
    }
    return Running(builder).after(0.0F).mode;
}

} // namespace

TEST_CASE("a character's script runs up to a delay, and goes on when that is over") {
    Running running(
        ScriptBuilder().then(SetMode, {-1}).then(Delay, {500}).then(SetMode, {8}).then(End).then(SetMode, {9}));
    CHECK(running.script.orders().mode == CharacterScript::goes_about);
    CHECK(running.after(0.0F).mode == -1);
    CHECK(running.after(0.4F).mode == -1);
    CHECK(running.after(0.2F).mode == 8);
    CHECK(running.after(100.0F).mode == 8);
}

TEST_CASE("a character's script waits for a player where it talks to one") {
    for (const std::uint8_t talk : std::array<std::uint8_t, 4>{0x08, 0x09, 0x50, 0x61}) {
        CAPTURE(talk);
        Running running(ScriptBuilder().then(talk, {0}).then(SetMode, {-1}));
        CHECK(running.after(0.0F).mode == CharacterScript::goes_about);
        CHECK(running.after(100.0F).mode == CharacterScript::goes_about);
    }
    // What it says to nobody it says and goes on with, a moment later.
    Running aside(ScriptBuilder().then(0x4D, {0}).then(SetMode, {-1}));
    CHECK(aside.after(0.0F).mode == CharacterScript::goes_about);
    CHECK(aside.after(0.1F).mode == -1);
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
    // The mode that it is given when what it asks for is what is expected.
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
    // The party is far, however far the script looks.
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
        drawn.insert(running.after(0.1F).mode);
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
    // No instruction starts there.
    Running lost(ScriptBuilder().go_to(1).then(SetMode, {-1}));
    lost.script = CharacterScript({{0, 3, 0x07, {{formats::NpcOperand::Kind::Target, 7, 0, {}}}},
                                   {10, 3, 0x26, {{formats::NpcOperand::Kind::Word, -1, 0, {}}}}}, 0);
    CHECK(lost.after(0.0F).mode == CharacterScript::goes_about);
    CHECK(lost.after(1.0F).mode == CharacterScript::goes_about);

    CHECK(Running(ScriptBuilder()).after(0.0F).mode == CharacterScript::goes_about);

    // Never waits.
    Running endless(ScriptBuilder().then(AddToFlag, {0, std::numeric_limits<std::int32_t>::max()}).go_to(0));
    for (int i = 0; i < 10; ++i) {
        endless.after(1.0F);
    }
    // Flags past the last.
    CHECK(Running(ScriptBuilder().then(SetFlag, {-1, 1}).then(SetFlag, {4000, 1}).then(SetBit, {99, 1})
                      .then(SetTimer, {-7, 1}).then(SetMode, {-1})).after(0.0F).mode == -1);
}
