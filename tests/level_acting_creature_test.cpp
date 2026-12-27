#include "script_builder.h"
#include "walled_level.h"

#include "engine/level/acting_creature.h"
#include "engine/level/creature_animation.h"
#include "engine/level/floor.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <utility>
#include <vector>

using namespace odl;
using formats::MonsterRecord;
using formats::Vec3;
namespace action = level::creature_action;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float frame = 1.0F / 30.0F;
constexpr std::int32_t this_level = 2;

constexpr std::uint8_t delay = 0x21;
constexpr std::uint8_t go_to_waypoint = 0x25;
constexpr std::uint8_t set_mode = 0x26;
constexpr std::uint8_t go_to_position = 0x6E;

level::Creature creature_at(float x, float z) {
    level::Creature creature;
    creature.position = {x * units, level::rest_before_a_plane * units, z * units};
    return creature;
}

MonsterRecord kind_of(std::uint32_t speed, std::uint32_t flags = 0) {
    MonsterRecord kind;
    kind.speed = speed;
    kind.flags = flags;
    return kind;
}

struct Living {
    formats::LevelBsp bsp;
    level::Paths paths;
    level::ActingCreature creature;
    std::minstd_rand random;
    // The time of each action that it has started, and the action.
    std::vector<std::pair<float, std::size_t>> actions;
    float now = 0.0F;

    Living(const level::Creature& made, const MonsterRecord& kind, std::optional<ScriptBuilder> script = std::nullopt,
           const formats::LevelNavigation& waypoints = round_the_wall(), formats::LevelBsp level = walled_level())
        : bsp(std::move(level)), paths(bsp, waypoints),
          creature(made, kind, 300.0F,
                   script ? std::optional(level::CharacterScript(script->code, 0)) : std::nullopt) {}
    Living(const Living&) = delete;

    void live(float seconds) {
        for (const float until = now + seconds; now < until; now += frame) {
            creature.update(frame, paths, this_level, random);
            if (const auto started = creature.take_action()) {
                actions.emplace_back(now, *started);
            }
        }
    }
    float from(const Vec3& place) const {
        return std::hypot(creature.position().x - place.x, creature.position().z - place.z);
    }
    std::vector<std::size_t> started() const {
        std::vector<std::size_t> numbers;
        for (const auto& [time, number] : actions) {
            numbers.push_back(number);
        }
        return numbers;
    }
};

using Started = std::vector<std::size_t>;

} // namespace

TEST_CASE("a creature with nothing to do strolls from waypoint to waypoint without a rest") {
    Living living(creature_at(-200, 0), kind_of(64));
    std::set<std::size_t> passed;
    for (int second = 0; second < 120; ++second) {
        living.live(1.0F);
        for (std::size_t i = 0; i < 4; ++i) {
            if (living.from(living.paths.position(i)) < 1200.0F) {
                passed.insert(i);
            }
        }
    }
    CHECK(passed.size() == 4);
    CHECK(living.started() == Started{action::walk});

    // A slow one turns back before it is quite there.
    Living slow(creature_at(-200, 0), kind_of(16));
    float nearest_to_the_end = 1000 * units;
    while (slow.now < 60.0F) {
        slow.live(frame);
        nearest_to_the_end = std::min(nearest_to_the_end, slow.from(slow.paths.position(3)));
    }
    CHECK(nearest_to_the_end < 1024.0F);
    CHECK(nearest_to_the_end > 500.0F);
}

TEST_CASE("a creature stays where it is when it has no speed, or no way") {
    Living still(creature_at(-200, 0), kind_of(0));
    still.live(5.0F);
    CHECK(still.creature.position() == creature_at(-200, 0).position);
    CHECK(still.actions.empty());

    Living shut_in(creature_at(-200, 0), kind_of(64), std::nullopt, waypoints_at({{{-200, 64, 0}, {1}, 0x01},
                                                                                  {{-200, 64, 200}, {0}}}));
    shut_in.live(5.0F);
    CHECK(shut_in.creature.position() == creature_at(-200, 0).position);
    CHECK(shut_in.actions.empty());

    Living nowhere(creature_at(-200, 0), kind_of(64), std::nullopt, {});
    nowhere.live(5.0F);
    CHECK(nowhere.actions.empty());
}

TEST_CASE("a creature uses the waypoints of what it lives in") {
    for (const auto& [flags, moves] : {std::pair{0U, true}, {0x800U, false}, {0x2000U, true}, {0x2800U, true}}) {
        CAPTURE(flags);
        Living living(creature_at(-200, 0), kind_of(64, flags));
        living.live(5.0F);
        CHECK(living.actions.empty() != moves);
    }
    auto under_water = walled_level();
    under_water.leaves[1].contents = -3;
    for (const auto& [flags, moves] : {std::pair{0U, false}, {0x800U, true}, {0x2000U, true}, {0x2800U, true}}) {
        CAPTURE(flags);
        Living living(creature_at(-200, 0), kind_of(64, flags), std::nullopt, round_the_wall(), under_water);
        living.live(5.0F);
        CHECK(living.actions.empty() != moves);
    }
}

TEST_CASE("a character goes where its script sends it and stands there") {
    Living living(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 103}));
    living.live(60.0F);
    CHECK(living.from(living.paths.position(3)) <= level::Walk::arrival);
    CHECK(living.started() == Started{action::walk, action::stand});
    const auto there = living.creature.position();
    living.live(10.0F);
    CHECK(living.creature.position() == there);
}

TEST_CASE("a character turns back or stops at once when its script changes its mind") {
    ScriptBuilder script;
    script.then(set_mode, {-1}).then(go_to_waypoint, {this_level, 103}).then(delay, {2000});
    auto back = script;
    Living returning(creature_at(-200, 0), kind_of(64), back.then(go_to_waypoint, {this_level, 100}));
    returning.live(6.0F);
    CHECK(returning.from(returning.paths.position(0)) <= level::Walk::arrival);
    Living stopping(creature_at(-200, 0), kind_of(64), script.then(go_to_waypoint, {this_level, 0}));
    stopping.live(3.0F);
    CHECK(stopping.started() == Started{action::walk, action::stand});
    CHECK(stopping.actions.back().first < 2.5F);
}

TEST_CASE("a character goes round the waypoints by its radius") {
    Living living(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 103}));
    float nearest_to_the_corner = 1000 * units;
    while (living.now < 20.0F) {
        living.live(frame);
        nearest_to_the_corner = std::min(nearest_to_the_corner, living.from(living.paths.position(1)));
    }
    CHECK(nearest_to_the_corner > 700.0F);
}

TEST_CASE("a character does an action of its script once it stands") {
    ScriptBuilder script;
    script.then(go_to_waypoint, {this_level, 101}).then(delay, {500}).then(0x5E, {77});
    Living living(creature_at(-200, 0), kind_of(64), script);
    living.live(10.0F);
    CHECK(living.started() == Started{action::walk, action::stand, 77});
}

TEST_CASE("a character stands a quarter of a second after it has arrived") {
    Living living(creature_at(-200, 100), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 101}));
    float arrived = 0.0F;
    while (living.now < 20.0F && living.started().size() < 2) {
        if (arrived == 0.0F && living.from(living.paths.position(1)) <= level::Walk::arrival) {
            arrived = living.now;
        }
        living.live(frame);
    }
    REQUIRE(living.started() == Started{action::walk, action::stand});
    CHECK(living.actions.back().first - arrived > 0.2F);
    CHECK(living.actions.back().first - arrived < 0.32F);
}

TEST_CASE("a character's script learns when it is there, and sends it on") {
    // To waypoint 1, and once that is within 40 units, after a while to 0 and for good.
    ScriptBuilder script;
    script.then(go_to_waypoint, {this_level, 101}).then(delay, {100});
    script.when(ScriptBuilder::call(0x13, {40}), 0, 1).go_to(1);
    script.then(delay, {1000}).then(go_to_waypoint, {this_level, 100});
    Living living(creature_at(-200, 0), kind_of(64), script);
    living.live(2.5F);
    CHECK(living.from(living.paths.position(1)) <= level::Walk::arrival);
    living.live(6.0F);
    CHECK(living.from(living.paths.position(0)) <= level::Walk::arrival);
    CHECK(living.started() == Started{action::walk, action::stand, action::walk, action::stand});
}

TEST_CASE("a character that its script holds in place, or sends to where it cannot go, stays") {
    for (const auto& script : {ScriptBuilder().then(set_mode, {-1}), ScriptBuilder().then(set_mode, {8}),
                               ScriptBuilder().then(go_to_waypoint, {this_level + 1, 103}),
                               ScriptBuilder().then(go_to_waypoint, {this_level, 900})}) {
        Living living(creature_at(-200, 0), kind_of(64), script);
        living.live(5.0F);
        CHECK(living.actions.empty());
        CHECK(living.creature.position() == creature_at(-200, 0).position);
    }
    Living free(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(set_mode, {0}));
    free.live(5.0F);
    CHECK(free.started() == Started{action::walk});
}

TEST_CASE("a character is at its destination only in the level that it is in") {
    // Does an action once it is within a very long way.
    ScriptBuilder script;
    script.then(set_mode, {-1}).then(go_to_waypoint, {this_level, 103}).then(delay, {100});
    script.when(ScriptBuilder::call(0x13, {32000}), 0, 1).go_to(6);
    script.then(0x5E, {77});
    const auto does_it = [&](std::int32_t sent_to) {
        auto sent = script;
        sent.code[1].operands[0].value = sent_to;
        Living living(creature_at(-200, 0), kind_of(0), sent);
        living.live(1.0F);
        return living.started() == Started{77};
    };
    CHECK(does_it(this_level));
    CHECK(!does_it(this_level + 1));
    // Without a destination it is where it wants to be.
    auto nowhere = script;
    nowhere.code[1].operands[1].value = 0;
    Living living(creature_at(-200, 0), kind_of(0), nowhere);
    living.live(1.0F);
    CHECK(living.started() == Started{77});
}

TEST_CASE("a character runs when its script asks for it, unless its kind never does") {
    const auto script = ScriptBuilder().then(0x68, {1}).then(delay, {1000}).then(0x68, {0});
    Living living(creature_at(-200, 0), kind_of(64), script);
    living.live(2.0F);
    CHECK(living.started() == Started{action::run, action::walk});
    Living slow(creature_at(-200, 0), kind_of(64, MonsterRecord::NeverRuns), script);
    slow.live(2.0F);
    CHECK(slow.started() == Started{action::walk});
}

TEST_CASE("a character turns to where its script says while it stands") {
    Living living(creature_at(-200, 0), kind_of(0), ScriptBuilder().then(0x5A, {256}));
    CHECK(living.creature.heading() == 0.0F);
    living.live(2.0F);
    CHECK(living.creature.heading() == doctest::Approx(256.0F));
    CHECK(living.actions.empty());

    auto turned = creature_at(-200, 0);
    turned.heading = 700.0F;
    Living as_placed(turned, kind_of(0), ScriptBuilder().then(0x5A, {-1}));
    as_placed.live(2.0F);
    CHECK(as_placed.creature.heading() == 700.0F);
}

TEST_CASE("a character that its script takes away is gone") {
    Living living(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(delay, {1000}).then(0x22, {0}));
    CHECK(!living.creature.gone());
    living.live(0.5F);
    CHECK(!living.creature.gone());
    living.live(1.0F);
    CHECK(living.creature.gone());
}

TEST_CASE("a creature goes up a step within a moment, not at once") {
    // The bottom of the pit is 16 units under the floor, so it is a step down and one up.
    Living living(creature_at(300, 0), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 101}),
                  waypoints_at({{{300, 64, 0}, {1}}, {{700, 64, 0}, {0}}}));
    living.bsp.planes[6].distance = -16.0F;
    float last = living.creature.position().y;
    float lowest = last;
    while (living.now < 30.0F) {
        living.live(frame);
        const float height = living.creature.position().y;
        CHECK(std::abs(height - last) <= 2048.0F * frame * 1.01F);
        last = height;
        lowest = std::min(lowest, height);
    }
    CHECK(lowest == doctest::Approx((-16.0F + level::rest_before_a_plane) * units));
    CHECK(last == doctest::Approx(level::rest_before_a_plane * units));
    CHECK(living.from(living.paths.position(1)) <= level::Walk::arrival);
}

TEST_CASE("on the overworld a character goes where its script sends it in the open, and nobody strolls") {
    const level::Paths paths([](const Vec3&, const auto&) { return 2000.0F; });
    const auto after = [&](std::optional<ScriptBuilder> script) {
        auto made = creature_at(0, 0);
        made.position.y = 2000.0F;
        level::ActingCreature creature(
            made, kind_of(64), 300.0F,
            script ? std::optional(level::CharacterScript(script->code, 0)) : std::nullopt);
        std::minstd_rand random;
        for (int i = 0; i < 300; ++i) {
            creature.update(frame, paths, level::the_open, random);
        }
        return creature.position();
    };
    // In tenths of 1024 world units.
    const auto there = after(ScriptBuilder().then(go_to_position, {level::the_open, 50, 0, -30}));
    CHECK(std::hypot(there.x - 5120.0F, there.z + 3072.0F) <= level::Walk::arrival);
    CHECK(there.y == 2000.0F);
    const Vec3 start{0, 2000, 0};
    CHECK(after(ScriptBuilder().then(go_to_position, {this_level, 50, 0, -30})) == start);
    CHECK(after(ScriptBuilder().then(go_to_waypoint, {level::the_open, 103})) == start);
    CHECK(after(std::nullopt) == start);
}
