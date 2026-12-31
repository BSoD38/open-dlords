#include "solid_level.h"

#include "engine/level/floor.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/party_member.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

using namespace odl;
using formats::Vec3;
using simulation::PartyMovement;
using simulation::Steering;
using Motion = PartyMovement::Motion;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float rest = level::rest_before_a_plane * units;
constexpr float frame = 1.0F / 60.0F;
constexpr float height = 1648.0F;

const Planes ground = box({-4000, -64, -4000}, {4000, 0, 4000});

struct World {
    explicit World(const std::vector<Planes>& solids, const std::optional<Planes>& water = std::nullopt)
        : bsp(solid_level({solids}, water)) {}

    PartyMovement member_at(const Vec3& feet, float heading = 0.0F) const {
        return {feet, heading, simulation::target_at(feet).body};
    }

    formats::LevelBsp bsp;
    simulation::Obstacles obstacles;
    simulation::Paths paths{bsp, {}, obstacles};
};

void run(PartyMovement& member, const Steering& steering, const simulation::Paths& paths, float seconds,
         float each = frame) {
    for (float left = seconds; left > each / 2.0F; left -= each) {
        member.update(each, steering, paths);
    }
}

float speed_over_a_second(PartyMovement member, const Steering& steering, const simulation::Paths& paths) {
    run(member, steering, paths, 2.0F);
    const auto from = member.feet();
    run(member, steering, paths, 1.0F);
    return length(member.feet() - from);
}

Steering forward(bool runs = false) {
    Steering steering;
    steering.forward = true;
    steering.runs = runs;
    return steering;
}

struct Flight {
    float highest = 0;
    float seconds = 0;
    float covered = 0;
};

Flight jump(PartyMovement& member, Steering steering, const simulation::Paths& paths) {
    const auto from = member.feet();
    Flight flight;
    steering.jumps = true;
    do {
        member.update(frame, steering, paths);
        steering.jumps = false;
        flight.highest = std::max(flight.highest, member.feet().y - from.y);
        flight.seconds += frame;
    } while (member.in_the_air() && flight.seconds < 5.0F);
    flight.covered = std::hypot(member.feet().x - from.x, member.feet().z - from.z);
    return flight;
}

} // namespace

TEST_CASE("a member of the party goes as fast as in the game, whichever way it faces") {
    const World world({ground});
    const auto member = world.member_at({0, rest, 0});
    Steering steering;
    CHECK(speed_over_a_second(member, steering, world.paths) == 0.0F);
    CHECK(speed_over_a_second(member, forward(), world.paths) == doctest::Approx(2688.0F).epsilon(0.01));
    CHECK(speed_over_a_second(member, forward(true), world.paths) == doctest::Approx(4704.0F).epsilon(0.01));
    steering.back = true;
    steering.runs = true;
    CHECK(speed_over_a_second(member, steering, world.paths) == doctest::Approx(1056.0F).epsilon(0.01));
    steering = {};
    steering.left = true;
    CHECK(speed_over_a_second(member, steering, world.paths) == doctest::Approx(1650.0F).epsilon(0.01));
    steering.forward = true;
    CHECK(speed_over_a_second(member, steering, world.paths) ==
          doctest::Approx(std::hypot(2688.0F, 750.0F)).epsilon(0.003));

    // A quarter of a turn to the right it faces along x, and its left is along z.
    auto turned = member;
    steering = {};
    steering.turn = 256.0F;
    turned.update(frame, steering, world.paths);
    CHECK(turned.heading() == 256.0F);
    auto ahead = turned;
    run(ahead, forward(), world.paths, 0.5F);
    CHECK(ahead.feet().x > 500.0F);
    CHECK(std::abs(ahead.feet().z) < 1.0F);
    steering = {};
    steering.left = true;
    run(turned, steering, world.paths, 0.5F);
    CHECK(turned.feet().z > 300.0F);
    CHECK(std::abs(turned.feet().x) < 1.0F);
}

TEST_CASE("the body of a member turns to the side that it goes to") {
    const World world({ground});
    auto member = world.member_at({0, rest, 0});
    auto steering = forward(true);
    steering.right = true;
    run(member, steering, world.paths, 0.1F);
    CHECK(member.body_turn() == doctest::Approx(25.6F));
    run(member, steering, world.paths, 1.0F);
    CHECK(member.body_turn() == 48.0F);
    CHECK(member.heading() == 0.0F);
    steering.right = false;
    steering.left = true;
    run(member, steering, world.paths, 1.0F);
    CHECK(member.body_turn() == -48.0F);

    // Going back, the body turns the other way and further. It does not turn when the member only sidesteps.
    steering.forward = false;
    steering.back = true;
    run(member, steering, world.paths, 1.0F);
    CHECK(member.body_turn() == 64.0F);
    steering.back = false;
    run(member, steering, world.paths, 1.0F);
    CHECK(member.body_turn() == 0.0F);

    // The body does not turn in the air either.
    steering = forward(true);
    steering.right = true;
    run(member, steering, world.paths, 1.0F);
    steering.jumps = true;
    member.update(frame, steering, world.paths);
    steering.jumps = false;
    run(member, steering, world.paths, 0.25F);
    REQUIRE(member.in_the_air());
    CHECK(member.body_turn() == 0.0F);
}

TEST_CASE("a member that is to run diagonally goes at 45 degrees, and steps aside and back as before") {
    const World world({ground});
    auto steering = forward(true);
    steering.right = true;
    steering.runs_diagonally = true;
    auto member = world.member_at({0, rest, 0});
    run(member, steering, world.paths, 0.1F);
    CHECK(member.body_turn() > 64.0F);
    CHECK(member.body_turn() < 128.0F);
    run(member, steering, world.paths, 1.9F);
    const auto from = member.feet();
    run(member, steering, world.paths, 1.0F);
    const auto by = member.feet() - from;
    CHECK(by.x == doctest::Approx(by.z).epsilon(0.001));
    CHECK(by.x > 0.0F);
    CHECK(length(by) == doctest::Approx(0.9F * 4704.0F).epsilon(0.003));
    CHECK(member.body_turn() == 128.0F);
    CHECK(member.motion() == Motion::Runs);
    steering.runs = false;
    CHECK(speed_over_a_second(member, steering, world.paths) == doctest::Approx(0.9F * 2688.0F).epsilon(0.003));

    steering.forward = false;
    CHECK(speed_over_a_second(member, steering, world.paths) == doctest::Approx(1650.0F).epsilon(0.003));
    run(member, steering, world.paths, 1.0F);
    CHECK(member.body_turn() == 0.0F);
    CHECK(member.motion() == Motion::StepsRight);

    steering.back = true;
    CHECK(speed_over_a_second(member, steering, world.paths) ==
          doctest::Approx(std::hypot(1056.0F, 750.0F)).epsilon(0.003));
    run(member, steering, world.paths, 1.0F);
    CHECK(member.body_turn() == -64.0F);
}

TEST_CASE("how a member moves does not hang on the frame rate") {
    const World world({ground, box({100, 0, -4000}, {4000, 30, 4000})});
    std::vector<Vec3> ends;
    for (const float each : {1.0F / 30.0F, 1.0F / 60.0F, 1.0F / 240.0F}) {
        auto member = world.member_at({0, rest, 0}, 200.0F);
        run(member, forward(true), world.paths, 1.0F, each);
        auto steering = forward(true);
        steering.jumps = true;
        member.update(each, steering, world.paths);
        run(member, forward(true), world.paths, 2.0F, each);
        ends.push_back(member.feet());
    }
    CHECK(length(ends[0] - ends[1]) < 120.0F);
    CHECK(length(ends[2] - ends[1]) < 120.0F);
}

TEST_CASE("jumps rise, last and carry as in the game") {
    const World world({ground});
    auto member = world.member_at({0, rest, 0});
    const auto standing = jump(member, {}, world.paths);
    CHECK(standing.highest == doctest::Approx(754.0F).epsilon(0.02));
    CHECK(standing.seconds == doctest::Approx(0.77F).epsilon(0.04));
    CHECK(standing.covered > 500.0F);

    run(member, forward(true), world.paths, 2.0F);
    const auto running = jump(member, forward(true), world.paths);
    CHECK(running.highest == doctest::Approx(1169.0F).epsilon(0.02));
    CHECK(running.seconds == doctest::Approx(0.95F).epsilon(0.04));
    CHECK(running.covered > 2.0F * standing.covered);
    CHECK(member.landed_after());
}

TEST_CASE("a member does not turn while it jumps, and does not jump again before it is down") {
    const World world({ground});
    auto member = world.member_at({0, rest, 0});
    Steering steering;
    steering.jumps = true;
    member.update(frame, steering, world.paths);
    CHECK(member.motion() == Motion::Jumps);
    run(member, {}, world.paths, 0.25F);
    const float high = member.feet().y;
    steering.turn = 100.0F;
    steering.pitch = 1000.0F;
    member.update(frame, steering, world.paths);
    CHECK(member.heading() == 0.0F);
    CHECK(member.pitch() == PartyMovement::max_pitch);
    CHECK(member.feet().y - high < 30.0F);
}

TEST_CASE("a push throws a member back until a wall or its own end stops it, on top of where it goes") {
    const World world({ground, box({-4000, 0, -400}, {4000, 200, -300})});
    const Vec3 start{0, rest, 0};
    const auto pushed_by = [&](const Vec3& push, float each, const Steering& steering = {}) {
        auto member = world.member_at(start);
        member.push(push);
        run(member, steering, world.paths, 3.0F, each);
        return member.feet();
    };
    // The push carries the member half of the speed it loses before it stops at 480.
    constexpr float distance = (3360.0F - 480.0F) / 2.0F;
    CHECK(pushed_by({3360, 0, 0}, frame).x == doctest::Approx(distance).epsilon(0.02));
    CHECK(pushed_by({3360, 0, 0}, 1.0F / 200.0F).x == doctest::Approx(distance).epsilon(0.02));
    // The vertical part of a push is lost.
    CHECK(pushed_by({3360, 2000, 0}, frame) == pushed_by({3360, 0, 0}, frame));
    // Pushes at the same time add up, to at most 8192.
    auto twice = world.member_at(start);
    twice.push({3360, 0, 0});
    twice.push({3360, 0, 0});
    twice.push({3360, 0, 0});
    run(twice, {}, world.paths, 3.0F);
    CHECK(twice.feet().x == doctest::Approx((8192.0F - 480.0F) / 2.0F).epsilon(0.02));

    const auto at_the_wall = pushed_by({0, 0, -20000}, frame);
    CHECK(at_the_wall.z < 0.0F);
    CHECK(at_the_wall.z > -300.0F * units);
    const auto on_its_way = pushed_by({3360, 0, 0}, frame, forward());
    CHECK(on_its_way.x == doctest::Approx(distance).epsilon(0.02));
    CHECK(on_its_way.z > 7000.0F);

    // It stands while it is pushed.
    auto member = world.member_at(start);
    member.push({3360, 0, 0});
    run(member, {}, world.paths, 0.2F);
    CHECK(member.feet().x > 400.0F);
    CHECK(member.motion() == Motion::Stands);
}

TEST_CASE("a ceiling ends a jump") {
    const World world({ground, box({-4000, 120, -4000}, {4000, 200, 4000})});
    auto member = world.member_at({0, rest, 0});
    const auto cut_short = jump(member, {}, world.paths);
    CHECK(cut_short.highest == doctest::Approx(120.0F * units - height - 2.0F * rest).epsilon(0.02));
    CHECK(cut_short.seconds < 0.6F);
    CHECK(member.feet().y == doctest::Approx(rest));
}

TEST_CASE("a member goes up and down steps, and falls off what is higher") {
    const World world({ground, box({20, 0, -4000}, {60, 40, 4000}), box({60, 0, -4000}, {400, 80, 4000})});
    auto member = world.member_at({0, rest, 0}, 256.0F);
    float max_behind = 0.0F;
    for (int i = 0; i < 60; ++i) {
        member.update(frame, forward(), world.paths);
        max_behind = std::max(max_behind, member.feet().y - member.drawn_feet().y);
    }
    CHECK(member.feet().y == doctest::Approx(80 * units + rest));
    CHECK(member.motion() == Motion::Walks);
    CHECK(max_behind > 100.0F);
    CHECK(max_behind <= 192.0F);
    member.update(frame, {}, world.paths);
    run(member, {}, world.paths, 1.0F);
    CHECK(member.drawn_feet() == member.feet());
    CHECK(member.motion() == Motion::Stands);

    std::vector<Motion> seen;
    std::optional<float> fallen;
    for (int i = 0; i < 180; ++i) {
        member.update(frame, forward(), world.paths);
        if (seen.empty() || seen.back() != member.motion()) {
            seen.push_back(member.motion());
        }
        fallen = member.landed_after() ? member.landed_after() : fallen;
    }
    CHECK(seen == std::vector{Motion::Walks, Motion::Falls, Motion::Walks});
    REQUIRE(fallen);
    CHECK(*fallen == doctest::Approx(80.0F * units));
    CHECK(member.feet().y == doctest::Approx(rest));
}

TEST_CASE("a member keeps to a slope at its own pace, and slides down one that is too steep") {
    const auto ramp = [](float degrees) {
        const float angle = degrees * 3.14159265F / 180.0F;
        return Planes{{{-std::sin(angle), std::cos(angle), 0}, 0.0F, 3}, {{0, -1, 0}, 64, 4}, {{1, 0, 0}, 3000, 0}};
    };
    const World gentle({ground, ramp(30.0F)});
    auto member = gentle.member_at({16, 16, 0}, 256.0F);
    run(member, forward(), gentle.paths, 1.0F);
    const auto from = member.feet();
    run(member, forward(), gentle.paths, 0.5F);
    CHECK(length(member.feet() - from) == doctest::Approx(1344.0F).epsilon(0.02));
    CHECK(member.feet().y > 1000.0F);
    // Down again: it never leaves the ground.
    Steering turn;
    turn.turn = 512.0F;
    member.update(frame, turn, gentle.paths);
    for (int i = 0; i < 60; ++i) {
        member.update(frame, forward(true), gentle.paths);
        CHECK(!member.in_the_air());
    }
    run(member, {}, gentle.paths, 2.0F);
    const auto stands = member.feet();
    run(member, {}, gentle.paths, 1.0F);
    CHECK(member.feet() == stands);

    const World steep({ground, ramp(55.0F)});
    auto slips = steep.member_at({100 * units, 150 * units, 0}, 256.0F);
    run(slips, {}, steep.paths, 3.0F);
    CHECK(slips.feet().y == doctest::Approx(rest));
    CHECK(slips.feet().x < 0.0F);
}

TEST_CASE("a member swims with its head over the water, dives where it looks and wades out") {
    const World world({box({-4000, -1000, -4000}, {4000, -900, 4000}), box({200, -1000, -4000}, {4000, 0, 4000})},
                      box({-4000, -900, -4000}, {200, -10, 4000}));
    auto member = world.member_at({0, 0, 0}, 256.0F);
    run(member, {}, world.paths, 4.0F);
    CHECK(member.swims());
    CHECK(member.motion() == Motion::Stands);
    const float floats_at = -10.0F * units - 0.8F * height;
    CHECK(member.feet().y == doctest::Approx(floats_at).epsilon(0.02));

    auto diver = member;
    Steering down = forward();
    down.pitch = 500.0F;
    diver.update(frame, down, world.paths);
    down.pitch = 0.0F;
    run(diver, down, world.paths, 1.0F);
    CHECK(diver.motion() == Motion::Swims);
    CHECK(diver.feet().y < floats_at - 800.0F);
    CHECK(speed_over_a_second(world.member_at({-3000 * units, floats_at, 0}, 256.0F), forward(), world.paths) ==
          doctest::Approx(2688.0F * 0.66F).epsilon(0.05));

    // The shore is too high to step onto: a jump in the water lifts it far enough.
    run(member, forward(), world.paths, 3.0F);
    CHECK(member.swims());
    for (int i = 0; i < 5 && member.feet().y < 0.0F; ++i) {
        auto steering = forward();
        steering.jumps = true;
        member.update(frame, steering, world.paths);
        run(member, forward(), world.paths, 1.0F);
    }
    CHECK(!member.swims());
    CHECK(member.feet().y == doctest::Approx(rest));
}

TEST_CASE("a member stays at the surface until it looks far down, and then keeps its depth while it swims") {
    const World lake({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, 0, 4000}));
    const auto looks = [](float pitch) {
        Steering steering = forward();
        steering.pitch = pitch - 60.0F;
        return steering;
    };
    const float floats_at = -0.8F * height;
    for (const float pitch : {60.0F, 130.0F}) {
        CAPTURE(pitch);
        auto swimmer = lake.member_at({0, floats_at, 0});
        swimmer.update(frame, looks(pitch), lake.paths);
        run(swimmer, forward(), lake.paths, 5.0F);
        CHECK(swimmer.feet().y == doctest::Approx(floats_at).epsilon(0.001));
        CHECK(swimmer.tilt() == 0.0F);
    }
    auto diver = lake.member_at({0, floats_at, 0});
    diver.update(frame, looks(200.0F), lake.paths);
    run(diver, forward(), lake.paths, 2.0F);
    CHECK(diver.feet().y < -height);

    Steering levels_out = forward();
    levels_out.pitch = -200.0F;
    diver.update(frame, levels_out, lake.paths);
    const float deep = diver.feet().y;
    run(diver, forward(), lake.paths, 2.0F);
    CHECK(diver.pitch() == 0.0F);
    CHECK(diver.feet().y == doctest::Approx(deep));

    Steering looks_up = forward();
    looks_up.pitch = -192.0F;
    diver.update(frame, looks_up, lake.paths);
    run(diver, forward(), lake.paths, 10.0F);
    CHECK(diver.feet().y == doctest::Approx(floats_at).epsilon(0.001));
}

TEST_CASE("the body of a member under water leans to where it looks") {
    const World lake({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, 0, 4000}));
    const auto tilt_at = [&](float pitch, Steering steering) {
        auto member = lake.member_at({0, -400.0F * units, 0});
        auto looks = steering;
        looks.pitch = pitch - 60.0F;
        member.update(frame, looks, lake.paths);
        CHECK(std::abs(member.tilt()) <= 256.0F * frame * 1.001F);
        run(member, steering, lake.paths, 1.0F);
        return member.tilt();
    };
    CHECK(tilt_at(0.0F, forward()) == 64.0F);
    CHECK(tilt_at(100.0F, forward()) == 164.0F);
    CHECK(tilt_at(224.0F, forward()) == doctest::Approx(256.0F));
    CHECK(tilt_at(-150.0F, forward()) == 0.0F);
    CHECK(tilt_at(100.0F, {}) == 0.0F);

    Steering hovers;
    hovers.tilts_under_water = true;
    CHECK(tilt_at(100.0F, hovers) == 100.0F);
    CHECK(tilt_at(-150.0F, hovers) == -150.0F);

    data::ActionTable table;
    simulation::PartyMember swimmer(30, {0, -400.0F * units, 0}, 256.0F, table);
    CHECK(swimmer.drawn().pitch == 0.0F);
    Steering down = forward();
    down.pitch = 500.0F;
    swimmer.movement.update(frame, down, lake.paths);
    run(swimmer.movement, forward(), lake.paths, 1.5F);
    const auto feet = swimmer.movement.feet();
    const auto drawn = swimmer.drawn();
    CHECK(drawn.pitch == doctest::Approx(256.0F));
    CHECK(drawn.position.x == doctest::Approx(feet.x - height));
    CHECK(drawn.position.y == doctest::Approx(feet.y + height));
    CHECK(drawn.position.z == doctest::Approx(feet.z).epsilon(0.01));
}

TEST_CASE("a member does not run in water, however deep, and jumps from it as from a walk") {
    const auto lake = [](float bottom) {
        return World({box({-4000, bottom - 100.0F, -4000}, {4000, bottom, 4000})},
                     box({-4000, bottom, -4000}, {4000, 0, 4000}));
    };
    const World shallow = lake(-30.0F);
    auto member = shallow.member_at({0, -30.0F * units + rest, 0});
    CHECK(speed_over_a_second(member, forward(true), shallow.paths) == doctest::Approx(2688.0F).epsilon(0.003));
    run(member, forward(true), shallow.paths, 1.0F);
    CHECK(member.wades());
    CHECK(member.motion() == Motion::Walks);
    CHECK(jump(member, forward(true), shallow.paths).highest == doctest::Approx(754.0F).epsilon(0.02));

    const World deep = lake(-1000.0F);
    auto swimmer = deep.member_at({0, -0.8F * height, 0});
    CHECK(speed_over_a_second(swimmer, forward(true), deep.paths) == doctest::Approx(2688.0F * 0.66F).epsilon(0.05));
    run(swimmer, forward(true), deep.paths, 1.0F);
    CHECK(!swimmer.wades());

    // It runs again once it is out.
    const World shore({box({-4000, -100, -4000}, {4000, -10, 4000}), box({-4000, -100, 200}, {4000, 0, 4000})},
                      box({-4000, -10, -4000}, {4000, -2, 200}));
    auto leaves = shore.member_at({0, -10.0F * units + rest, 0});
    run(leaves, forward(true), shore.paths, 0.5F);
    CHECK(leaves.motion() == Motion::Walks);
    run(leaves, forward(true), shore.paths, 2.5F);
    CHECK(!leaves.wades());
    CHECK(leaves.motion() == Motion::Runs);
}

TEST_CASE("one that is under water sinks, and one in lava stands on it") {
    World world({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, -10, 4000}));
    auto diver = world.member_at({0, -400.0F * units, 0});
    Steering levelled;
    levelled.pitch = -60.0F;
    diver.update(frame, levelled, world.paths);
    const float high = diver.feet().y;
    run(diver, {}, world.paths, 1.0F);
    CHECK(diver.feet().y == doctest::Approx(high - 500.0F).epsilon(0.01));

    world.bsp.leaves[1].contents = -5;
    auto member = world.member_at({0, 0, 0});
    run(member, {}, world.paths, 2.0F);
    CHECK(!member.swims());
    CHECK(member.feet().y >= -10.0F * units);
    CHECK(member.feet().y < 0.0F);
}

TEST_CASE("one just over the ground can still jump, and one that falls out of the level is put back") {
    const World world({box({-4000, -64, -4000}, {0, 0, 4000})});
    for (const float height_over_ground : {200.0F, 900.0F}) {
        auto member = world.member_at({-100 * units, height_over_ground, 0});
        member.update(frame, {}, world.paths);
        CHECK(member.in_the_air());
        Steering jumps;
        jumps.jumps = true;
        member.update(frame, jumps, world.paths);
        CHECK((member.motion() == Motion::Jumps) == (height_over_ground < 256.0F));
    }
    auto member = world.member_at({-20 * units, rest, 0}, 256.0F);
    float lowest = 0.0F;
    for (int i = 0; i < 240; ++i) {
        member.update(frame, forward(), world.paths);
        lowest = std::min(lowest, member.feet().y);
        if (lowest < -60000.0F && member.feet().y > -100.0F) {
            break;
        }
    }
    CHECK(lowest < -60000.0F);
    CHECK(member.feet().y == doctest::Approx(rest));
    CHECK(member.feet().x <= 0.0F);
}

TEST_CASE("a member walks round a creature that stands in its way, and is pushed by one that comes") {
    World world({ground});
    const auto body = simulation::target_at({}).body;
    world.obstacles.set_creature(8, body, {2000, rest, 60});
    auto member = world.member_at({0, rest, 0}, 256.0F);
    float nearest = 1.0e9F;
    for (int i = 0; i < 120; ++i) {
        member.update(frame, forward(), world.paths);
        nearest = std::min(nearest, std::hypot(member.feet().x - 2000.0F, member.feet().z - 60.0F));
    }
    CHECK(nearest > 2.0F * body.radius - 1.0F);
    CHECK(member.feet().x > 3000.0F);

    auto stands = world.member_at({0, rest, 0});
    world.obstacles.set_creature(8, body, {-600, rest, 0});
    stands.update(frame, {}, world.paths);
    CHECK(stands.feet().x == doctest::Approx(2.0F * body.radius - 600.0F));
}

TEST_CASE("a member gets about on the overworld, and no further than its edge") {
    const simulation::Paths paths([](const Vec3& feet, const simulation::Obstacles&) { return feet.x * 0.5F; },
                                  [](const Vec3& place) { return place.z > 50000.0F && place.y < 40000.0F; });
    PartyMovement member({20000, 10000, 20000}, 256.0F, simulation::target_at({}).body);
    run(member, forward(), paths, 1.0F);
    CHECK(member.feet().y == doctest::Approx(member.feet().x * 0.5F));
    CHECK(member.motion() == Motion::Walks);
    PartyMovement at_the_edge({1000, 500, 20000}, 768.0F, simulation::target_at({}).body);
    run(at_the_edge, forward(), paths, 2.0F);
    CHECK(at_the_edge.feet().x == 256.0F);
    PartyMovement in_the_lake({20000, 10000, 60000}, 0.0F, simulation::target_at({}).body);
    run(in_the_lake, {}, paths, 1.0F);
    CHECK(in_the_lake.swims());
}

TEST_CASE("a member swings in the combo of its weapon stance, and each hit lands after its time") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    namespace action = level::creature_action;
    constexpr float wait = 0.5F;
    data::ActionTable table;
    table.actions.resize(200);
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::jump].plays = {{PlaybackMode::Loop, 7, 7, std::nullopt, 0.0F, 0.0F}};
    table.actions[101].plays = {{PlaybackMode::Overlay, 175, 175, std::nullopt, 0.0F, 0.0F}};
    table.actions[102].plays = {{PlaybackMode::Overlay, 176, 176, std::nullopt, 0.0F, 0.0F}};
    table.actions[103].plays = {{PlaybackMode::Overlay, 177, 177, std::nullopt, 0.0F, 0.0F}};
    const World world({ground});
    model::AnimationSet set;
    for (const std::uint8_t number : std::array<std::uint8_t, 5>{0, 7, 175, 176, 177}) {
        set.animations[number].duration = 0.5F;
    }
    struct Swung {
        int animation = 0;
        float lands_after = 0;
        float more_reach = 0;
    };
    // Each of `clicks` is the seconds before a click. Returns the swing that each click starts, or nothing while the
    // member is not ready.
    const auto fight = [&](float attack_speed, std::vector<float> clicks, bool jumps = false, std::uint8_t style = 0) {
        simulation::PartyMember member(30, {0, rest, 0}, 0.0F, table, style);
        CHECK(member.style() == style);
        CHECK(member.animations().contains(175));
        CHECK(member.animations().contains(176));
        CHECK(member.animations().contains(177) == (style != 0));
        double now = 0.0;
        member.start(set, now);
        std::vector<std::optional<Swung>> swung;
        for (const float seconds : clicks) {
            Steering steering;
            steering.jumps = jumps;
            for (float left = seconds; left > frame / 2.0F; left -= frame) {
                now += frame;
                member.update(frame, now, std::exchange(steering, {}), world.paths);
                member.take_hit();
            }
            member.strike(wait, attack_speed);
            now += frame;
            member.update(frame, now, {}, world.paths);
            const auto* over = member.playing().find(model::Playback::Role::Overlay);
            if (over == nullptr || over->started < now - frame / 2.0) {
                swung.emplace_back();
                continue;
            }
            auto ahead = member;
            float after = frame;
            auto landing = ahead.take_hit();
            for (double then = now; !landing; after += frame, landing = ahead.take_hit()) {
                REQUIRE(after < 2.0F);
                ahead.update(frame, then += frame, {}, world.paths);
            }
            swung.push_back(Swung{over->number, after, landing->bonus.more_reach});
        }
        return swung;
    };
    const auto is = [](const std::optional<Swung>& swung, int animation, float lands_after, float more_reach) {
        return swung && swung->animation == animation && swung->more_reach == more_reach &&
               std::abs(swung->lands_after - lands_after) <= 2.0F * frame;
    };
    // The first swing keeps the member busy for 0.8 seconds. A click in the 0.3 seconds after that gives the second
    // swing, and a later click gives the first again.
    auto swung = fight(1.0F, {0.1F, 0.4F, 0.5F, 0.3F, 0.4F, 1.3F});
    REQUIRE(swung.size() == 6);
    CHECK(is(swung[0], 175, 0.65F, 256.0F));
    CHECK(!swung[1]);
    CHECK(is(swung[2], 176, 0.5F, 0.0F));
    // The second swing keeps the member busy only for the attack delay.
    CHECK(!swung[3]);
    CHECK(is(swung[4], 175, 0.65F, 256.0F));
    CHECK(is(swung[5], 175, 0.65F, 256.0F));

    // Swinging twice as fast does not shorten the attack delay.
    swung = fight(2.0F, {0.1F, 0.3F, 0.2F});
    CHECK(is(swung[0], 175, 0.325F, 256.0F));
    CHECK(!swung[1]);
    CHECK(is(swung[2], 176, 0.25F, 0.0F));

    CHECK(!fight(1.0F, {0.1F}, true)[0]);

    // With a weapon in one hand the combo has three swings, each of which keeps the member busy for less than the
    // attack delay. A click after 0.4 seconds continues the combo, and after the third swing the member waits as
    // after the first.
    swung = fight(1.0F, {0.1F, 0.3F, 0.15F, 0.45F, 0.45F, 0.2F}, false, 1);
    REQUIRE(swung.size() == 6);
    CHECK(is(swung[0], 175, 0.43F, 256.0F));
    CHECK(!swung[1]);
    CHECK(is(swung[2], 176, 0.36F, 0.0F));
    CHECK(is(swung[3], 177, 0.33F, 0.0F));
    CHECK(!swung[4]);
    CHECK(is(swung[5], 175, 0.43F, 256.0F));
}

TEST_CASE("the move that ends a combo roots a member and lands more than once, and the Steam release starts it on "
          "a held button") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    namespace action = level::creature_action;
    constexpr float wait = 0.5F;
    constexpr std::uint8_t one_weapon = 1;
    constexpr std::uint8_t pair = 3;
    data::ActionTable table;
    table.actions.resize(200);
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    table.actions[101].plays = {{PlaybackMode::Overlay, 175, 175, std::nullopt, 0.0F, 0.0F}};
    table.actions[102].plays = {{PlaybackMode::Overlay, 176, 176, std::nullopt, 0.0F, 0.0F}};
    table.actions[121].plays = {{PlaybackMode::Overlay, 178, 178, std::nullopt, 0.0F, 0.0F}};
    const World world({ground});
    model::AnimationSet set;
    for (const std::uint8_t number : std::array<std::uint8_t, 4>{0, 175, 176, 178}) {
        set.animations[number].duration = 0.5F;
    }
    double now = 0.0;
    const auto live = [&](simulation::PartyMember& member, float seconds, const Steering& steering = {}) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            member.update(frame, now, steering, world.paths);
        }
    };
    const auto made = [&](std::uint8_t style) {
        simulation::PartyMember member(30, {0, rest, 0}, 0.0F, table, style);
        member.start(set, now);
        live(member, 0.1F);
        return member;
    };
    const auto shown_by = [](const simulation::PartyMember& member) {
        const auto* over = member.playing().find(model::Playback::Role::Overlay);
        return over != nullptr ? over->number : -1;
    };
    const rules::MemberAttacker skilled{.steam_version = true, .skilled = true};
    Steering holds;
    holds.holds_strike = true;

    SUBCASE("a button held for 0.4 seconds after a move starts the last one, and roots the member for 1.4") {
        auto member = made(one_weapon);
        member.strike(wait, 1.0F, skilled);
        live(member, 0.2F, holds);
        CHECK(shown_by(member) == 175);
        CHECK(!member.take_held_combo_state());
        // A click does nothing while that time runs.
        member.strike(wait, 1.0F, skilled);
        live(member, 0.25F, holds);
        CHECK(shown_by(member) == 175);
        const auto combo_state = member.take_held_combo_state();
        REQUIRE(combo_state);
        CHECK(*combo_state == 0x40);
        CHECK(!member.take_held_combo_state());
        while (member.take_hit()) {
        }

        auto held = skilled;
        held.combo_state = *combo_state;
        member.strike(wait, 1.0F, held);
        live(member, frame);
        CHECK(shown_by(member) == 178);
        const auto feet = member.movement.feet();
        const float heading = member.movement.heading();
        auto walks = forward();
        walks.turn = 1.0F;
        live(member, 1.0F, walks);
        CHECK(member.movement.feet() == feet);
        CHECK(member.movement.heading() != heading);
        const auto first = member.take_hit();
        const auto second = member.take_hit();
        REQUIRE(first);
        REQUIRE(second);
        CHECK(first->style == 0x1A);
        CHECK(first->bonus == rules::StyleBonus{4, 100, 256.0F});
        CHECK(!first->second);
        CHECK(second->second);
        CHECK(!member.take_hit());
        live(member, 0.6F, forward());
        CHECK(length(member.movement.feet() - feet) > 100.0F);
    }
    SUBCASE("a button that is let go starts nothing, and the next click goes on with the combo") {
        auto member = made(one_weapon);
        member.strike(wait, 1.0F, skilled);
        live(member, 0.45F);
        CHECK(!member.take_held_combo_state());
        member.strike(wait, 1.0F, skilled);
        live(member, frame);
        CHECK(shown_by(member) == 176);
    }
    SUBCASE("the Collector's Edition starts nothing on a held button") {
        auto member = made(one_weapon);
        member.strike(wait, 1.0F, {.skilled = true});
        live(member, 1.0F, holds);
        CHECK(!member.take_held_combo_state());
    }
    SUBCASE("each sweep lands on what is in its arc, the later the further along, and attack speed shortens that") {
        auto member = made(pair);
        constexpr std::size_t reached = 7;
        std::vector<rules::Hit::Sweep> asked;
        const auto in_arc = [&](const rules::Hit::Sweep& sweep) {
            asked.push_back(sweep);
            return std::vector<simulation::Swept>{{reached, 0.5F}};
        };
        // The last move of a pair hits at 0.73 and 0.76 seconds, and sweeps each weapon to its side from 1.1 on,
        // in 0.16 seconds.
        member.strike(wait, 2.0F, {.combo_state = 0x3F, .skilled = true}, in_arc);
        CHECK(asked == std::vector<rules::Hit::Sweep>{{0, 256, 0.16F}, {1024, 768, 0.16F}});
        struct Landed {
            float after;
            simulation::MemberLanding landing;
        };
        std::vector<Landed> landed;
        for (float after = frame; after < 1.0F; after += frame) {
            live(member, frame);
            while (const auto landing = member.take_hit()) {
                landed.push_back({after, *landing});
            }
        }
        REQUIRE(landed.size() == 4);
        CHECK(landed[0].after == doctest::Approx(0.365F).epsilon(0.06));
        CHECK(!landed[0].landing.swept);
        CHECK(landed[1].landing.second);
        CHECK(!landed[1].landing.swept);
        for (const std::size_t sweep : {2U, 3U}) {
            CHECK(landed[sweep].after == doctest::Approx((1.1F + 0.5F * 0.16F) / 2.0F).epsilon(0.04));
            CHECK(landed[sweep].landing.swept == reached);
            CHECK(landed[sweep].landing.second == (sweep == 3));
        }
    }
}

TEST_CASE("a light stagger keeps a member from attacking and shows over what it does, and a heavy one stops it") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    using Role = model::Playback::Role;
    namespace action = level::creature_action;
    constexpr float wait = 0.5F;
    data::ActionTable table;
    table.actions.resize(200);
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::walk].plays = {{PlaybackMode::Loop, 1, 1, std::nullopt, 0.0F, 0.0F}};
    table.actions[101].plays = {{PlaybackMode::Overlay, 175, 175, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::stagger_light].plays = {{PlaybackMode::Overlay, 42, 42, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::stagger_heavy].plays = {{PlaybackMode::Once, 43, 43, std::uint8_t{0}, 0.0F, 0.0F}};
    const World world({ground});
    const rules::CombatRules combat_rules(false);
    data::Character character;
    character.hit_points = 1000;
    simulation::PartyMember member(30, {0, rest, 0}, 0.0F, table);
    member.character = &character;
    CHECK(member.animations().contains(42));
    CHECK(member.animations().contains(43));
    model::AnimationSet set;
    for (const auto number : member.animations()) {
        set.animations[number].duration = 0.5F;
    }
    double now = 0.0;
    member.start(set, now);
    const auto hit_lands_within = [&](float seconds, const Steering& steering = {}) {
        bool lands = false;
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            member.update(frame, now, steering, world.paths);
            lands = member.take_hit() || lands;
        }
        return lands;
    };
    const auto plays = [&](Role role) {
        const auto* played = member.playing().find(role);
        return played != nullptr ? static_cast<int>(played->number) : -1;
    };

    // A fist swing lands after 0.65 seconds, unless damage comes first. This damage can be divided by 3 once before
    // it reaches 0, and the member keeps walking.
    member.strike(wait, 1.0F);
    CHECK(!hit_lands_within(0.3F));
    member.lose(2, combat_rules);
    CHECK(character.hit_points == 998);
    auto from = member.movement.feet();
    CHECK(!hit_lands_within(0.1F, forward()));
    CHECK(plays(Role::Overlay) == 42);
    CHECK(plays(Role::Base) == 1);
    CHECK(length(member.movement.feet() - from) > 10.0F);
    CHECK(!hit_lands_within(1.0F));

    // For 0.2 seconds after such a hit it does not swing.
    hit_lands_within(3.0F);
    member.lose(2, combat_rules);
    member.strike(wait, 1.0F);
    CHECK(!hit_lands_within(1.0F));
    member.strike(wait, 1.0F);
    CHECK(hit_lands_within(0.7F));

    // Damage that can be divided by 3 four times before it reaches 0 stops the member for 1.3 seconds.
    hit_lands_within(3.0F);
    member.strike(wait, 1.0F);
    CHECK(!hit_lands_within(0.3F));
    member.lose(27, combat_rules);
    from = member.movement.feet();
    CHECK(!hit_lands_within(frame, forward()));
    CHECK(plays(Role::Base) == 43);
    member.strike(wait, 1.0F);
    CHECK(!hit_lands_within(1.2F, forward()));
    CHECK(length(member.movement.feet() - from) < 1.0F);
    hit_lands_within(0.3F, forward());
    CHECK(length(member.movement.feet() - from) > 10.0F);
}

TEST_CASE("a member holds its guard up by the rule of each release, goes slowly behind it and stands as in a fight") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    using Role = model::Playback::Role;
    namespace action = level::creature_action;
    constexpr float wait = 0.5F;
    data::ActionTable table;
    table.actions.resize(200);
    const auto loops = [&](std::size_t number, std::uint8_t animation) {
        table.actions[number].plays = {{PlaybackMode::Loop, animation, animation, std::nullopt, 0.0F, 0.0F}};
    };
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    loops(action::walk, 1);
    loops(action::run, 2);
    loops(action::jump, 7);
    loops(action::guard, 21);
    loops(action::guard_to_the_right, 27);
    loops(action::guard_to_the_left, 28);
    loops(action::guard_back, 29);
    loops(action::guard_forward, 45);
    table.actions[101].plays = {{PlaybackMode::Overlay, 175, 175, std::nullopt, 0.0F, 0.0F}};
    table.actions[action::stagger_light].plays = {{PlaybackMode::Overlay, 42, 42, std::nullopt, 0.0F, 0.0F}};
    for (const std::uint8_t idle : std::array<std::uint8_t, 5>{32, 33, 37, 38, 39}) {
        const auto animation = static_cast<std::uint8_t>(idle + 100);
        table.actions[idle].plays = {{PlaybackMode::Once, animation, animation, std::nullopt, 0.0F, 0.0F}};
    }
    const World world({ground});
    const rules::CombatRules collectors(false);
    const rules::CombatRules steam(true);

    struct Fighting {
        Fighting(const data::ActionTable& actions, const World& in)
            : member(30, {0, rest, 0}, 0.0F, actions), world(&in) {
            character.hit_points = 1000;
            member.character = &character;
            for (const auto number : member.animations()) {
                set.animations[number].duration = 0.5F;
            }
            member.start(set, now);
        }
        // Returns whether an attack of the member lands within `seconds`.
        bool live(float seconds, const rules::Guard& rules, Steering steering = {}) {
            bool lands = false;
            for (float left = seconds; left > frame / 2.0F; left -= frame) {
                now += frame;
                member.hold_guard(steering.blocks, rules);
                member.update(frame, now, steering, world->paths);
                steering.jumps = false;
                lands = member.take_hit() || lands;
            }
            return lands;
        }
        int plays(Role role = Role::Base) const {
            const auto* played = member.playing().find(role);
            return played != nullptr ? static_cast<int>(played->number) : -1;
        }
        float playing_speed() const {
            const auto* played = member.playing().find(Role::Base);
            return played != nullptr ? played->speed : 0.0F;
        }
        float speed(const rules::Guard& rules, const Steering& steering) {
            live(2.0F, rules, steering);
            const auto from = member.movement.feet();
            live(1.0F, rules, steering);
            return length(member.movement.feet() - from);
        }

        data::Character character;
        simulation::PartyMember member;
        const World* world;
        model::AnimationSet set;
        double now = 0.0;
    };
    Steering blocks;
    blocks.blocks = true;
    const auto going = [&](bool Steering::* direction, bool Steering::* other = nullptr) {
        auto steering = blocks;
        steering.runs = true;
        steering.*direction = true;
        if (other != nullptr) {
            steering.*other = true;
        }
        return steering;
    };

    SUBCASE("in the Collector's Edition") {
        // The walking speeds are measured with a guard that stays up.
        const auto timed = collectors.guard();
        CHECK(timed.seconds == 1.0F);
        CHECK(timed.more_seconds == 1.0F);
        auto rules = timed;
        rules.seconds = 1000.0F;
        Fighting fighting(table, world);
        auto& member = fighting.member;
        CHECK(member.animations().contains(21));
        CHECK(member.animations().contains(45));
        fighting.live(frame, rules, blocks);
        CHECK(member.guards());
        CHECK(fighting.plays() == 21);

        // With the guard up, the member walks at 0.45 of its speed, sidesteps at 0.6 and walks back at full speed,
        // and it does not jump.
        CHECK(fighting.speed(rules, going(&Steering::forward)) == doctest::Approx(2688.0F * 0.45F).epsilon(0.02));
        CHECK(fighting.plays() == 45);
        CHECK(fighting.playing_speed() == 1.0F);
        fighting.live(0.5F, rules, going(&Steering::forward, &Steering::right));
        CHECK(fighting.plays() == 45);
        CHECK(fighting.speed(rules, going(&Steering::right)) == doctest::Approx(1650.0F * 0.6F).epsilon(0.02));
        CHECK(fighting.plays() == 27);
        // Moving diagonally backwards uses the sidestep.
        fighting.live(0.5F, rules, going(&Steering::back, &Steering::right));
        CHECK(fighting.plays() == 27);
        CHECK(fighting.speed(rules, going(&Steering::left)) == doctest::Approx(1650.0F * 0.6F).epsilon(0.02));
        CHECK(fighting.plays() == 28);
        CHECK(fighting.speed(rules, going(&Steering::back)) == doctest::Approx(1056.0F).epsilon(0.02));
        CHECK(fighting.plays() == 29);
        fighting.live(1.0F, rules, blocks);
        CHECK(fighting.plays() == 21);
        fighting.live(frame, rules, going(&Steering::jumps));
        CHECK(!member.movement.in_the_air());

        // No swing starts while the guard is up.
        member.strike(wait, 1.0F);
        CHECK(!fighting.live(1.0F, rules, blocks));
        CHECK(member.guards());

        // It comes down with the button, and the member goes as before.
        fighting.live(frame, rules);
        CHECK(!member.guards());
        CHECK(fighting.plays() == 0);
        CHECK(fighting.speed(rules, forward(true)) == doctest::Approx(4704.0F).epsilon(0.02));
        fighting.live(1.0F, rules);

        // A press during a swing raises the guard once the attack delay is over.
        member.strike(wait, 1.0F);
        fighting.live(0.4F, rules, blocks);
        CHECK(!member.guards());
        CHECK(fighting.live(0.3F, rules, blocks));
        CHECK(!member.guards());
        fighting.live(0.2F, rules, blocks);
        CHECK(member.guards());

        // Staggering lowers the guard, and raising it again takes a new press.
        member.lose(2, collectors);
        fighting.live(1.0F, rules, blocks);
        CHECK(!member.guards());
        fighting.live(frame, rules);
        fighting.live(frame, rules, blocks);
        CHECK(member.guards());

        // The guard drops by itself after one to two seconds, and then also needs a new press.
        for (int press = 0; press < 20; ++press) {
            fighting.live(frame, timed);
            fighting.live(0.95F, timed, blocks);
            REQUIRE(member.guards());
            fighting.live(1.1F, timed, blocks);
            REQUIRE(!member.guards());
        }
        fighting.live(1.0F, timed, blocks);
        CHECK(!member.guards());

        // Without combat rules, the block input has no effect.
        Fighting peaceful(table, world);
        peaceful.member.update(frame, frame, blocks, world.paths);
        CHECK(!peaceful.member.guards());
    }

    SUBCASE("in the Steam release") {
        const auto rules = steam.guard();
        Fighting fighting(table, world);
        auto& member = fighting.member;
        fighting.live(frame, rules, blocks);
        CHECK(member.guards());
        // The guard stays up, and the step animations play faster than normal speed.
        CHECK(fighting.speed(rules, going(&Steering::forward)) == doctest::Approx(2688.0F * 0.75F).epsilon(0.02));
        CHECK(fighting.playing_speed() == 1.675F);
        CHECK(fighting.speed(rules, going(&Steering::right)) == doctest::Approx(1650.0F * 0.75F).epsilon(0.02));
        CHECK(fighting.playing_speed() == 1.5F);
        CHECK(fighting.speed(rules, going(&Steering::back)) == doctest::Approx(1056.0F * 0.9F).epsilon(0.02));
        CHECK(fighting.playing_speed() == 1.35F);
        // Moving diagonally backwards uses the back step.
        fighting.live(0.5F, rules, going(&Steering::back, &Steering::right));
        CHECK(fighting.plays() == 29);
        fighting.live(1.0F, rules, blocks);
        CHECK(member.guards());
        CHECK(fighting.plays() == 21);
        CHECK(fighting.playing_speed() == 1.0F);

        // The member can jump with the guard up.
        fighting.live(frame, rules, going(&Steering::jumps));
        CHECK(member.movement.in_the_air());
        CHECK(member.guards());
        CHECK(fighting.plays() == 7);
        fighting.live(2.0F, rules, blocks);
        CHECK(!member.movement.in_the_air());
        CHECK(fighting.plays() == 21);

        // A swing lowers the guard, which goes up again after the attack delay while the button is held.
        member.strike(wait, 1.0F);
        fighting.live(frame, rules, blocks);
        CHECK(!member.guards());
        CHECK(fighting.plays(Role::Overlay) == 175);
        CHECK(fighting.live(0.7F, rules, blocks));
        fighting.live(0.2F, rules, blocks);
        CHECK(member.guards());

        // The same happens after a stagger.
        member.lose(100, steam);
        fighting.live(frame, rules, blocks);
        CHECK(!member.guards());
        fighting.live(2.0F, rules, blocks);
        CHECK(member.guards());
    }

    SUBCASE("one to fight ahead has it stand as in a fight, and pass no time") {
        Fighting fighting(table, world);
        auto& member = fighting.member;
        CHECK(member.animations().contains(simulation::creature_stance::fighting));
        member.face(100, false);
        for (int i = 0; i < 600; ++i) {
            fighting.live(frame, collectors.guard());
            REQUIRE(fighting.plays() == 9);
        }
        fighting.live(0.5F, collectors.guard(), forward());
        CHECK(fighting.plays() == 1);
        // With a bow in hand it stands in another way.
        member.face(100, true);
        fighting.live(1.0F, collectors.guard());
        CHECK(fighting.plays() == 62);
        member.face(std::nullopt, true);
        fighting.live(1.0F, collectors.guard());
        CHECK(fighting.plays() == 0);
    }

    SUBCASE("it drinks a potion with its guard down, and is busy with it for a time") {
        table.actions[level::creature_action::use_item].plays = {
            {data::ActionTable::PlaybackMode::Overlay, 152, 152, std::nullopt, 0.0F, 0.0F}};
        Fighting fighting(table, world);
        auto& member = fighting.member;
        fighting.live(1.0F, steam.guard(), blocks);
        CHECK(member.guards());
        CHECK(!member.can_use_items());
        fighting.live(1.0F, steam.guard());
        REQUIRE(member.can_use_items());
        member.use_item(1.8F);
        fighting.live(frame, steam.guard());
        CHECK(fighting.plays(Role::Overlay) == 152);
        CHECK(!member.can_use_items());
        member.strike(wait, 1.0F);
        CHECK(!fighting.live(1.7F, steam.guard()));
        CHECK(!member.can_use_items());
        fighting.live(0.2F, steam.guard());
        CHECK(member.can_use_items());
        member.strike(wait, 1.0F);
        CHECK(fighting.live(1.0F, steam.guard()));
        fighting.character.hit_points = 0;
        CHECK(!member.can_use_items());
    }

    SUBCASE("dressed again, it stops what its model plays and eases into standing, and its attack still lands") {
        table.actions[action::stand].plays.front().ease = 0.3F;
        Fighting fighting(table, world);
        auto& member = fighting.member;
        const auto swings = [&] {
            fighting.live(2.0F, collectors.guard());
            member.strike(wait, 1.0F);
            fighting.live(frame, collectors.guard());
            REQUIRE(fighting.plays(Role::Overlay) == 175);
        };
        // The member as it was made stands at once.
        CHECK(!member.playing().find(Role::Base)->in);
        swings();
        // Another model alone goes on with what the member plays.
        member.start(fighting.set, fighting.now);
        CHECK(fighting.plays(Role::Overlay) == 175);

        member.dress_again(member.style());
        CHECK(member.playing().layers.empty());
        member.start(fighting.set, fighting.now);
        REQUIRE(member.playing().layers.size() == 1);
        CHECK(fighting.plays() == 0);
        const auto& standing = *member.playing().find(Role::Base);
        REQUIRE(standing.in);
        CHECK(standing.in->from == doctest::Approx(fighting.now));
        CHECK(standing.in->to == doctest::Approx(fighting.now + 0.3));
        CHECK(fighting.live(1.0F, collectors.guard()));

        SUBCASE("another weapon stance breaks its swing off as well") {
            swings();
            member.dress_again(5);
            CHECK(member.style() == 5);
            member.start(fighting.set, fighting.now);
            CHECK(fighting.plays(Role::Overlay) == -1);
            CHECK(!fighting.live(1.0F, collectors.guard()));
            CHECK(fighting.plays() == 0);
        }
    }
}

TEST_CASE("a member coughs without a break for as long as it is ill, and no longer") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    using Role = model::Playback::Role;
    namespace action = level::creature_action;
    data::ActionTable table;
    table.actions.resize(200);
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    table.actions[rules::action::coughing].plays = {{PlaybackMode::OverlayLoop, 81, 81, std::nullopt, 0.25F, 0.0F}};
    const World world({ground});
    data::Character character;
    character.hit_points = 1000;
    simulation::PartyMember member(30, {0, rest, 0}, 0.0F, table);
    member.character = &character;
    model::AnimationSet set;
    for (const auto number : member.animations()) {
        set.animations[number].duration = 0.5F;
    }
    double now = 0.0;
    member.start(set, now);
    const auto pass = [&](float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            member.update(frame, now, {}, world.paths);
        }
    };
    const auto shows_a_cough = [&] {
        const auto& layers = member.playing().layers;
        return std::any_of(layers.begin(), layers.end(), [](const auto& layer) { return layer.number == 81; });
    };
    auto& ill_for = character.status_effects.conditions[static_cast<std::size_t>(data::Condition::Ill)];

    ill_for = 5.0F;
    pass(frame);
    REQUIRE(member.playing().find(Role::OverlayLoop) != nullptr);
    const auto cough = *member.playing().find(Role::OverlayLoop);
    CHECK(cough.number == 81);
    pass(4.0F);
    REQUIRE(member.playing().find(Role::OverlayLoop) != nullptr);
    CHECK(member.playing().find(Role::OverlayLoop)->started == cough.started);

    ill_for = 0.0F;
    pass(frame);
    CHECK(member.playing().find(Role::OverlayLoop) == nullptr);
    pass(0.5F);
    CHECK(!shows_a_cough());

    ill_for = 5.0F;
    pass(1.0F);
    CHECK(shows_a_cough());
    character.hit_points = 0;
    pass(0.5F);
    CHECK(!shows_a_cough());
}

TEST_CASE("a member gets up before a hold ends, falls again when it is held anew, and dies even while it is frozen") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    using Role = model::Playback::Role;
    namespace action = level::creature_action;
    data::ActionTable table;
    table.actions.resize(200);
    const auto once = [&](std::size_t number, std::uint8_t animation, std::uint8_t next) {
        table.actions[number].plays = {{PlaybackMode::Once, animation, animation, next, 0.0F, 0.0F}};
    };
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    once(action::die, 50, 55);
    once(action::stagger_heavy, 43, 0);
    once(rules::action::paralysed, 230, 231);
    once(rules::action::gets_up_from_paralysis, 232, 0);
    once(rules::action::stunned, 236, 237);
    once(rules::action::gets_up_from_stun, 239, 0);
    const World world({ground});
    data::Character character;
    character.hit_points = 1000;
    simulation::PartyMember member(30, {0, rest, 0}, 0.0F, table);
    member.character = &character;
    model::AnimationSet set;
    for (const auto number : member.animations()) {
        set.animations[number].duration = 0.5F;
    }
    set.animations[232].duration = 1.25F;
    double now = 0.0;
    member.start(set, now);
    auto& on = character.status_effects;
    const auto plays_after = [&](float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            member.update(frame, now, {}, world.paths);
            on.rooted = std::max(on.rooted - frame, 0.0F);
        }
        return static_cast<int>(member.playing().find(Role::Base)->number);
    };
    const auto hold = [&](std::uint16_t by) {
        on.rooted = 3.0F;
        on.hold_action = by;
    };

    hold(rules::action::paralysed);
    CHECK(plays_after(0.25F) == 230);
    CHECK(plays_after(1.65F) == 231);
    CHECK(plays_after(0.2F) == 232);
    hold(rules::action::paralysed);
    CHECK(plays_after(0.25F) == 230);
    CHECK(plays_after(1.85F) == 232);
    // Its hold is over, and it still ends getting up.
    CHECK(plays_after(1.0F) == 232);
    CHECK(plays_after(0.5F) == 0);

    hold(rules::action::stunned);
    CHECK(plays_after(1.5F) == 237);
    CHECK(plays_after(0.2F) == 239);
    CHECK(plays_after(2.0F) == 0);

    // One that has staggered out of the pose does not get up from it.
    hold(rules::action::paralysed);
    plays_after(1.0F);
    member.lose(100, rules::CombatRules(false));
    CHECK(plays_after(0.1F) == 43);
    CHECK(plays_after(1.3F) == 0);

    plays_after(3.0F);
    on.conditions[static_cast<std::size_t>(data::Condition::Frozen)] = 5.0F;
    plays_after(0.5F);
    character.hit_points = 0;
    CHECK(plays_after(1.0F) == 55);
}

TEST_CASE("what a member plays follows from how it moves") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    namespace action = level::creature_action;
    data::ActionTable table;
    table.actions.resize(200);
    const auto loops = [&](std::size_t number, std::uint8_t animation) {
        table.actions[number].plays = {{PlaybackMode::Loop, animation, animation, std::nullopt, 0.0F, 0.0F}};
    };
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    loops(action::walk, 1);
    loops(action::wade, 40);
    loops(action::jump, 7);
    table.actions[action::land].plays = {{PlaybackMode::Once, 8, 8, std::uint8_t{0}, 0.0F, 0.0F}};
    table.actions[action::land_hard].plays = {{PlaybackMode::Once, 19, 19, std::uint8_t{0}, 0.0F, 0.0F}};
    for (const std::uint8_t idle : std::array<std::uint8_t, 5>{32, 33, 37, 38, 39}) {
        const auto animation = static_cast<std::uint8_t>(idle + 100);
        table.actions[idle].plays = {{PlaybackMode::Once, animation, animation, std::nullopt, 0.0F, 0.0F}};
    }
    table.actions[34].plays = {{PlaybackMode::Overlay, 72, 72, std::nullopt, 0.0F, 0.0F}};
    const World world({ground});
    simulation::PartyMember member(30, {0, rest, 0}, 0.0F, table);
    model::AnimationSet set;
    for (const auto number : member.animations()) {
        set.animations[number].duration = 1.0F;
    }
    CHECK(member.animations() == std::set<std::uint8_t>{0, 1, 7, 8, 9, 19, 40, 62, 132, 133, 137, 138, 139, 170});
    double now = 0.0;
    member.start(set, now);
    const auto plays_after = [&](const Steering& steering, float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            member.update(frame, now, steering, world.paths);
        }
        const auto* base = member.playing().find(model::Playback::Role::Base);
        REQUIRE(base != nullptr);
        return static_cast<int>(base->number);
    };
    CHECK(plays_after({}, 1.0F) == 0);
    CHECK(plays_after(forward(), 0.5F) == 1);
    CHECK(plays_after({}, 1.0F) == 0);
    Steering jumps;
    jumps.jumps = true;
    CHECK(plays_after(jumps, frame) == 7);
    CHECK(plays_after({}, 0.8F) == 8);
    CHECK(plays_after({}, 1.5F) == 0);
    CHECK(plays_after({}, 2.0F) == 132);
    CHECK(plays_after(forward(), frame) == 1);
    // From here on the member plays the game's idle animations in order, none of them on the `Overlay` layer.
    std::vector<int> idles;
    int before = 1;
    for (int i = 0; i < 60 * 60; ++i) {
        const int plays = plays_after({}, frame);
        CHECK(member.playing().find(model::Playback::Role::Overlay) == nullptr);
        if (plays != before && plays >= 100) {
            idles.push_back(plays);
        }
        before = plays;
    }
    REQUIRE(idles.size() >= 11);
    CHECK(idles[0] == 133);
    CHECK(idles[1] == 139);
    for (std::size_t i = 2; i + 2 < idles.size(); i += 3) {
        const std::vector<int> row{idles[i], idles[i + 1], idles[i + 2]};
        CHECK((row == std::vector<int>{132, 133, 139} || row == std::vector<int>{133, 132, 139}));
    }
    // A member who holds something also plays an idle animation that needs a full hand.
    simulation::PartyMember armed(30, {0, rest, 0}, 0.0F, table, 1);
    armed.start(set, 0.0);
    std::set<int> of_the_armed;
    for (double then = frame; then < 30.0; then += frame) {
        armed.update(frame, then, {}, world.paths);
        of_the_armed.insert(armed.playing().find(model::Playback::Role::Base)->number);
    }
    CHECK(of_the_armed.contains(137));

    CHECK(member.drawn().body_type == 30);
    CHECK(member.drawn().position == member.movement.feet());
    // The drawn heading includes the turn of the body, here to the left of the movement heading.
    auto aside = forward();
    aside.left = true;
    plays_after(aside, 1.0F);
    CHECK(member.drawn().heading == 1024.0F - 48.0F);
    CHECK(plays_after({}, 1.5F) == 0);

    member.movement.set_position({0, 3000, 0});
    CHECK(plays_after({}, 0.9F) == 19);

    const World lake({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, -10, 4000}));
    simulation::PartyMember swimmer(30, {0, -100.0F * units, 0}, 0.0F, table);
    swimmer.start(set, now);
    for (int i = 0; i < 60; ++i) {
        now += frame;
        swimmer.update(frame, now, {}, lake.paths);
    }
    REQUIRE(swimmer.playing().find(model::Playback::Role::Base) != nullptr);
    CHECK(swimmer.playing().find(model::Playback::Role::Base)->number == 170);

    const World puddle({box({-4000, -100, -4000}, {4000, -10, 4000})}, box({-4000, -10, -4000}, {4000, 0, 4000}));
    simulation::PartyMember wader(30, {0, -10.0F * units + rest, 0}, 0.0F, table);
    wader.start(set, now);
    for (int i = 0; i < 60; ++i) {
        now += frame;
        wader.update(frame, now, forward(true), puddle.paths);
    }
    REQUIRE(wader.playing().find(model::Playback::Role::Base) != nullptr);
    CHECK(wader.playing().find(model::Playback::Role::Base)->number == 40);
}
