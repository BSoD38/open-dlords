#include "script_builder.h"
#include "solid_level.h"
#include "walled_level.h"

#include "engine/level/floor.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/creature_animation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <random>
#include <set>
#include <tuple>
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
// Slightly more than the sum of the radii of two bodies of the usual size.
constexpr float beside_it = 781.0F;

constexpr std::uint8_t delay = 0x21;
constexpr std::uint8_t go_to_waypoint = 0x25;
constexpr std::uint8_t set_mode = 0x26;
constexpr std::uint8_t go_to_position = 0x6E;

level::Creature creature_at(float x, float z) {
    level::Creature creature;
    creature.position = {x * units, level::rest_before_a_plane * units, z * units};
    return creature;
}

simulation::Target target_at(float x, float z) { return {creature_at(x, z).position, {358.4F, 1648.0F}}; }

MonsterRecord kind_of(std::uint32_t speed, std::uint32_t flags = 0) {
    MonsterRecord kind;
    kind.speed = speed;
    kind.flags = flags;
    return kind;
}

struct Living {
    formats::LevelBsp bsp;
    simulation::Paths paths;
    simulation::ActingCreature creature;
    std::minstd_rand random;
    simulation::WorldFlags flags;
    std::optional<simulation::Target> target;
    std::vector<simulation::Fellow> others;
    bool held = false;
    // Each action that the creature has started, with its start time.
    std::vector<std::pair<float, std::size_t>> actions;
    // When each of its hits landed, and how many of them were those of a sweep.
    std::vector<float> hits;
    int sweeps = 0;
    int with_the_second_weapon = 0;
    float now = 0.0F;

    Living(const level::Creature& made, const MonsterRecord& kind, std::optional<ScriptBuilder> script = std::nullopt,
           const formats::LevelNavigation& waypoints = round_the_wall(), formats::LevelBsp level = walled_level(),
           std::int32_t script_number = 0)
        : bsp(std::move(level)), paths(bsp, waypoints),
          creature(made, kind, 300.0F,
                   script ? std::optional(simulation::NpcScript(script->code, 0, script_number)) : std::nullopt) {}
    Living(const Living&) = delete;

    void live(float seconds) {
        for (const float until = now + seconds; now < until; now += frame) {
            creature.update(frame, {paths, this_level, flags, random, target, others, {}, held});
            if (const auto started = creature.take_action()) {
                actions.emplace_back(now, *started);
            }
            while (const auto landing = creature.take_hit()) {
                hits.push_back(now);
                sweeps += landing->sweeps ? 1 : 0;
                with_the_second_weapon += landing->second_weapon ? 1 : 0;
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

bool is_near(float value, float expected, float tolerance) {
    const bool near = std::abs(value - expected) <= tolerance;
    if (!near) {
        MESSAGE(value << " instead of " << expected);
    }
    return near;
}

} // namespace

TEST_CASE("a creature with nothing to do wanders from waypoint to waypoint without a rest") {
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

    // A slow creature turns back before it fully reaches the waypoint.
    Living slow(creature_at(-200, 0), kind_of(16));
    float nearest_to_the_end = 1000 * units;
    while (slow.now < 60.0F) {
        slow.live(frame);
        nearest_to_the_end = std::min(nearest_to_the_end, slow.from(slow.paths.position(3)));
    }
    CHECK(nearest_to_the_end < 1024.0F);
    CHECK(nearest_to_the_end > 500.0F);
}

TEST_CASE("a creature stays where it is when it has no speed, or no path") {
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

TEST_CASE("an NPC goes where its script sends it and stands there") {
    Living living(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 103}));
    living.live(60.0F);
    CHECK(living.from(living.paths.position(3)) <= simulation::Walk::arrival);
    CHECK(living.started() == Started{action::walk, action::stand});
    const auto there = living.creature.position();
    living.live(10.0F);
    CHECK(living.creature.position() == there);
}

TEST_CASE("an NPC turns back or stops at once when its script changes its mind") {
    ScriptBuilder script;
    script.then(set_mode, {-1}).then(go_to_waypoint, {this_level, 103}).then(delay, {2000});
    auto back = script;
    Living returning(creature_at(-200, 0), kind_of(64), back.then(go_to_waypoint, {this_level, 100}));
    returning.live(6.0F);
    CHECK(returning.from(returning.paths.position(0)) <= simulation::Walk::arrival);
    Living stopping(creature_at(-200, 0), kind_of(64), script.then(go_to_waypoint, {this_level, 0}));
    stopping.live(3.0F);
    CHECK(stopping.started() == Started{action::walk, action::stand});
    CHECK(stopping.actions.back().first < 2.5F);
}

TEST_CASE("an NPC goes round the waypoints by its radius") {
    Living living(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 103}));
    float nearest_to_the_corner = 1000 * units;
    while (living.now < 20.0F) {
        living.live(frame);
        nearest_to_the_corner = std::min(nearest_to_the_corner, living.from(living.paths.position(1)));
    }
    CHECK(nearest_to_the_corner > 700.0F);
}

TEST_CASE("an NPC does an action of its script once it stands") {
    ScriptBuilder script;
    script.then(go_to_waypoint, {this_level, 101}).then(delay, {500}).then(0x5E, {77});
    Living living(creature_at(-200, 0), kind_of(64), script);
    living.live(10.0F);
    CHECK(living.started() == Started{action::walk, action::stand, 77});
}

TEST_CASE("an NPC stands a quarter of a second after it has arrived") {
    Living living(creature_at(-200, 100), kind_of(64), ScriptBuilder().then(go_to_waypoint, {this_level, 101}));
    float arrived = 0.0F;
    while (living.now < 20.0F && living.started().size() < 2) {
        if (arrived == 0.0F && living.from(living.paths.position(1)) <= simulation::Walk::arrival) {
            arrived = living.now;
        }
        living.live(frame);
    }
    REQUIRE(living.started() == Started{action::walk, action::stand});
    CHECK(living.actions.back().first - arrived > 0.2F);
    CHECK(living.actions.back().first - arrived < 0.32F);
}

TEST_CASE("an NPC's script learns when it is there, and sends it on") {
    // Walks to waypoint 1, waits until it is within 40 units, pauses, then walks to waypoint 0 for good.
    ScriptBuilder script;
    script.then(go_to_waypoint, {this_level, 101}).then(delay, {100});
    script.when(ScriptBuilder::call(0x13, {40}), 0, 1).go_to(1);
    script.then(delay, {1000}).then(go_to_waypoint, {this_level, 100});
    Living living(creature_at(-200, 0), kind_of(64), script);
    living.live(2.5F);
    CHECK(living.from(living.paths.position(1)) <= simulation::Walk::arrival);
    living.live(6.0F);
    CHECK(living.from(living.paths.position(0)) <= simulation::Walk::arrival);
    CHECK(living.started() == Started{action::walk, action::stand, action::walk, action::stand});
}

TEST_CASE("an NPC that its script holds in place, or sends to where it cannot go, stays") {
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

TEST_CASE("an NPC is at its destination only in the level that it is in") {
    // Plays an action once the destination is within a very large distance.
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
    // With no destination, the creature counts as already there.
    auto nowhere = script;
    nowhere.code[1].operands[1].value = 0;
    Living living(creature_at(-200, 0), kind_of(0), nowhere);
    living.live(1.0F);
    CHECK(living.started() == Started{77});
}

TEST_CASE("an NPC runs when its script asks for it, unless its kind never does") {
    const auto script = ScriptBuilder().then(0x68, {1}).then(delay, {1000}).then(0x68, {0});
    Living living(creature_at(-200, 0), kind_of(64), script);
    living.live(2.0F);
    CHECK(living.started() == Started{action::run, action::walk});
    Living slow(creature_at(-200, 0), kind_of(64, MonsterRecord::NeverRuns), script);
    slow.live(2.0F);
    CHECK(slow.started() == Started{action::walk});
}

TEST_CASE("an NPC turns to where its script says while it stands") {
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

TEST_CASE("an NPC that its script takes away is gone") {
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
    CHECK(living.from(living.paths.position(1)) <= simulation::Walk::arrival);
}

TEST_CASE("on the overworld an NPC goes where its script sends it, and nobody wanders") {
    const simulation::Paths paths([](const Vec3&, const auto&) { return 2000.0F; });
    const auto after = [&](std::optional<ScriptBuilder> script) {
        auto made = creature_at(0, 0);
        made.position.y = 2000.0F;
        simulation::ActingCreature creature(
            made, kind_of(64), 300.0F, script ? std::optional(simulation::NpcScript(script->code, 0)) : std::nullopt);
        std::minstd_rand random;
        simulation::WorldFlags flags;
        for (int i = 0; i < 300; ++i) {
            creature.update(frame, {paths, simulation::overworld_level, flags, random, std::nullopt});
        }
        return creature.position();
    };
    // In tenths of 1024 world units.
    const auto there = after(ScriptBuilder().then(go_to_position, {simulation::overworld_level, 50, 0, -30}));
    CHECK(std::hypot(there.x - 5120.0F, there.z + 3072.0F) <= simulation::Walk::arrival);
    CHECK(there.y == 2000.0F);
    const Vec3 start{0, 2000, 0};
    CHECK(after(ScriptBuilder().then(go_to_position, {this_level, 50, 0, -30})) == start);
    CHECK(after(ScriptBuilder().then(go_to_waypoint, {simulation::overworld_level, 103})) == start);
    CHECK(after(std::nullopt) == start);
}

TEST_CASE("a monster notices who is in front of it, or near behind it, unless a wall is between them") {
    const auto notices = [](float x, float z, std::uint32_t flags = 0) {
        // It looks along z.
        Living living(creature_at(-200, 0), kind_of(0, flags));
        living.target = target_at(x, z);
        living.live(2.0F * frame);
        return living.creature.behaviour().has_target;
    };
    CHECK(notices(-200, 1000));
    CHECK(notices(-200, 3000));
    CHECK(!notices(-200, 3100));
    CHECK(notices(-600, 0));
    CHECK(!notices(-200, -300));
    CHECK(notices(-200, -250));
    // Over the end of the wall, and behind it.
    CHECK(notices(200, 400));
    CHECK(!notices(200, 20));
    CHECK(notices(200, 20, MonsterRecord::Hunts));
    CHECK(notices(-200, -2900, MonsterRecord::Hunts));
}

TEST_CASE("a monster goes after whom it has seen, runs the most of the distance and faces them") {
    Living living(creature_at(-1000, 300), kind_of(64));
    living.target = target_at(-200, 300);
    living.live(0.5F);
    CHECK(living.creature.behaviour().has_target);
    CHECK(living.creature.fights());
    // The player is now off the straight path and out of sight, but the creature keeps its target.
    living.target = target_at(200, 0);
    living.live(30.0F);
    CHECK(living.creature.behaviour().has_target);
    const float left = living.from(living.target->feet);
    CHECK(left < beside_it);
    CHECK(left > 716.8F);
    CHECK(living.started() == Started{action::run, action::combat_walk, action::stand});
    CHECK(is_near(simulation::heading_towards(living.creature.position(), living.target->feet),
                  living.creature.heading(), 2.0F));
    SUBCASE("and stays there until they go") {
        living.actions.clear();
        const auto there = living.creature.position();
        living.live(5.0F);
        CHECK(living.creature.position() == there);
        CHECK(living.actions.empty());
        living.target = target_at(200, 100);
        living.live(5.0F);
        CHECK(living.from(living.target->feet) < beside_it);
        CHECK(living.started() == Started{action::combat_walk, action::stand});
    }
    SUBCASE("and wanders once there is nobody") {
        living.actions.clear();
        living.target.reset();
        living.live(5.0F);
        CHECK(!living.creature.behaviour().has_target);
        CHECK(living.started() == Started{action::walk});
    }
}

TEST_CASE("how far a monster's weapon reaches decides how near it goes") {
    const auto goes_as_near_as = [](float reach) {
        auto made = creature_at(-1000, 300);
        made.heading = 256.0F;
        made.reach = reach;
        Living living(made, kind_of(64));
        living.target = target_at(-200, 300);
        living.live(20.0F);
        return living.from(living.target->feet);
    };
    CHECK(is_near(goes_as_near_as(1536.0F), 1536.0F, 60.0F));
    CHECK(is_near(goes_as_near_as(8192.0F), 8192.0F, 120.0F));
}

TEST_CASE("a monster strikes at whom it fights once it stands in reach, and again after its wait") {
    constexpr std::size_t result = 10;
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-200, 300);
    living.live(20.0F);
    CHECK(std::ranges::count(living.started(), result) == 0);
    CHECK(living.hits.empty());

    living.creature.set_melee_attack({{}, 1.5F});
    living.actions.clear();
    living.live(4.0F);
    std::vector<float> starts;
    for (const auto& [time, number] : living.actions) {
        REQUIRE(number == result);
        starts.push_back(time);
    }
    REQUIRE(starts.size() == 3);
    REQUIRE(living.hits.size() == 3);
    for (std::size_t i = 0; i < starts.size(); ++i) {
        CHECK(is_near(living.hits[i] - starts[i], 0.35F, frame));
        CHECK((i == 0 || is_near(starts[i] - starts[i - 1], 1.5F, frame)));
    }
    CHECK(living.creature.reaches(*living.target));

    // The attack that it has started lands, though nobody is there any more.
    living.live(1.6F - (living.now - starts.back()));
    REQUIRE(living.actions.size() == 4);
    const auto at = living.creature.position();
    living.target->feet = {at.x - 600.0F, at.y, at.z};
    CHECK(!living.creature.reaches(*living.target));
    living.live(0.5F);
    CHECK(living.hits.size() == 4);
    living.target->feet = {at.x + 9000.0F, at.y, at.z};
    CHECK(!living.creature.reaches(*living.target));
    living.target->feet = {at.x + 1200.0F, at.y + 4000.0F, at.z};
    CHECK(!living.creature.reaches(*living.target));
}

TEST_CASE("a creature lights its claws up at a first try, and strikes at the next") {
    constexpr std::size_t claw_attack = 28;
    constexpr std::size_t with_small_claws = 12;
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-200, 300);
    living.live(20.0F);
    living.creature.set_melee_attack({{.body_type = with_small_claws, .claws = true}, 1.5F});
    living.actions.clear();
    const float armed = living.now;
    living.live(9.0F);
    // The claws of this body type are out again before its next attack, so that each attack costs a try.
    REQUIRE(living.actions.size() == 3);
    CHECK(is_near(living.actions[0].first - armed, 1.5F, 2.0F * frame));
    for (std::size_t i = 0; i < living.actions.size(); ++i) {
        CHECK(living.actions[i].second == claw_attack);
        CHECK((i == 0 || is_near(living.actions[i].first - living.actions[i - 1].first, 3.0F, 3.0F * frame)));
    }
    CHECK(living.hits.size() == 3);
}

TEST_CASE("a creature strikes with its second weapon one time in three, when it reaches with that") {
    const auto share_of_hits_with_it = [](float reach) {
        auto made = creature_at(-1000, 300);
        made.heading = 256.0F;
        made.reach = 1536.0F;
        Living living(made, kind_of(64));
        living.target = target_at(-200, 300);
        living.live(20.0F);
        living.creature.set_melee_attack(
            {{.has_second_weapon = true}, 0.5F, simulation::MeleeAttack::Second{.weapon = 7, .reach = reach}});
        living.live(60.0F);
        REQUIRE(living.hits.size() > 100);
        return static_cast<float>(living.with_the_second_weapon) / static_cast<float>(living.hits.size());
    };
    CHECK(is_near(share_of_hits_with_it(1536.0F), 1.0F / 3.0F, 0.08F));
    CHECK(share_of_hits_with_it(100.0F) == 0.0F);
}

TEST_CASE("a creature leaps at a target that it runs up to, and strikes in the air once it reaches it") {
    constexpr std::size_t with_a_leap_attack = 16;
    constexpr std::size_t leap_attack = 70;
    auto made = creature_at(-1000, 300);
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.creature.set_melee_attack({{.body_type = with_a_leap_attack, .claws = true}, 1.5F});
    living.creature.set_leap(100, rules::leap_of(with_a_leap_attack, false));
    living.target = target_at(-200, 300);
    const float floor = living.creature.position().y;
    int leaps = 0;
    float highest = 0.0F;
    float in_the_air = 0.0F;
    float fastest = 0.0F;
    float nearest_take_off = 100000.0F;
    float farthest_take_off = 0.0F;
    while (living.now < 12.0F) {
        const bool was_in_the_air = living.creature.leaps();
        const auto from = living.creature.position();
        const float away = living.from(living.target->feet);
        living.live(frame / 2.0F);
        if (!living.creature.leaps()) {
            continue;
        }
        if (!was_in_the_air) {
            ++leaps;
            nearest_take_off = std::min(nearest_take_off, away);
            farthest_take_off = std::max(farthest_take_off, away);
        }
        in_the_air += frame;
        highest = std::max(highest, living.creature.position().y - floor);
        fastest = std::max(fastest, living.from(from) / frame);
    }
    REQUIRE(leaps >= 1);
    CHECK(farthest_take_off < 6000.0F);
    CHECK(nearest_take_off > 2048.0F);
    CHECK(is_near(highest, 667.0F, 15.0F));
    CHECK(is_near(in_the_air / static_cast<float>(leaps), 0.55F, 0.04F));
    CHECK(is_near(fastest, 64 * 28 * 4.0F, 150.0F));
    CHECK(living.creature.position().y == doctest::Approx(floor));
    const auto started = living.started();
    CHECK(std::ranges::count(started, action::jump) == leaps);
    CHECK(std::ranges::count(started, leap_attack) == 1);
    CHECK(!living.hits.empty());

    // One whose record has no chance to leap stays on the ground.
    Living other(made, kind_of(64));
    other.target = target_at(-200, 300);
    other.live(12.0F);
    CHECK(std::ranges::count(other.started(), action::jump) == 0);
}

TEST_CASE("a thief reaches for gold before it strikes, and a stagger stops its hand") {
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-200, 300);
    living.live(20.0F);
    living.creature.set_melee_attack({{}, 1.5F});
    living.creature.set_steal_chance(100, false);
    living.actions.clear();
    std::vector<float> thefts;
    const auto live_for = [&](float seconds) {
        for (const float until = living.now + seconds; living.now < until;) {
            living.live(frame / 2.0F);
            if (living.creature.take_theft()) {
                thefts.push_back(living.now);
            }
        }
    };
    live_for(5.0F);
    // Its hand is there after three quarters of a second, and it waits half a second longer than after an attack.
    REQUIRE(living.actions.size() == 3);
    REQUIRE(thefts.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(living.actions[i].second == action::steal);
        CHECK(is_near(thefts[i] - living.actions[i].first, 0.75F, 2.0F * frame));
        CHECK((i == 0 || is_near(living.actions[i].first - living.actions[i - 1].first, 2.0F, 2.0F * frame)));
    }
    CHECK(living.hits.empty());

    live_for(2.0F - (living.now - living.actions.back().first) + 0.2F);
    REQUIRE(thefts.size() == 3);
    living.creature.stagger(0.3F);
    live_for(1.0F);
    CHECK(thefts.size() == 3);
}

TEST_CASE("a thief that runs off has no target for a minute, and is gone once the player is far away") {
    auto made = creature_at(-300, 300);
    made.reach = 1536.0F;
    SUBCASE("a monster, which a hit turns back") {
        Living living(made, kind_of(64));
        living.target = target_at(-200, 300);
        living.live(1.0F);
        REQUIRE(living.creature.fights());
        living.creature.run_off(living.paths);
        living.actions.clear();
        living.live(3.0F);
        CHECK(!living.creature.behaviour().has_target);
        CHECK(std::ranges::count(living.started(), action::run) >= 1);
        CHECK(std::ranges::count(living.started(), action::walk) == 0);
        CHECK(!living.creature.gone());
        SUBCASE("the player far away") {
            living.target = target_at(900, 300);
            living.live(0.1F);
            CHECK(living.creature.gone());
        }
        SUBCASE("a hit") {
            CHECK(living.creature.be_struck());
            living.target = target_at(900, 300);
            living.live(0.1F);
            CHECK(!living.creature.gone());
            CHECK(living.creature.behaviour().has_target);
        }
    }
    SUBCASE("an NPC, which stays, and goes for the player again in the Steam version") {
        for (const bool steam : {false, true}) {
            Living living(made, kind_of(64), ScriptBuilder().then(set_mode, {0}));
            living.target = target_at(-200, 300);
            living.creature.set_steal_chance(0, steam);
            living.creature.run_off(living.paths);
            living.live(59.0F);
            CHECK(!living.creature.gone());
            CHECK(!living.creature.behaviour().has_target);
            living.live(2.0F);
            CHECK(living.creature.behaviour().has_target == steam);
        }
    }
}

TEST_CASE("a dead monster's attack does not land") {
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.creature.set_melee_attack({{}, 1.5F});
    living.target = target_at(-200, 300);
    while (living.started().empty() || living.started().back() != 10) {
        living.live(frame);
        REQUIRE(living.now < 30.0F);
    }
    living.creature.die();
    living.live(1.0F);
    CHECK(living.hits.empty());
}

TEST_CASE("the attack of a staggered monster does not land, and it attacks again once it has recovered") {
    namespace action = level::creature_action;
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.creature.set_melee_attack({{}, 1.5F});
    living.target = target_at(-200, 300);
    while (living.started().empty() || living.started().back() != 10) {
        living.live(frame);
        REQUIRE(living.now < 30.0F);
    }
    const float fell = living.now;
    living.creature.stagger(1.75F, rules::Stagger::Severity::Knockdown);
    living.live(1.7F);
    CHECK(living.hits.empty());
    CHECK(living.started().back() == action::fall_down);
    living.live(1.0F);
    REQUIRE(living.hits.size() == 1);
    CHECK(living.hits.front() - fell >= 1.75F + 0.35F - 2.0F * frame);

    living.creature.stagger(0.3F);
    living.live(frame);
    CHECK(living.started().back() == action::stagger_medium);
}

TEST_CASE("a monster holds its shield up by its chance and by what its target does, and does nothing else then") {
    namespace action = level::creature_action;
    struct Fought {
        // Counted over 600 seconds: how often it raised its shield and how often it attacked.
        int guards = 0;
        int hits = 0;
        float longest = 0;
        float shortest = 100;
    };
    const auto fight = [&](int chance, bool strikes, std::optional<std::uint32_t> foe) {
        auto made = creature_at(-1000, 300);
        made.heading = 256.0F;
        made.reach = 1536.0F;
        Living living(made, kind_of(64));
        living.creature.set_melee_attack({{}, 1.5F});
        living.creature.set_shield_chance(chance);
        living.target = target_at(-912, 300);
        living.target->strikes = strikes;
        living.target->foe = foe;
        Fought fought;
        std::optional<float> since;
        while (living.now < 600.0F) {
            const auto before = living.creature.position();
            const auto started = living.actions.size();
            const auto landed = living.hits.size();
            const bool was_up = living.creature.guards();
            living.live(frame);
            const bool is_up = living.creature.guards();
            if (is_up && !was_up) {
                since = living.now;
                ++fought.guards;
                CHECK(living.started().back() == action::guard);
            } else if (is_up) {
                CHECK(living.creature.position() == before);
                CHECK(living.actions.size() == started);
                CHECK(living.hits.size() == landed);
            } else if (was_up) {
                fought.longest = std::max(fought.longest, living.now - *since);
                fought.shortest = std::min(fought.shortest, living.now - *since);
            }
        }
        fought.hits = static_cast<int>(living.hits.size());
        return fought;
    };
    const auto number = level::first_placed_creature;
    CHECK(fight(0, true, number).guards == 0);
    // It does not guard against a player who neither attacks nor targets it.
    CHECK(fight(100, false, std::nullopt).guards == 0);
    CHECK(fight(100, false, number + 1).guards == 0);

    const auto always = fight(100, true, number);
    CHECK(always.guards > 150);
    CHECK(always.shortest >= 1.0F - 2.0F * frame);
    CHECK(always.longest <= 2.0F + 2.0F * frame);
    CHECK(always.longest - always.shortest > 0.8F);
    // The chance to guard is 4/5 when the player attacks and targets the monster, 2/3 when the player only targets it,
    // and 1/2 when the player only attacks. The monster decides before each of its attacks, except the one it makes as
    // soon as its guard is down.
    const auto share = [](const Fought& fought) {
        return static_cast<float>(fought.guards) / static_cast<float>(fought.hits);
    };
    CHECK(share(always) == doctest::Approx(0.8F).epsilon(0.1));
    CHECK(share(fight(100, false, number)) == doctest::Approx(2.0F / 3.0F).epsilon(0.1));
    CHECK(share(fight(100, true, std::nullopt)) == doctest::Approx(0.5F).epsilon(0.12));
    CHECK(share(fight(25, true, number)) == doctest::Approx(0.2F).epsilon(0.25));
}

TEST_CASE("a monster loses its guard when it staggers, dies or counters an attack, which it does at once") {
    namespace action = level::creature_action;
    constexpr std::size_t result = 10;
    const auto with_its_shield_up = [&](auto&& then) {
        auto made = creature_at(-1000, 300);
        made.heading = 256.0F;
        made.reach = 1536.0F;
        Living living(made, kind_of(64));
        living.creature.set_melee_attack({{}, 5.0F});
        living.creature.set_shield_chance(100);
        living.target = target_at(-912, 300);
        living.target->strikes = true;
        living.target->foe = level::first_placed_creature;
        while (!living.creature.guards()) {
            living.live(frame);
            REQUIRE(living.now < 60.0F);
        }
        living.actions.clear();
        then(living);
        CHECK(!living.creature.guards());
    };
    with_its_shield_up([&](Living& living) {
        living.creature.stagger(0.3F);
        living.live(frame);
        CHECK(living.started() == Started{action::stagger_medium});
    });
    // A raised shield comes down while the creature is held, and is not raised again.
    with_its_shield_up([&](Living& living) {
        living.held = true;
        living.live(5.0F);
        CHECK(living.started() == Started{action::stand});
    });
    with_its_shield_up([&](Living& living) {
        living.creature.die();
        living.live(frame);
        CHECK(living.started() == Started{action::die});
    });
    with_its_shield_up([&](Living& living) {
        living.creature.counter();
        living.live(2.0F * frame);
        CHECK(living.started() == Started{result});
    });
    // A monster that has just attacked also need not wait for its next attack, but the attack in progress still
    // lands.
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.creature.set_melee_attack({{}, 5.0F});
    living.target = target_at(-912, 300);
    while (living.started().empty() || living.started().back() != result) {
        living.live(frame);
        REQUIRE(living.now < 30.0F);
    }
    living.actions.clear();
    living.creature.counter();
    living.live(0.5F);
    CHECK(living.started() == Started{result});
    CHECK(living.hits.size() == 1);
}

TEST_CASE("the second attack of a combo follows the first two times in three, once that has taken its time") {
    constexpr std::size_t goblin = 20;
    constexpr std::size_t first = 71;
    constexpr std::size_t second = 72;

    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-200, 300);
    living.creature.set_melee_attack({{.body_type = goblin}, 2.0F});
    living.live(600.0F);
    std::erase_if(living.actions,
                  [&](const auto& started) { return started.second != first && started.second != second; });
    int firsts = 0;
    int seconds = 0;
    for (std::size_t i = 1; i < living.actions.size(); ++i) {
        const auto& [time, number] = living.actions[i];
        const auto& [time_before, number_before] = living.actions[i - 1];
        ++(number == first ? firsts : seconds);
        if (number == second) {
            REQUIRE(number_before == first);
            CHECK(time - time_before >= 0.6F - frame);
            CHECK(time - time_before <= 0.7F + 2.0F * frame);
        } else {
            CHECK(is_near(time - time_before, 2.0F, 2.0F * frame));
        }
    }
    REQUIRE(firsts > 150);
    CHECK(seconds * 100 > firsts * 55);
    CHECK(seconds * 100 < firsts * 78);
    // The last may not have landed yet.
    CHECK(living.hits.size() + 1 >= living.actions.size());
}

TEST_CASE("a monster that waits to strike again holds back, and steps aside or back by the chances of its kind") {
    constexpr std::size_t result = 10;
    constexpr float wait = 30.0F;
    struct Waiting {
        Living living;
        float struck_from = 0;

        Waiting(int aside, int back) : living(facing_east(), kind_of(64)) {
            living.target = target_at(-200, 300);
            living.creature.set_melee_attack({{}, wait});
            living.creature.set_step_chances(aside, back);
            while (living.started().empty() || living.started().back() != result) {
                living.live(frame);
                REQUIRE(living.now < 30.0F);
            }
            living.actions.clear();
            struck_from = living.from(living.target->feet);
        }
        static level::Creature facing_east() {
            auto made = creature_at(-1000, 300);
            made.heading = 256.0F;
            made.reach = 1536.0F;
            return made;
        }
        // The farthest from its target that it gets in the next seconds.
        float farthest_in(float seconds) {
            float farthest = 0;
            for (const float until = living.now + seconds; living.now < until;) {
                living.live(frame);
                farthest = std::max(farthest, living.from(living.target->feet));
            }
            return farthest;
        }
        bool started(std::size_t number) const { return std::ranges::count(living.started(), number) > 0; }
    };
    const auto moves_on = [](const Waiting& waiting) {
        return waiting.started(action::walk) || waiting.started(action::combat_walk) || waiting.started(action::run);
    };

    SUBCASE("one that never steps stays where it struck, though its target goes a little away") {
        Waiting still(0, 0);
        still.living.target = target_at(-20, 300);
        const auto stood = still.living.creature.position();
        still.farthest_in(wait - 2.0F);
        CHECK(still.living.creature.position() == stood);
        CHECK(!moves_on(still));
        // Once it can strike again it goes after its target.
        still.farthest_in(6.0F);
        CHECK(moves_on(still));
        CHECK(still.living.from(still.living.target->feet) < still.struck_from + 100.0F);
    }
    SUBCASE("it closes in again on a target that has gone far away") {
        Waiting left_behind(0, 0);
        left_behind.living.target = target_at(-200, 1000);
        left_behind.farthest_in(10.0F);
        CHECK(moves_on(left_behind));
    }
    SUBCASE("one that steps aside goes a step to its left or right, with its face to its target") {
        Waiting aside(100, 0);
        CHECK(aside.farthest_in(wait - 2.0F) > aside.struck_from + 200.0F);
        CHECK((aside.started(action::step_right) || aside.started(action::step_left)));
        CHECK(!aside.started(action::step_back));
        CHECK(!moves_on(aside));
        const auto& creature = aside.living.creature;
        const float towards = simulation::heading_towards(creature.position(), aside.living.target->feet);
        CHECK(std::abs(std::remainder(creature.heading() - towards, 1024.0F)) < 16.0F);
    }
    SUBCASE("one that steps back goes a step away, and one that slight damage makes step back does too") {
        Waiting back(0, 100);
        CHECK(back.farthest_in(wait - 2.0F) > back.struck_from + 900.0F);
        CHECK(back.started(action::step_back));
        CHECK(!back.started(action::step_right));
        CHECK(!back.started(action::step_left));

        Waiting hurt(0, 0);
        hurt.living.creature.step_back();
        CHECK(is_near(hurt.farthest_in(5.0F), hurt.struck_from + 1024.0F, 80.0F));
        CHECK(hurt.living.started() == Started{action::step_back, action::stand});
    }
}

TEST_CASE("a sweep of a monster meets somebody beside it, where its plain attack needs them in front") {
    constexpr std::size_t lashing = 43;
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-200, 300);
    living.creature.set_melee_attack({{.body_type = lashing}, 4.0F});
    living.live(120.0F);
    CHECK(living.sweeps > 5);
    CHECK(static_cast<int>(living.hits.size()) > living.sweeps);
}

TEST_CASE("an NPC that its script has sent somewhere does not run because its target is far away") {
    constexpr std::uint8_t has_player_in_mind = 0x2B;
    constexpr std::uint8_t attack = 0x14;
    const auto starts_with = [](ScriptBuilder script) {
        Living living(creature_at(-200, 0), kind_of(64), script.then(delay, {30000}));
        living.target = target_at(-1000, 300);
        living.live(1.0F);
        return living.started();
    };
    CHECK(starts_with(ScriptBuilder().then(has_player_in_mind).then(go_to_waypoint, {this_level, 103})) ==
          Started{action::walk});
    SUBCASE("not even when it goes after them") {
        CHECK(starts_with(ScriptBuilder().then(attack)) == Started{action::run});
        CHECK(starts_with(ScriptBuilder().then(attack).then(go_to_waypoint, {this_level, 103})) ==
              Started{action::combat_walk});
    }
}

TEST_CASE("a player's attack hits a creature that is in front of it, in reach, at its height and in sight") {
    Living living(creature_at(-1000, 300), kind_of(64));
    const auto at = living.creature.position();
    const auto away = [&](float west, float up, float heading, float reach) {
        auto player = target_at(0, 0);
        player.feet = {at.x - west, at.y + up, at.z};
        return living.creature.hit_score_from(player, heading, reach, living.paths);
    };
    // The result is the distance to the creature's edge plus twice the angle off the heading, in units of 1024 to a
    // turn.
    REQUIRE(away(1500.0F, 0.0F, 256.0F, 1536.0F));
    CHECK(is_near(*away(1500.0F, 0.0F, 256.0F, 1536.0F), 988.0F, 1.0F));
    CHECK(is_near(*away(1500.0F, 0.0F, 356.0F, 1536.0F), 1188.0F, 1.0F));
    CHECK(away(1500.0F, 0.0F, 256.0F, 988.0F));
    CHECK(!away(1500.0F, 0.0F, 256.0F, 980.0F));
    CHECK(away(1500.0F, 0.0F, 399.0F, 1536.0F));
    CHECK(!away(1500.0F, 0.0F, 401.0F, 1536.0F));
    CHECK(!away(1500.0F, 0.0F, 768.0F, 1536.0F));
    CHECK(!away(1500.0F, 4000.0F, 256.0F, 1536.0F));
    CHECK(!away(1500.0F, -4000.0F, 256.0F, 1536.0F));

    Living behind_the_wall(creature_at(200, 0), kind_of(64));
    CHECK(!behind_the_wall.creature.hit_score_from(target_at(-200, 0), 256.0F, 8192.0F, behind_the_wall.paths));

    living.creature.die();
    CHECK(!away(1500.0F, 0.0F, 256.0F, 1536.0F));
}

TEST_CASE("a hit wakes a creature and provokes an NPC") {
    auto made = creature_at(-1000, 300);
    made.dormant = true;
    Living asleep(made, kind_of(64));
    CHECK(asleep.creature.be_struck());
    CHECK(asleep.creature.behaviour().mode == simulation::Behaviour::goes_about);
    CHECK(asleep.creature.fights());

    Living held(creature_at(-1000, 300), kind_of(64), ScriptBuilder().then(set_mode, {-1}));
    held.target = target_at(-200, 300);
    held.live(1.0F);
    CHECK(!held.creature.fights());
    CHECK(held.creature.be_struck());
    CHECK(held.creature.fights());
}

TEST_CASE("an NPC's script is told of the attack that provokes it, and of each that cannot hit it") {
    constexpr std::uint8_t end = 0x01;
    constexpr std::uint8_t attack = 0x14;
    constexpr std::uint8_t handle_event = 0x18;
    constexpr std::uint8_t be_vulnerable = 0x45;
    constexpr std::uint8_t set_bit = 0x69;
    // Returns whether the hit damages the creature, whether it fights then, and whether its script's hit handler has
    // made it stay.
    const auto struck = [&](std::uint8_t first, std::initializer_list<std::int32_t> words) {
        ScriptBuilder script;
        script.then(handle_event, {0, 40}).then(first, words).then(delay, {30000}).then(end).then(set_mode, {-1});
        Living living(creature_at(-1000, 300), kind_of(64), script);
        living.target = target_at(-200, 300);
        living.live(1.0F);
        const bool was_damaged = living.creature.be_struck();
        const bool fights = living.creature.fights();
        living.live(0.1F);
        return std::tuple(was_damaged, fights, living.creature.behaviour().mode == simulation::Behaviour::stays);
    };
    CHECK(struck(set_bit, {1, 1}) == std::tuple(true, true, true));
    CHECK(struck(be_vulnerable, {1}) == std::tuple(false, true, true));
    CHECK(struck(set_bit, {2, 1}) == std::tuple(false, false, true));
    // A creature that its script has already made attack the player.
    CHECK(struck(attack, {}) == std::tuple(true, true, false));
}

TEST_CASE("a long weapon does not reach somebody out of sight or high above") {
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living below(made, kind_of(64));
    below.target = target_at(-200, 300);
    below.target->feet.y += 3500.0F;
    below.live(20.0F);
    CHECK(below.from(below.target->feet) < beside_it);

    made = creature_at(-200, 0);
    made.heading = 256.0F;
    made.reach = 8192.0F;
    Living behind_the_wall(made, kind_of(64, MonsterRecord::Hunts));
    behind_the_wall.target = target_at(200, 0);
    behind_the_wall.live(2.0F);
    CHECK(behind_the_wall.from(made.position) > 1000.0F);
}

TEST_CASE("a borloth runs at three times its walk, and any other creature at one and three quarters") {
    const auto speed_of_a_run = [](std::size_t body_type) {
        auto made = creature_at(-1000, 300);
        made.body_type = body_type;
        Living living(made, kind_of(64));
        living.target = target_at(-200, 300);
        living.live(1.0F);
        REQUIRE(living.started() == Started{action::run});
        const auto from = living.creature.position();
        const float since = living.now;
        living.live(0.5F);
        return living.from(from) / (living.now - since);
    };
    constexpr std::size_t borloth = 73;
    CHECK(speed_of_a_run(0) == doctest::Approx(64 * 28 * 1.75F).epsilon(0.02));
    CHECK(speed_of_a_run(borloth) == doctest::Approx(64 * 28 * 3.0F).epsilon(0.02));
}

TEST_CASE("a creature without a target stays with the one that it follows, and runs after it from afar") {
    constexpr std::uint8_t sides_with = 0x59;
    // The two radii and 1,536 units are between them.
    const float gap = 358.4F + simulation::body_of(kind_of(64)).radius + 1536.0F;
    SUBCASE("a player character") {
        Living living(creature_at(-1000, 300), kind_of(64), ScriptBuilder().then(sides_with, {1}));
        living.target = target_at(-200, 300);
        living.creature.follow(level::player_number);
        living.live(20.0F);
        CHECK(!living.creature.behaviour().has_target);
        CHECK(is_near(living.from(living.target->feet), gap, 40.0F));
        CHECK(living.started() == Started{action::run, action::walk, action::stand});
        // It walks after one that is near, and makes room for one that comes too near.
        living.actions.clear();
        living.target = target_at(-500, 300);
        living.live(10.0F);
        CHECK(is_near(living.from(living.target->feet), gap, 40.0F));
        CHECK(living.started() == Started{action::walk, action::stand});
        living.target = target_at(-400, 300);
        living.live(10.0F);
        CHECK(is_near(living.from(living.target->feet), gap, 40.0F));
    }
    SUBCASE("a creature, and it turns on the player once that one is gone") {
        Living living(creature_at(-1000, 300), kind_of(64), ScriptBuilder().then(sides_with, {-416}));
        living.others = {{50, 416, creature_at(-600, 300).position, 1600, 10, true, false, false, 300.0F}};
        living.target = target_at(-200, 300);
        living.live(20.0F);
        CHECK(living.creature.behaviour().follows == 50);
        CHECK(is_near(living.from(living.others[0].feet), gap - 358.4F + 300.0F, 40.0F));
        living.others[0].gone = true;
        living.live(1.5F);
        CHECK(!living.creature.behaviour().follows);
        CHECK(living.creature.behaviour().has_target);
    }
}

TEST_CASE("a monster of a kind that never runs walks, and has its combat walk only when near") {
    const auto combat_walk_range = [](std::size_t body_type) {
        auto made = creature_at(-1000, 300);
        made.heading = 256.0F;
        made.body_type = body_type;
        Living slow(made, kind_of(64, MonsterRecord::NeverRuns));
        slow.target = target_at(-200, 300);
        while (slow.started() != Started{action::walk, action::combat_walk}) {
            REQUIRE(slow.now < 20.0F);
            slow.live(frame);
        }
        const float from = slow.from(slow.target->feet);
        slow.live(20.0F);
        CHECK(slow.started() == Started{action::walk, action::combat_walk, action::stand});
        return from;
    };
    CHECK(is_near(combat_walk_range(1), 4096.0F, 150.0F));
    // A big creature.
    CHECK(is_near(combat_walk_range(8), 8192.0F, 150.0F));
}

TEST_CASE("a monster does not run to somebody near") {
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-760, 300);
    living.live(10.0F);
    CHECK(living.started() == Started{action::combat_walk, action::stand});
}

TEST_CASE("a monster runs again only a while after it has walked") {
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    Living living(made, kind_of(64));
    living.target = target_at(-600, 300);
    while (living.started() != Started{action::run, action::combat_walk}) {
        REQUIRE(living.now < 10.0F);
        living.live(frame);
    }
    const float walks = living.now;
    living.target = target_at(1000, 300);
    while (living.started().size() < 3) {
        REQUIRE(living.now < 20.0F);
        living.live(frame);
    }
    CHECK(living.started().back() == action::run);
    CHECK(is_near(living.now - walks, 4.0F, 0.2F));
}

TEST_CASE("a monster forgets whom it has no path to once it no longer notices them, unless they are near") {
    // The waypoint beside it is shut, so it goes nowhere.
    const auto shut_in = waypoints_at({{{300, 64, 0}, {}, 0x01}, {{1500, 64, 0}, {}}, {{-1250, 64, 0}, {}}});
    const auto minds = [&](float x, float then_x, std::uint32_t flags = 0) {
        auto made = creature_at(300, 0);
        made.heading = 256.0F;
        Living living(made, kind_of(64, flags), std::nullopt, shut_in);
        living.target = target_at(x, 0);
        living.live(3.0F);
        CHECK(living.creature.behaviour().has_target);
        living.target = target_at(then_x, 0);
        living.live(3.0F);
        CHECK(living.creature.position() == made.position);
        return living.creature.behaviour().has_target;
    };
    // Across the pit, and then beyond the wall.
    CHECK(minds(1500, 2500));
    CHECK(minds(1500, -1200));
    CHECK(!minds(1500, -1300));
    CHECK(minds(1500, -1300, MonsterRecord::Hunts));
}

TEST_CASE("a push throws a creature back, dead or alive, but through no wall, and off a ledge") {
    const auto pushed = [](const Vec3& from, const Vec3& push, bool dead = false, bool bottomless = false) {
        auto still = kind_of(0);
        still.radius = 512;
        still.height = 1600;
        Living living(creature_at(from.x, from.z), still);
        if (bottomless) {
            living.bsp.clip_nodes[3].children = {formats::LevelBsp::ClipNode::empty,
                                                 formats::LevelBsp::ClipNode::empty};
        }
        if (dead) {
            living.creature.die();
        }
        living.creature.push(push);
        living.live(3.0F);
        return living.creature.position() - creature_at(from.x, from.z).position;
    };
    constexpr float distance = (3360.0F - 480.0F) / 2.0F;
    CHECK(pushed({-1000, 0, 0}, {3360, 0, 0}).x == doctest::Approx(distance).epsilon(0.03));
    CHECK(pushed({-1000, 0, 0}, {0, 0, 3360}, true).z == doctest::Approx(distance).epsilon(0.03));
    // The wall is 90 level units away, and so is the edge of the pit.
    const auto to_the_wall = pushed({-100, 0, 0}, {8192, 0, 0});
    CHECK(to_the_wall.x >= 0.0F);
    CHECK(to_the_wall.x <= 90.0F * units);
    for (const bool dead : {false, true}) {
        const auto into_the_pit = pushed({310, 0, 0}, {8192, 0, 0}, dead);
        CHECK(into_the_pit.x > 90.0F * units);
        CHECK(into_the_pit.y == doctest::Approx(-500.0F * units));
    }
    const auto to_the_abyss = pushed({310, 0, 0}, {8192, 0, 0}, false, true);
    CHECK(to_the_abyss.x <= 90.0F * units);
    CHECK(to_the_abyss.y == 0.0F);
}

TEST_CASE("a creature that is made in the air falls to the floor, dormant or not") {
    for (const bool dormant : {false, true}) {
        CAPTURE(dormant);
        auto made = creature_at(-200, 0);
        const float floor = made.position.y;
        made.position.y += 160.0F;
        made.dormant = dormant;
        Living living(made, kind_of(0));
        living.live(0.1F);
        CHECK(living.creature.falls());
        living.live(0.4F);
        CHECK(!living.creature.falls());
        CHECK(living.creature.position().y == doctest::Approx(floor));
    }
}

TEST_CASE("a creature that is saved in the air falls to the floor") {
    Living living(creature_at(-200, 0), kind_of(0));
    auto state = living.creature.state();
    const float floor = state.position.y;
    state.position.y += 2000.0F;
    living.creature.resume(state);
    CHECK(living.creature.position().y == floor + 2000.0F);
    // It falls by 12288 * 4 / 3 times the cube of the seconds.
    living.live(0.2F);
    CHECK(living.creature.falls());
    CHECK(is_near(floor + 2000.0F - living.creature.position().y, 131.0F, 80.0F));
    living.live(0.2F);
    CHECK(living.creature.position().y > floor);
    living.live(0.2F);
    CHECK(!living.creature.falls());
    CHECK(living.creature.position().y == doctest::Approx(floor));
}

TEST_CASE("a leap goes on down to a lower floor") {
    auto made = creature_at(-1000, 300);
    Living living(made, kind_of(64), std::nullopt, round_the_wall());
    // The bottom of the pit is a step down.
    living.bsp.planes[4].distance = -600.0F;
    living.bsp.planes[6].distance = -40.0F;
    living.creature.set_leap(100, rules::leap_of(0, false));
    living.target = target_at(-420, 300);
    living.target->feet.y -= 40.0F * units;
    const float floor = living.creature.position().y;
    float in_the_air = 0.0F;
    while (living.now < 6.0F) {
        living.live(frame / 2.0F);
        in_the_air += living.creature.leaps() ? frame : 0.0F;
    }
    CHECK(std::ranges::count(living.started(), action::jump) == 1);
    CHECK(std::ranges::count(living.started(), action::land) == 1);
    CHECK(is_near(in_the_air, 0.64F, 0.07F));
    CHECK(living.creature.position().y == doctest::Approx(floor - 40.0F * units));
}

TEST_CASE("a flyer keeps its height over the ground, goes where no floor is, and drops when it dies or is held") {
    constexpr float flying_height = 1900.0F;
    auto kind = kind_of(180, MonsterRecord::StartsInTheAir | MonsterRecord::StaysHigh);
    kind.radius = 285;
    kind.height = 256;
    kind.flying_height = static_cast<std::int16_t>(flying_height);
    Living living(creature_at(200, 500), kind);
    const float floor = living.creature.position().y;
    // It rises by 2048 units a second.
    living.live(0.5F);
    CHECK(living.creature.flies());
    CHECK(is_near(living.creature.position().y, floor + 1024.0F, 80.0F));
    living.live(1.0F);
    CHECK(living.creature.position().y == doctest::Approx(floor + flying_height));

    // Its target is beyond the pit.
    living.target = target_at(900, 500);
    living.creature.notice();
    float lowest = flying_height;
    while (living.now < 6.0F) {
        living.live(frame);
        lowest = std::min(lowest, living.creature.position().y);
    }
    CHECK(lowest > 1000.0F);
    CHECK(living.from(living.target->feet) < beside_it);
    CHECK(living.creature.position().y == doctest::Approx(floor + flying_height));
    CHECK(std::ranges::count(living.started(), action::fly) == 0);

    living.creature.status_effects.rooted = 1.0F;
    living.live(0.6F);
    CHECK(living.creature.position().y == doctest::Approx(floor));
    living.creature.status_effects.rooted = 0.0F;
    living.live(1.5F);
    CHECK(living.creature.position().y == doctest::Approx(floor + flying_height));
    living.creature.die();
    living.live(0.3F);
    CHECK(living.creature.falls());
    living.live(0.4F);
    CHECK(living.creature.position().y == doctest::Approx(floor));
}

TEST_CASE("a flyer goes round a wall by the waypoints") {
    auto kind = kind_of(64, MonsterRecord::StartsInTheAir | MonsterRecord::StaysHigh);
    kind.flying_height = 1000;
    Living living(creature_at(-200, 0), kind);
    living.target = target_at(200, 0);
    living.creature.notice();
    living.live(15.0F);
    CHECK(living.from(living.target->feet) < beside_it);
    CHECK(living.creature.position().y == doctest::Approx(living.target->feet.y + 1000.0F));
}

TEST_CASE("a creature of a kind that both walks and flies takes off and lands by its chance, or as its script says") {
    const auto kind = [](int chance) {
        auto flyer = kind_of(64, MonsterRecord::LandsAndFlies | MonsterRecord::StaysHigh);
        flyer.flying_height = 1000;
        flyer.chances.fly = static_cast<std::int8_t>(chance);
        return flyer;
    };
    Living always(creature_at(-200, 0), kind(100));
    const float floor = always.creature.position().y;
    always.live(14.5F);
    CHECK(!always.creature.flies());
    CHECK(always.creature.position().y == doctest::Approx(floor));
    CHECK(always.started() == Started{action::walk});
    always.live(2.0F);
    CHECK(always.creature.hovers());
    CHECK(always.creature.position().y == doctest::Approx(floor + 1000.0F));
    CHECK(always.started() == Started{action::walk, action::fly});
    always.live(60.0F);
    CHECK(always.creature.flies());

    // It is still in the air after a game was saved and loaded.
    const auto state = always.creature.state();
    CHECK(state.flies == true);
    Living loaded(creature_at(-200, 0), kind(0));
    loaded.creature.resume(state);
    loaded.live(1.0F);
    CHECK(loaded.creature.position().y == doctest::Approx(floor + 1000.0F));

    // Of a hundred turns of 15 seconds with a chance of 50, about half change what it does.
    Living sometimes(creature_at(-200, 0), kind(50));
    int changes = 0;
    for (int turn = 0; turn < 100; ++turn) {
        const bool flew = sometimes.creature.flies();
        sometimes.live(15.0F);
        changes += sometimes.creature.flies() != flew ? 1 : 0;
    }
    CHECK(is_near(static_cast<float>(changes), 50.0F, 20.0F));

    Living stays(creature_at(-200, 0), kind(100), ScriptBuilder().then(set_mode, {-1}).then(delay, {60000}));
    stays.live(40.0F);
    CHECK(!stays.creature.flies());

    constexpr std::uint8_t fly = 0x7C;
    Living sent_up(creature_at(-200, 0), kind(0),
                   ScriptBuilder().then(fly, {1}).then(delay, {3000}).then(fly, {0}).then(delay, {30000}));
    sent_up.live(2.0F);
    CHECK(sent_up.creature.position().y == doctest::Approx(floor + 1000.0F));
    sent_up.live(3.0F);
    CHECK(!sent_up.creature.flies());
    CHECK(sent_up.creature.position().y == doctest::Approx(floor));
}

namespace {

// A pool up to a height of -10 whose bottom is at -200, with stairs out of it from x = 200 on.
formats::LevelBsp pool() {
    return solid_level({{box({-4000, -300, -4000}, {4000, -200, 4000}), box({200, -300, -4000}, {4000, -160, 4000}),
                         box({240, -300, -4000}, {4000, -120, 4000}), box({280, -300, -4000}, {4000, -80, 4000}),
                         box({320, -300, -4000}, {4000, -40, 4000}), box({360, -300, -4000}, {4000, 0, 4000})}},
                       box({-4000, -200, -4000}, {4000, -10, 4000}));
}

MonsterRecord swimmer(std::uint32_t flags) {
    auto kind = kind_of(64, flags);
    kind.radius = 480;
    kind.height = 640;
    return kind;
}

constexpr float surface = -10.0F * units;

} // namespace

TEST_CASE("a swimmer sinks while it has nothing to do, rises to its target, and does not leave the water") {
    auto made = creature_at(-100, 0);
    made.position.y = surface - 1500.0F;
    Living living(made, swimmer(MonsterRecord::Swims), std::nullopt, {}, pool());
    living.live(2.0F);
    CHECK(is_near(living.creature.position().y, made.position.y - 1000.0F, 40.0F));
    living.live(2.0F);
    CHECK(living.creature.position().y == doctest::Approx(-199.97F * units));

    // Its target swims.
    living.target = target_at(0, 0);
    living.target->feet.y = surface - 500.0F;
    living.creature.notice();
    living.live(5.0F);
    // 0.8 of its height is under water at the surface.
    CHECK(living.creature.position().y == doctest::Approx(surface - 0.8F * 640.0F).epsilon(0.01));

    Living dead(made, swimmer(MonsterRecord::Swims), std::nullopt, {}, pool());
    dead.live(frame);
    dead.creature.die();
    dead.live(1.0F);
    CHECK(is_near(dead.creature.position().y, made.position.y - 500.0F, 40.0F));

    // Its target stands on the shore.
    living.target = target_at(600, 0);
    float farthest = 0.0F;
    while (living.now < 20.0F) {
        living.live(frame);
        const auto at = living.creature.position();
        farthest = std::max(farthest, at.x);
        CHECK(at.y + 320.0F < surface);
    }
    CHECK(farthest > 300.0F * units);
}

TEST_CASE("an amphibious creature swims to the shore and goes on on foot") {
    auto made = creature_at(-100, 0);
    made.position.y = surface - 600.0F;
    Living living(made, swimmer(MonsterRecord::Swims | MonsterRecord::Amphibious), std::nullopt, {}, pool());
    living.target = target_at(700, 0);
    living.creature.notice();
    living.live(12.0F);
    CHECK(living.from(living.target->feet) < beside_it);
    CHECK(living.creature.position().y == doctest::Approx(level::rest_before_a_plane * units));
}

TEST_CASE("a slime stays on top of the water") {
    auto made = creature_at(-100, 0);
    made.body_type = 29;
    made.position.y = surface - 2000.0F;
    Living living(made, swimmer(MonsterRecord::Swims | MonsterRecord::Amphibious), std::nullopt, {}, pool());
    living.live(3.0F);
    CHECK(is_near(living.creature.position().y, surface - 4.0F, 1.0F));
    living.target = target_at(700, 0);
    living.creature.notice();
    living.live(12.0F);
    CHECK(living.from(living.target->feet) < beside_it);
}

TEST_CASE("a dormant creature does nothing until something wakes it") {
    auto made = creature_at(-200, 0);
    made.dormant = true;
    Living living(made, kind_of(64));
    living.target = target_at(-200, 100);
    living.live(5.0F);
    CHECK(living.creature.behaviour().mode == simulation::Behaviour::dormant);
    CHECK(living.actions.empty());
    living.creature.finish(action::get_up);
    CHECK(living.creature.behaviour().mode == simulation::Behaviour::dormant);

    living.creature.wake();
    CHECK(living.creature.behaviour().has_target);
    living.live(5.0F);
    CHECK(living.creature.behaviour().mode == simulation::Behaviour::goes_about);
    CHECK(living.from(living.target->feet) < beside_it);
    // Only a dormant creature wakes.
    Living awake(creature_at(-200, 0), kind_of(64));
    awake.creature.wake();
    CHECK(!awake.creature.behaviour().has_target);
}

TEST_CASE("a creature that hides comes out of the ground when somebody is near") {
    auto made = creature_at(-1000, 300);
    made.dormant = true;
    made.hides = true;
    made.comes_out_by_itself = true;
    auto kind = kind_of(64);
    kind.radius = 500;
    kind.height = 1000;
    const float floor = made.position.y;

    Living living(made, kind);
    CHECK(living.creature.hidden());
    CHECK(living.creature.position().y == floor - 1512.0F);
    living.target = target_at(-740, 300);
    living.live(1.0F);
    CHECK(living.creature.hidden());
    // The creature need not see the player.
    living.target = target_at(-750, 300);
    living.live(1.0F);
    CHECK(!living.creature.hidden());
    CHECK(living.creature.behaviour().mode == simulation::Behaviour::waking);
    CHECK(is_near(living.creature.position().y, floor - 1512.0F + 768.0F, 30.0F));
    CHECK(living.creature.position().x == made.position.x);
    living.live(1.1F);
    CHECK(living.creature.position().y == floor);
    CHECK(living.creature.behaviour().mode == simulation::Behaviour::goes_about);
    CHECK(living.creature.behaviour().has_target);

    SUBCASE("or only when an event wakes it") {
        made.comes_out_by_itself = false;
        Living waiting(made, kind);
        waiting.target = target_at(-1000, 320);
        waiting.live(5.0F);
        CHECK(waiting.creature.hidden());
        waiting.creature.wake();
        waiting.live(2.5F);
        CHECK(waiting.creature.position().y == floor);
        CHECK(waiting.creature.behaviour().mode == simulation::Behaviour::goes_about);
    }
    SUBCASE("and from further away on the overworld") {
        const simulation::Paths paths([](const Vec3&, const auto&) { return 0.0F; });
        std::minstd_rand random;
        simulation::WorldFlags flags;
        for (const auto& [away, comes_out] : {std::pair{8200.0F, false}, {8190.0F, true}}) {
            simulation::ActingCreature creature(made, kind, 300.0F);
            const simulation::Target target{{made.position.x + away, floor, made.position.z}, {358.4F, 1648.0F}};
            creature.update(frame, {paths, simulation::overworld_level, flags, random, target});
            CHECK(creature.hidden() != comes_out);
        }
    }
}

TEST_CASE("an NPC wakes when it has got up") {
    auto made = creature_at(-200, 0);
    made.dormant = true;
    // The creature gets up once a player is within 4 cells, seen or not.
    ScriptBuilder script;
    script.then(delay, {500}).then(0x2C, {0, 4}).when(ScriptBuilder::call(0x16), 1, -1).go_to(0).then(0x5E, {78});
    const auto awake_as = [&](std::int32_t number, const ScriptBuilder& code) {
        Living living(made, kind_of(64), code, round_the_wall(), walled_level(), number);
        living.live(2.0F);
        CHECK(living.actions.empty());
        living.target = target_at(-200, 100);
        living.live(1.0F);
        REQUIRE(!living.actions.empty());
        CHECK(living.actions.front().second == 78);
        CHECK(living.creature.behaviour().mode == simulation::Behaviour::dormant);
        living.creature.finish(action::get_up);
        const auto at_once = living.creature.behaviour().mode;
        living.live(0.2F);
        return std::pair(at_once, living.creature.behaviour().mode);
    };
    using simulation::Behaviour;
    CHECK(awake_as(23, script) == std::pair(Behaviour::waking, Behaviour::goes_about));
    CHECK(awake_as(139, script) == std::pair(Behaviour::goes_about, Behaviour::goes_about));
    CHECK(awake_as(93, script) == std::pair(Behaviour::stays, Behaviour::stays));
    // It has been told to stay where it is.
    auto staying = script;
    staying.then(set_mode, {-1});
    CHECK(awake_as(23, staying) == std::pair(Behaviour::waking, Behaviour::stays));
    CHECK(awake_as(139, staying) == std::pair(Behaviour::goes_about, Behaviour::goes_about));
}

TEST_CASE("an NPC asleep gets up when it is spoken to, and one asleep without a script hears nobody") {
    auto made = creature_at(-200, 0);
    made.dormant = true;
    // The creature sleeps on until someone speaks to it; then it gets up and attacks.
    ScriptBuilder script;
    script.then(0x18, {12, 30}).then(delay, {500}).go_to(1).then(0x14).then(0x5E, {78}).then(0xFF);
    script.code.back().opcode = formats::npc_opcode_end;
    Living living(made, kind_of(64), script);
    living.live(1.0F);
    CHECK(!living.creature.speak());
    living.target = target_at(-200, 300);
    living.live(1.0F);
    CHECK(!living.creature.speak());
    living.target = target_at(-200, 200);
    living.live(1.0F);
    CHECK(living.actions.empty());
    CHECK(living.creature.speak());
    living.live(frame);
    CHECK(living.started() == Started{78});
    CHECK(living.creature.behaviour().mode == simulation::Behaviour::dormant);
    living.creature.finish(action::get_up);
    living.live(5.0F);
    CHECK(living.creature.fights());
    CHECK(living.from(living.target->feet) < beside_it);

    Living mute(made, kind_of(64));
    mute.target = living.target;
    mute.live(1.0F);
    CHECK(!mute.creature.speak());
}

TEST_CASE("a big NPC hears who speaks to it from as much further away") {
    auto kind = kind_of(0);
    const auto hears = [&] {
        Living living(creature_at(-200, 0), kind, ScriptBuilder().then(delay, {30000}));
        living.target = target_at(-200, 300);
        living.live(1.0F);
        return living.creature.speak();
    };
    CHECK(!hears());
    kind.radius = 1512;
    CHECK(hears());
}

TEST_CASE("an NPC that ignores everybody takes no target, though it was provoked") {
    Living living(creature_at(-200, 0), kind_of(0), ScriptBuilder().then(0x14).then(0x27, {1}).then(delay, {30000}));
    living.target = target_at(-200, 300);
    living.live(1.0F);
    CHECK(living.creature.behaviour().provoked);
    CHECK(!living.creature.behaviour().has_target);
}

TEST_CASE("an NPC that is not provoked goes where its script sends it before it goes to anybody") {
    Living living(creature_at(-200, 0), kind_of(64),
                  ScriptBuilder().then(0x2B).then(go_to_waypoint, {this_level, 100}).then(delay, {30000}));
    living.target = target_at(-1000, 300);
    living.live(20.0F);
    CHECK(living.from(living.paths.position(0)) <= simulation::Walk::arrival);
}

TEST_CASE("an NPC minds nobody until its script sets it on them") {
    Living calm(creature_at(-200, 0), kind_of(0), ScriptBuilder().then(delay, {100}));
    calm.target = target_at(-200, 300);
    calm.live(1.0F);
    CHECK(!calm.creature.behaviour().has_target);

    Living attacking(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(delay, {500}).then(0x14));
    attacking.target = target_at(-600, 0);
    attacking.live(0.4F);
    CHECK(!attacking.creature.fights());
    attacking.live(10.0F);
    CHECK(attacking.creature.fights());
    CHECK(attacking.from(attacking.target->feet) < beside_it);

    // A creature in stay mode only turns to the player.
    Living staying(creature_at(-200, 0), kind_of(64), ScriptBuilder().then(set_mode, {-1}).then(0x14));
    staying.target = target_at(-600, 0);
    staying.live(5.0F);
    CHECK(staying.creature.position() == creature_at(-200, 0).position);
    CHECK(staying.creature.heading() == doctest::Approx(768.0F));
}

TEST_CASE("an NPC that is not provoked goes up to whom it wants to talk to") {
    Living living(creature_at(-1000, 300), kind_of(64), ScriptBuilder().then(0x2B).then(delay, {30000}));
    living.target = target_at(-200, 300);
    living.live(20.0F);
    CHECK(living.creature.behaviour().has_target);
    CHECK(!living.creature.fights());
    CHECK(is_near(living.from(living.target->feet), 2560.0F, 60.0F));
    CHECK(living.started() == Started{action::run, action::stand});
}

TEST_CASE("a monster takes its bow for whom it cannot strike, shoots from where it stands, and takes its blade again "
          "for one that comes near") {
    constexpr std::size_t result = 10;
    constexpr std::size_t shot = 61;
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    made.reach = 1536.0F;
    Living living(made, kind_of(64));
    living.creature.set_melee_attack({{}, 1.5F});
    living.creature.set_ranged_attack({rules::shot_of(0, false), 2560.0F, 16384.0F, 2.0F});
    living.target = target_at(-200, 300);
    CHECK(!living.creature.holds_ranged());

    // Each time the arrow comes to its hand half a second into the shot and leaves at 0.933 seconds.
    std::vector<float> shown;
    std::vector<float> left;
    const auto live = [&](float seconds) {
        for (const float until = living.now + seconds; living.now < until;) {
            const bool had = living.creature.holds_missile();
            living.live(frame / 2.0F);
            if (living.creature.holds_missile() && !had) {
                shown.push_back(living.now);
            }
            if (living.creature.take_shot()) {
                left.push_back(living.now);
            }
        }
    };
    live(5.3F);
    CHECK(living.creature.holds_ranged());
    CHECK(living.from(made.position) < 100.0F);
    std::vector<float> starts;
    for (const auto& [time, number] : living.actions) {
        if (number == shot) {
            starts.push_back(time);
        }
    }
    REQUIRE(starts.size() == 3);
    REQUIRE(left.size() == starts.size());
    REQUIRE(shown.size() == starts.size());
    for (std::size_t i = 0; i < starts.size(); ++i) {
        CHECK(is_near(shown[i] - starts[i], 0.5F, 3.0F * frame));
        CHECK(is_near(left[i] - starts[i], 0.933F, 3.0F * frame));
        CHECK((i == 0 || is_near(starts[i] - starts[i - 1], 2.0F, 2.0F * frame)));
    }
    CHECK(!living.creature.holds_missile());

    SUBCASE("a stagger does not keep the arrow in its hand") {
        live(2.0F - (living.now - starts.back()) + 0.6F);
        REQUIRE(living.creature.holds_missile());
        living.creature.stagger(1.0F);
        live(0.5F);
        CHECK(left.size() == 4);
    }
    SUBCASE("its death does") {
        live(2.0F - (living.now - starts.back()) + 0.6F);
        REQUIRE(living.creature.holds_missile());
        living.creature.die();
        live(1.0F);
        CHECK(left.size() == 3);
    }
    SUBCASE("nearer than its bow shoots, it goes up to its target with its blade") {
        const auto at = living.creature.position();
        living.target->feet = {at.x + 2200.0F, at.y, at.z};
        living.actions.clear();
        live(6.0F);
        CHECK(!living.creature.holds_ranged());
        CHECK(living.from(living.target->feet) < 1700.0F);
        CHECK(std::ranges::count(living.started(), result) > 0);
        CHECK(std::ranges::count(living.started(), shot) == 0);
        CHECK(left.size() == 3);
    }
    SUBCASE("it does not shoot at one behind a wall") {
        living.target = target_at(200, 0);
        living.actions.clear();
        live(1.5F);
        CHECK(std::ranges::count(living.started(), shot) == 0);
    }
}

TEST_CASE("a monster with nothing but a weapon to throw has it in its hand from when its target comes in range") {
    auto made = creature_at(-1000, 300);
    made.heading = 256.0F;
    Living living(made, kind_of(0));
    living.creature.set_ranged_attack({rules::shot_of(61, true), 0.0F, 8000.0F, 7.0F});
    living.target = target_at(-200, 300);
    living.live(3.0F);
    CHECK(!living.creature.holds_ranged());
    CHECK(!living.creature.holds_missile());
    CHECK(living.actions.empty());

    living.target = target_at(-600, 300);
    living.live(frame);
    CHECK(living.creature.holds_ranged());
    CHECK(living.creature.holds_missile());
    int thrown = 0;
    float empty_for = 0.0F;
    for (int i = 0; i < 300; ++i) {
        living.live(frame);
        thrown += living.creature.take_shot() ? 1 : 0;
        empty_for += thrown == 1 && !living.creature.holds_missile() ? frame : 0.0F;
    }
    // The next one comes to its hand 2.75 seconds into the throw, 1.02 seconds after the first left.
    CHECK(thrown == 2);
    CHECK(living.started().front() == 60);
    CHECK(is_near(empty_for, 2.75F - 1.73F, 2.0F * frame));
    // It keeps the weapon when its target is out of range again.
    living.target = target_at(-200, 300);
    living.live(1.0F);
    CHECK(living.creature.holds_ranged());
}

TEST_CASE("while an NPC talks with the player the creatures stand, but an NPC that no player is linked to") {
    constexpr std::uint8_t set_bit = 0x69;
    const auto start = creature_at(-200, 0).position;
    // A creature without a script comes at the player, once the talk is over.
    Living living(creature_at(-200, 0), kind_of(64));
    living.target = target_at(-200, 300);
    living.target->talks = true;
    living.live(5.0F);
    CHECK(living.creature.position() == start);
    living.target->talks = false;
    living.live(5.0F);
    CHECK(living.creature.position() != start);

    // The script greets the player, who is linked to the NPC from then on. Bit 1 has the NPC go on.
    for (const bool goes_on : {false, true}) {
        CAPTURE(goes_on);
        ScriptBuilder script;
        script.then(set_bit, {1, goes_on ? 1 : 0}).then(go_to_waypoint, {this_level, 103});
        Living greeted(creature_at(-200, 0), kind_of(64), script);
        greeted.target = target_at(-200, 200);
        greeted.target->talks = true;
        greeted.live(5.0F);
        CHECK((greeted.creature.position() != start) == goes_on);
    }
    // The player is too far to be greeted, and the talk is with somebody else.
    ScriptBuilder script;
    script.then(0x3D, {100}).then(go_to_waypoint, {this_level, 103});
    Living apart(creature_at(-200, 0), kind_of(64), script);
    apart.target = target_at(-200, 200);
    apart.target->talks = true;
    apart.live(5.0F);
    CHECK(apart.creature.position() != start);
}
