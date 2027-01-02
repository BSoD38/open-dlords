#include "solid_level.h"

#include "engine/level/floor.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/player_character.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace odl;
using formats::Vec3;
using simulation::PlayerMovement;
using simulation::Steering;
using Motion = PlayerMovement::Motion;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float rest = level::plane_rest_distance * units;
constexpr float frame = 1.0F / 60.0F;
constexpr float height = 1648.0F;

const Planes ground = box({-4000, -64, -4000}, {4000, 0, 4000});

struct World {
    explicit World(const std::vector<Planes>& solids, const std::optional<Planes>& water = std::nullopt)
        : bsp(solid_level({solids}, water)) {}

    PlayerMovement player_at(const Vec3& feet, float heading = 0.0F, bool steam_version = false) const {
        PlayerMovement player(feet, heading, simulation::target_at(feet).body);
        player.set_steam_movement(steam_version);
        return player;
    }

    formats::LevelBsp bsp;
    simulation::Obstacles obstacles;
    simulation::Paths paths{bsp, {}, obstacles};
};

void run(PlayerMovement& player, const Steering& steering, const simulation::Paths& paths, float seconds,
         float each = frame) {
    for (float left = seconds; left > each / 2.0F; left -= each) {
        player.update(each, steering, paths);
    }
}

float speed_over_second(PlayerMovement player, const Steering& steering, const simulation::Paths& paths) {
    run(player, steering, paths, 2.0F);
    const auto from = player.feet();
    run(player, steering, paths, 1.0F);
    return length(player.feet() - from);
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

Flight jump(PlayerMovement& player, Steering steering, const simulation::Paths& paths) {
    const auto from = player.feet();
    Flight flight;
    steering.jumps = true;
    do {
        player.update(frame, steering, paths);
        steering.jumps = false;
        flight.highest = std::max(flight.highest, player.feet().y - from.y);
        flight.seconds += frame;
    } while (player.is_airborne() && flight.seconds < 5.0F);
    flight.covered = std::hypot(player.feet().x - from.x, player.feet().z - from.z);
    return flight;
}

} // namespace

TEST_CASE("a player character goes as fast as in the game, whichever way it faces") {
    const World world({ground});
    const auto player = world.player_at({0, rest, 0});
    Steering steering;
    CHECK(speed_over_second(player, steering, world.paths) == 0.0F);
    CHECK(speed_over_second(player, forward(), world.paths) == doctest::Approx(2688.0F).epsilon(0.01));
    CHECK(speed_over_second(player, forward(true), world.paths) == doctest::Approx(4704.0F).epsilon(0.01));
    steering.back = true;
    steering.runs = true;
    CHECK(speed_over_second(player, steering, world.paths) == doctest::Approx(1056.0F).epsilon(0.01));
    steering = {};
    steering.left = true;
    CHECK(speed_over_second(player, steering, world.paths) == doctest::Approx(1650.0F).epsilon(0.01));
    steering.forward = true;
    CHECK(speed_over_second(player, steering, world.paths) ==
          doctest::Approx(std::hypot(2688.0F, 750.0F)).epsilon(0.003));

    // A quarter of a turn to the right it faces along x, and its left is along z.
    auto turned = player;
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

TEST_CASE("the body of a player turns to the side that it goes to") {
    const World world({ground});
    auto player = world.player_at({0, rest, 0});
    auto steering = forward(true);
    steering.right = true;
    run(player, steering, world.paths, 0.1F);
    CHECK(player.body_turn() == doctest::Approx(25.6F));
    run(player, steering, world.paths, 1.0F);
    CHECK(player.body_turn() == 48.0F);
    CHECK(player.heading() == 0.0F);
    steering.right = false;
    steering.left = true;
    run(player, steering, world.paths, 1.0F);
    CHECK(player.body_turn() == -48.0F);

    // Going back, the body turns the other way and further. It does not turn when the player only sidesteps.
    steering.forward = false;
    steering.back = true;
    run(player, steering, world.paths, 1.0F);
    CHECK(player.body_turn() == 64.0F);
    steering.back = false;
    run(player, steering, world.paths, 1.0F);
    CHECK(player.body_turn() == 0.0F);

    // The body does not turn in the air either.
    steering = forward(true);
    steering.right = true;
    run(player, steering, world.paths, 1.0F);
    steering.jumps = true;
    player.update(frame, steering, world.paths);
    steering.jumps = false;
    run(player, steering, world.paths, 0.25F);
    REQUIRE(player.is_airborne());
    CHECK(player.body_turn() == 0.0F);
}

TEST_CASE("a player that is to run diagonally goes at 45 degrees, and steps aside and back as before") {
    const World world({ground});
    auto steering = forward(true);
    steering.right = true;
    steering.is_running_diagonally = true;
    auto player = world.player_at({0, rest, 0});
    run(player, steering, world.paths, 0.1F);
    CHECK(player.body_turn() > 64.0F);
    CHECK(player.body_turn() < 128.0F);
    run(player, steering, world.paths, 1.9F);
    const auto from = player.feet();
    run(player, steering, world.paths, 1.0F);
    const auto by = player.feet() - from;
    CHECK(by.x == doctest::Approx(by.z).epsilon(0.001));
    CHECK(by.x > 0.0F);
    CHECK(length(by) == doctest::Approx(0.9F * 4704.0F).epsilon(0.003));
    CHECK(player.body_turn() == 128.0F);
    CHECK(player.motion() == Motion::Runs);
    steering.runs = false;
    CHECK(speed_over_second(player, steering, world.paths) == doctest::Approx(0.9F * 2688.0F).epsilon(0.003));

    steering.forward = false;
    CHECK(speed_over_second(player, steering, world.paths) == doctest::Approx(1650.0F).epsilon(0.003));
    run(player, steering, world.paths, 1.0F);
    CHECK(player.body_turn() == 0.0F);
    CHECK(player.motion() == Motion::StepsRight);

    steering.back = true;
    CHECK(speed_over_second(player, steering, world.paths) ==
          doctest::Approx(std::hypot(1056.0F, 750.0F)).epsilon(0.003));
    run(player, steering, world.paths, 1.0F);
    CHECK(player.body_turn() == -64.0F);
}

TEST_CASE("how a player moves does not hang on the frame rate") {
    const World world({ground, box({100, 0, -4000}, {4000, 30, 4000})});
    std::vector<Vec3> ends;
    for (const float each : {1.0F / 30.0F, 1.0F / 60.0F, 1.0F / 240.0F}) {
        auto player = world.player_at({0, rest, 0}, 200.0F);
        run(player, forward(true), world.paths, 1.0F, each);
        auto steering = forward(true);
        steering.jumps = true;
        player.update(each, steering, world.paths);
        run(player, forward(true), world.paths, 2.0F, each);
        ends.push_back(player.feet());
    }
    CHECK(length(ends[0] - ends[1]) < 120.0F);
    CHECK(length(ends[2] - ends[1]) < 120.0F);
}

TEST_CASE("jumps rise, last and carry as in the game") {
    const World world({ground});
    auto player = world.player_at({0, rest, 0});
    const auto standing = jump(player, {}, world.paths);
    CHECK(standing.highest == doctest::Approx(754.0F).epsilon(0.02));
    CHECK(standing.seconds == doctest::Approx(0.77F).epsilon(0.04));
    CHECK(standing.covered > 500.0F);

    run(player, forward(true), world.paths, 2.0F);
    const auto running = jump(player, forward(true), world.paths);
    CHECK(running.highest == doctest::Approx(1169.0F).epsilon(0.02));
    CHECK(running.seconds == doctest::Approx(0.95F).epsilon(0.04));
    CHECK(running.covered > 2.0F * standing.covered);
    CHECK(player.landed_fall());
}

TEST_CASE("Athletics makes a player step back and aside faster, up to half as fast again") {
    const World world({ground});
    const auto player = world.player_at({0, rest, 0});
    const auto speeds = [&](const simulation::Agility& agility) {
        Steering back;
        back.back = true;
        back.agility = agility;
        Steering left;
        left.left = true;
        left.agility = agility;
        return std::array{speed_over_second(player, back, world.paths),
                          speed_over_second(player, left, world.paths)};
    };
    CHECK(speeds({2})[0] == doctest::Approx(960.0F * 1.3F).epsilon(0.003));
    CHECK(speeds({2})[1] == doctest::Approx(1500.0F * 1.3F).epsilon(0.003));
    CHECK(speeds({2, true})[0] == doctest::Approx(960.0F * 1.4F).epsilon(0.003));
    CHECK(speeds({9, true})[1] == doctest::Approx(1500.0F * 1.5F).epsilon(0.003));
}

TEST_CASE("a jump to a side is a low hop and one backwards a flip, for a player with the Athletics for it") {
    const World world({ground});
    const auto leaps = [&](const Steering& steering) {
        auto player = world.player_at({0, rest, 0});
        // It goes the other way before it leaps.
        Steering before;
        before.forward = steering.back;
        before.left = steering.right;
        before.right = steering.left;
        run(player, before, world.paths, 1.0F);
        const auto from = player.feet();
        auto jumps = steering;
        jumps.jumps = true;
        player.update(frame, jumps, world.paths);
        const auto motion = player.motion();
        float highest = 0.0F;
        while (player.is_airborne()) {
            player.update(frame, steering, world.paths);
            highest = std::max(highest, player.feet().y - from.y);
        }
        return std::tuple{motion, player.feet() - from, highest};
    };
    Steering right;
    right.right = true;
    Steering left;
    left.left = true;
    Steering back;
    back.back = true;

    CHECK(std::get<Motion>(leaps(right)) == Motion::StepsRight);
    right.agility.athletics = left.agility.athletics = 1;
    const auto [hops_right, to_right, low] = leaps(right);
    CHECK(hops_right == Motion::HopsRight);
    CHECK(to_right.x > 1000.0F);
    CHECK(to_right.x < 1600.0F);
    CHECK(std::abs(to_right.z) < 1.0F);
    CHECK(low == doctest::Approx(95.0F).epsilon(0.05));
    const auto [hops_left, left_offset, _] = leaps(left);
    CHECK(hops_left == Motion::HopsLeft);
    CHECK(left_offset.x == doctest::Approx(-to_right.x));

    back.agility.athletics = 3;
    CHECK(std::get<Motion>(leaps(back)) == Motion::StepsBack);
    back.agility.athletics = 4;
    const auto [flips, backwards, high] = leaps(back);
    CHECK(flips == Motion::Backflips);
    CHECK(backwards.z < -1500.0F);
    CHECK(high == doctest::Approx(1908.0F).epsilon(0.02));

    // With forward held it jumps ahead, whatever else is held.
    right.forward = true;
    CHECK(std::get<Motion>(leaps(right)) == Motion::Jumps);
}

TEST_CASE("a player of the Steam release has speeds of its own") {
    const World world({ground});
    const auto player = world.player_at({0, rest, 0}, 0.0F, true);
    const auto speed = [&](const Steering& steering) { return speed_over_second(player, steering, world.paths); };
    const auto is = [](float expected) { return doctest::Approx(expected).epsilon(0.003); };
    CHECK(speed(forward()) == is(3072.0F));
    CHECK(speed(forward(true)) == is(3072.0F * 1.685F));
    auto athletic = forward();
    athletic.agility = {4, false};
    CHECK(speed(athletic) == is(3072.0F * 1.1F));
    athletic.agility = {4, true};
    CHECK(speed(athletic) == is(3072.0F * 1.2F));
    athletic.agility = {20, true};
    CHECK(speed(athletic) == is(3072.0F * 1.35F));
    athletic.pace = 0.5F;
    CHECK(speed(athletic) == is(3072.0F * 1.35F / 2.0F));

    Steering back;
    back.back = back.runs = true;
    CHECK(speed(back) == is(1440.0F * 1.1F));
    back.right = true;
    CHECK(speed(back) == is(std::hypot(1440.0F * 1.1F * 0.7071F, 1082.0F)));
    Steering right;
    right.right = right.runs = true;
    CHECK(speed(right) == is(3072.0F * 1.1F));

    // Forward and to a side it always goes at 45 degrees.
    auto diagonal = forward();
    diagonal.right = true;
    auto goes = player;
    run(goes, diagonal, world.paths, 2.0F);
    const auto from = goes.feet();
    run(goes, diagonal, world.paths, 1.0F);
    const auto by = goes.feet() - from;
    CHECK(by.x == doctest::Approx(by.z).epsilon(0.001));
    CHECK(length(by) == is(3072.0F * 0.9F));
    CHECK(goes.body_turn() == 128.0F);
    run(goes, right, world.paths, 1.0F);
    CHECK(goes.body_turn() == 256.0F);
    run(goes, back, world.paths, 1.0F);
    CHECK(goes.body_turn() == -128.0F);

    // It stops sooner than it sets off.
    auto stops = player;
    run(stops, forward(), world.paths, 2.0F);
    const auto stops_at = stops.feet();
    run(stops, {}, world.paths, 1.0F);
    CHECK(length(stops.feet() - stops_at) < 3072.0F / 15.0F);

    auto looks = player;
    CHECK(looks.pitch() == 45.0F);
    Steering down;
    down.pitch = 1000.0F;
    looks.update(frame, down, world.paths);
    CHECK(looks.pitch() == 248.0F);
    down.pitch = -1000.0F;
    looks.update(frame, down, world.paths);
    CHECK(looks.pitch() == -248.0F);
}

TEST_CASE("a player of the Steam release leaps to a side as from a run, and falls faster in a level") {
    const World world({ground});
    const auto new_player = [&] { return world.player_at({0, rest, 0}, 0.0F, true); };
    auto player = new_player();
    run(player, forward(), world.paths, 1.0F);
    const auto standing = jump(player, {}, world.paths);
    CHECK(standing.highest == doctest::Approx(779.0F).epsilon(0.02));
    CHECK(standing.covered < 1.0F);

    Steering right;
    right.right = right.runs = true;
    player = new_player();
    const auto aside = jump(player, right, world.paths);
    CHECK(aside.highest == doctest::Approx(1169.0F).epsilon(0.02));
    CHECK(player.feet().x > 2000.0F);
    CHECK(std::abs(player.feet().z) < 1.0F);
    player = new_player();
    right.jumps = true;
    run(player, right, world.paths, frame);
    CHECK(player.motion() == Motion::Jumps);
    right.jumps = false;
    run(player, right, world.paths, 0.5F);
    CHECK(player.is_airborne());
    CHECK(player.body_turn() == doctest::Approx(256.0F).epsilon(0.02));

    Steering back;
    back.back = true;
    back.agility.athletics = 4;
    player = new_player();
    CHECK(jump(player, back, world.paths).highest < 1000.0F);
    back.agility.athletics = 5;
    player = new_player();
    CHECK(jump(player, back, world.paths).highest == doctest::Approx(2070.0F).epsilon(0.02));
    CHECK(player.feet().z < -2500.0F);

    using simulation::Roll;
    const auto rolls = [&](Roll way, int athletics) {
        auto rolling = new_player();
        Steering steering;
        steering.agility.athletics = athletics;
        steering.rolls = way;
        rolling.update(frame, steering, world.paths);
        return rolling.motion() != Motion::Stands;
    };
    CHECK(!rolls(Roll::Forward, 2));
    CHECK(rolls(Roll::Forward, 3));
    CHECK(!rolls(Roll::Left, 1));
    CHECK(rolls(Roll::Left, 2));

    // 0.3 seconds after it has left the ground.
    const simulation::Paths overworld([](const Vec3&, const simulation::Obstacles&) { return 0.0F; },
                                      [](const Vec3&) { return false; });
    const auto falls = [&](bool steam_version, const Vec3& from, const simulation::Paths& paths) {
        auto falling = world.player_at(from, 0.0F, steam_version);
        falling.update(frame, {}, paths);
        const float left_at = falling.feet().y;
        run(falling, {}, paths, 0.3F);
        return left_at - falling.feet().y;
    };
    const Vec3 in_level{0, 3000, 0};
    const Vec3 outdoors{20000, 3000, 20000};
    CHECK(falls(true, in_level, world.paths) == doctest::Approx(4.0F / 3.0F * 8192.0F * 0.027F).epsilon(0.02));
    CHECK(falls(true, outdoors, overworld) == doctest::Approx(4.0F / 3.0F * 2048.0F * 0.027F).epsilon(0.02));
    CHECK(falls(false, outdoors, overworld) == doctest::Approx(falls(false, in_level, world.paths)));
}

TEST_CASE("a player that levitates falls less than half as fast, and a third as fast by the rules of Steam") {
    const World world({ground});
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto fallen = [&](bool levitates) {
            auto player = world.player_at({0, 4000, 0}, 0.0F, steam);
            player.set_forces({.levitates = levitates});
            run(player, {}, world.paths, 0.5F);
            return 4000.0F - player.feet().y;
        };
        const float share = steam ? 2662.4F / 8192.0F : 5324.8F / 12288.0F;
        CHECK(fallen(true) / fallen(false) == doctest::Approx(share).epsilon(0.01));
    }
}

TEST_CASE("a player with the Athletics for it rolls for a second, and nothing pushes it meanwhile") {
    using simulation::Roll;
    const World world({ground, box({100, 0, -4000}, {200, 200, 4000})});
    const auto rolls = [&](Roll way, int athletics, Steering steering = {}) {
        auto player = world.player_at({0, rest, 0});
        steering.agility.athletics = athletics;
        steering.rolls = way;
        player.update(frame, steering, world.paths);
        steering.rolls.reset();
        return std::pair{player, steering};
    };
    CHECK(rolls(Roll::Forward, 1).first.motion() == Motion::Stands);
    CHECK(rolls(Roll::Left, 2).first.motion() == Motion::Stands);

    auto [left, steering] = rolls(Roll::Left, 3);
    CHECK(left.motion() == Motion::RollsLeft);
    left.push({0, 0, 3360});
    steering.forward = steering.jumps = true;
    run(left, steering, world.paths, 0.9F);
    CHECK(left.motion() == Motion::RollsLeft);
    CHECK(left.feet().z == doctest::Approx(0.0F));
    CHECK(left.feet().y == doctest::Approx(rest));
    CHECK(left.feet().x < -1800.0F);
    run(left, {}, world.paths, 0.1F);
    CHECK(left.motion() == Motion::Stands);
    run(left, {}, world.paths, 1.0F);
    CHECK(left.feet().x > -2600.0F);

    // At a wall it is over at once.
    auto right = rolls(Roll::Right, 3).first;
    run(right, {}, world.paths, 0.8F);
    CHECK(right.feet().x < 100.0F * units);
    CHECK(right.motion() == Motion::Stands);

    // It goes on at a run while forward is held.
    const auto walks = rolls(Roll::Forward, 2);
    const auto runs = rolls(Roll::Forward, 2, forward(true));
    CHECK(walks.first.motion() == Motion::RollsForward);
    auto slow = walks.first;
    auto fast = runs.first;
    run(slow, walks.second, world.paths, 0.9F);
    run(fast, runs.second, world.paths, 0.9F);
    CHECK(slow.feet().z == doctest::Approx(2688.0F * 0.9F).epsilon(0.1));
    CHECK(fast.feet().z == doctest::Approx(4704.0F * 0.9F).epsilon(0.12));
}

namespace {

// A block with its top `top` level units over the ground, 40 ahead of a player at the origin, under whatever `above` is.
World ledge(float top, const std::vector<Planes>& above = {}) {
    std::vector<Planes> solids{ground, box({-4000, 0, 40}, {4000, top, 400})};
    solids.insert(solids.end(), above.begin(), above.end());
    return World(solids);
}

struct Climbed {
    std::vector<Motion> motions;
    PlayerMovement player;
    float seconds_on_ledge = 0;
};

// Jumps at what is ahead, with forward held until it is down again.
Climbed jump_at(const World& world, bool runs = false, bool steam_version = false) {
    Climbed climbed{{}, world.player_at({0, rest, 0}, 0.0F, steam_version)};
    auto steering = forward(runs);
    steering.jumps = true;
    for (float left = 5.0F; left > 0.0F; left -= frame) {
        climbed.player.update(frame, steering, world.paths);
        steering.jumps = false;
        if (climbed.motions.empty() || climbed.motions.back() != climbed.player.motion()) {
            climbed.motions.push_back(climbed.player.motion());
        }
        climbed.seconds_on_ledge += climbed.player.climb() ? frame : 0.0F;
        if (!climbed.player.is_airborne()) {
            break;
        }
    }
    return climbed;
}

} // namespace

TEST_CASE("a player that jumps at a wall climbs the ledge on it, if its hands reach it and it has room there") {
    for (const float top : {82.0F, 90.0F, 110.0F, 140.0F, 160.0F}) {
        CAPTURE(top);
        const auto world = ledge(top);
        const auto climbed = jump_at(world);
        CHECK(climbed.motions == std::vector{Motion::Jumps, Motion::Climbs, Motion::Walks});
        CHECK(climbed.player.feet().y == doctest::Approx(top * units + rest));
        CHECK(climbed.player.feet().z == doctest::Approx(40.0F * units + 704.0F).epsilon(0.02));
        CHECK(climbed.seconds_on_ledge == doctest::Approx(1.8667F).epsilon(0.02));
        CHECK(!climbed.player.landed_fall());
        auto after = climbed.player;
        run(after, {}, world.paths, 0.5F);
        CHECK(after.feet().y == doctest::Approx(top * units + rest));
    }
    for (const float top : {90.0F, 140.0F}) {
        CHECK(jump_at(ledge(top), false, true).motions == std::vector{Motion::Jumps, Motion::Climbs, Motion::Walks});
    }
    const auto does_not_climb = [](const World& world, bool runs = false) {
        const auto climbed = jump_at(world, runs);
        CAPTURE(climbed.player.feet().y);
        return std::ranges::find(climbed.motions, Motion::Climbs) == climbed.motions.end();
    };
    // Low enough to jump onto, and out of reach.
    CHECK(does_not_climb(ledge(60.0F), true));
    CHECK(does_not_climb(ledge(180.0F)));
    // Under a ceiling that is too low to stand there, or to jump at all.
    CHECK(does_not_climb(ledge(110.0F, {box({-4000, 110.0F + 100.0F, 40}, {4000, 400, 400})})));
    CHECK(does_not_climb(ledge(110.0F, {box({-4000, 104, -4000}, {4000, 400, 4000})})));
    CHECK(!does_not_climb(ledge(110.0F, {box({-4000, 110.0F + 106.0F, 40}, {4000, 400, 400})})));
    // Too steep to stand on.
    const Planes steep{{{0, 0.6F, -0.8F}, 0.6F * 90.0F - 0.8F * 40.0F, 3}, {{0, 0, -1}, -40, 5}, {{0, 0, 1}, 400, 2}};
    CHECK(does_not_climb(World({ground, steep})));
}

TEST_CASE("somebody on a ledge leaves no room to climb it") {
    auto world = ledge(110.0F);
    world.obstacles.set_creature(7, {358.0F, height}, {0, 110.0F * units + rest, 40.0F * units + 704.0F});
    const auto climbed = jump_at(world);
    CHECK(climbed.motions == std::vector{Motion::Jumps, Motion::Walks});
}

TEST_CASE("nothing moves a player that climbs until it lets go, and then it falls beside the wall") {
    const auto world = ledge(140.0F);
    const auto climbing = [&](float seconds) {
        auto player = world.player_at({0, rest, 0});
        auto steering = forward();
        steering.jumps = true;
        do {
            player.update(frame, steering, world.paths);
            steering.jumps = false;
        } while (player.motion() != Motion::Climbs);
        steering.turn = 10.0F;
        steering.left = true;
        run(player, steering, world.paths, seconds);
        return player;
    };
    auto player = climbing(0.3F);
    CHECK(player.heading() == 0.0F);
    CHECK(!player.can_turn());
    CHECK(player.is_airborne());
    const auto from = player.feet();
    CHECK(from.x == 0.0F);
    player.push({0, 0, -8000});
    run(player, {}, world.paths, 0.1F);
    CHECK(player.feet() == from);
    for (const float seconds : {0.3F, 0.9F, 1.5F}) {
        CAPTURE(seconds);
        auto let_go = climbing(seconds);
        let_go.break_off();
        CHECK(!let_go.climb());
        run(let_go, {}, world.paths, frame);
        CHECK(let_go.motion() == Motion::Stands);
        run(let_go, {}, world.paths, 2.0F);
        CHECK(!let_go.is_airborne());
        const float at = seconds < 1.2F ? 0.0F : 140.0F * units;
        CHECK(let_go.feet().y == doctest::Approx(at + rest));
    }
    auto carried = climbing(0.9F);
    carried.set_position({0, 1000, -2000});
    run(carried, {}, world.paths, 1.0F);
    CHECK(carried.feet() == Vec3{0, rest, -2000});
}

namespace {

constexpr float high_up = 600.0F * units + rest;
constexpr float in_reach = 500.0F;
const simulation::Ladder ladder_on_wall{{0, rest, 200}, {0, high_up, 200}, {0, high_up, 1344}, 0.0F};

// Updates the player until it is off the ladder. Returns the seconds that takes.
float climb(PlayerMovement& player, const World& world, const Steering& steering = {}) {
    float seconds = 0.0F;
    for (; player.is_on_ladder() && seconds < 10.0F; seconds += frame) {
        player.update(frame, steering, world.paths);
    }
    return seconds;
}

} // namespace

TEST_CASE("a player climbs a ladder to the place beside its top, and from there down to its bottom") {
    const auto world = ledge(600.0F);
    const auto& ladder = ladder_on_wall;
    auto player = world.player_at({0, rest, 0}, 300.0F);
    REQUIRE(player.can_climb(ladder, in_reach));
    player.climb(ladder);
    CHECK(!player.can_turn());
    // Nothing but letting go changes the climb.
    Steering steering;
    steering.turn = 10.0F;
    steering.jumps = true;
    steering.rolls = simulation::Roll::Forward;
    player.push({4000, 0, -4000});
    run(player, steering, world.paths, 0.1F);
    CHECK(player.motion() == Motion::ClimbsLadder);
    const float up = 0.1F + climb(player, world, steering);
    CHECK(up == doctest::Approx((200.0F + 1144.0F) / 2688.0F + 600.0F * units / 2560.0F).epsilon(0.03));
    CHECK(player.feet() == ladder.top_exit);
    CHECK(std::abs(std::remainder(player.heading(), 1024.0F)) < 1.0F);
    run(player, {}, world.paths, frame);
    CHECK(player.motion() == Motion::Stands);

    REQUIRE(player.can_climb(ladder, in_reach));
    player.climb(ladder);
    climb(player, world);
    CHECK(player.feet().x == 0.0F);
    CHECK(player.feet().y == doctest::Approx(rest).epsilon(0.01));
    CHECK(player.feet().z == ladder.bottom.z);
    CHECK(!player.is_airborne());
    CHECK(!player.landed_fall());
}

TEST_CASE("a player gets onto a ladder at either end, unless it is too far away, over it or under it") {
    const auto world = ledge(600.0F);
    const auto can_climb = [&](const Vec3& from) {
        return world.player_at(from).can_climb(ladder_on_wall, in_reach);
    };
    CHECK(can_climb({400, rest, 200}));
    CHECK(!can_climb({600, rest, 200}));
    CHECK(can_climb({400, high_up, 1344}));
    CHECK(!can_climb({600, high_up, 1344}));
    CHECK(!can_climb({0, rest, 1344}));
    CHECK(can_climb({0, high_up + 500.0F, 200}));
    CHECK(!can_climb({0, high_up + 600.0F, 200}));
    CHECK(can_climb({0, rest - height - 500.0F, 200}));
    CHECK(!can_climb({0, rest - height - 600.0F, 200}));
}

TEST_CASE("a player on a ladder turns back when it climbs again, and falls when it lets go") {
    const auto world = ledge(600.0F);
    const auto halfway = [&] {
        auto player = world.player_at({0, rest, 200});
        player.climb(ladder_on_wall);
        run(player, {}, world.paths, 2.0F);
        REQUIRE(player.feet().y == doctest::Approx(2.0F * 2560.0F).epsilon(0.03));
        return player;
    };
    auto back = halfway();
    back.climb(ladder_on_wall);
    climb(back, world);
    CHECK(back.feet().y == doctest::Approx(rest).epsilon(0.01));
    CHECK(!back.landed_fall());

    auto keeps_on = halfway();
    climb(keeps_on, world, forward());
    CHECK(keeps_on.feet().y == doctest::Approx(high_up));

    for (const auto to : {&Steering::back, &Steering::left, &Steering::right}) {
        auto lets_go = halfway();
        const float from = lets_go.feet().y;
        Steering steering;
        steering.*to = true;
        lets_go.update(frame, steering, world.paths);
        CHECK(!lets_go.is_on_ladder());
        CHECK(lets_go.is_airborne());
        std::optional<float> fell;
        for (int i = 0; i < 180 && !fell; ++i) {
            lets_go.update(frame, {}, world.paths);
            fell = lets_go.landed_fall();
        }
        REQUIRE(fell);
        CHECK(*fell == doctest::Approx(from - rest).epsilon(0.02));
    }
    auto carried = halfway();
    carried.set_position({0, rest, -2000});
    CHECK(!carried.is_on_ladder());
}

TEST_CASE("a closed hatch stops a player on a ladder, who can still go back down") {
    auto world = World({ground, box({-4000, 0, 40}, {4000, 600, 400}), box({-4000, 200, -400}, {4000, 210, 40})});
    auto player = world.player_at({0, rest, 200});
    player.climb(ladder_on_wall);
    run(player, {}, world.paths, 5.0F);
    CHECK(player.is_on_ladder());
    CHECK(player.feet().y == doctest::Approx(200.0F * units - height).epsilon(0.02));
    player.climb(ladder_on_wall);
    climb(player, world);
    CHECK(player.feet().y == doctest::Approx(rest).epsilon(0.01));
}

TEST_CASE("a player climbs on down from the lower end of a ladder to a floor close under it, and else falls") {
    const auto world = ledge(600.0F);
    for (const float floor_clearance : {1000.0F, 3000.0F}) {
        CAPTURE(floor_clearance);
        auto ladder = ladder_on_wall;
        ladder.bottom.y += floor_clearance;
        auto player = world.player_at({0, high_up, 1344});
        player.climb(ladder);
        climb(player, world);
        const bool falls = floor_clearance > height;
        CHECK(player.is_airborne() == falls);
        CHECK(player.feet().y == doctest::Approx(falls ? ladder.bottom.y : rest).epsilon(0.03));
    }
}

TEST_CASE("a player on a ladder plays its animation without a guard, and a hold stops it there") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    data::ActionTable table;
    table.actions.resize(200);
    table.actions[level::creature_action::climb_ladder].plays = {
        {PlaybackMode::Loop, 81, 81, std::nullopt, 0.0F, 0.0F}};
    const auto world = ledge(600.0F);
    const rules::CombatRules combat_rules(false);
    data::Character character;
    character.hit_points = 1000;
    simulation::PlayerCharacter player(30, {0, rest, 200}, 0.0F, table);
    player.character = &character;
    CHECK(player.animations().contains(81));
    model::AnimationSet set;
    for (const auto number : player.animations()) {
        set.animations[number].duration = 1.0F;
    }
    double now = 0.0;
    player.start(set, now);
    const auto rises_in_tenth = [&](const Steering& steering = {}) {
        const float from = player.movement.feet().y;
        for (int i = 0; i < 6; ++i) {
            now += frame;
            player.update(frame, now, steering, world.paths);
        }
        return player.movement.feet().y - from;
    };
    REQUIRE(player.can_climb(ladder_on_wall, in_reach));
    player.movement.climb(ladder_on_wall);
    rises_in_tenth();
    Steering blocks;
    blocks.blocks = true;
    CHECK(rises_in_tenth(blocks) == doctest::Approx(256.0F).epsilon(0.01));
    CHECK(!player.guards());
    CHECK(player.playing().find(model::Playback::Role::Base)->number == 81);
    player.lose(500, combat_rules);
    CHECK(rises_in_tenth() == doctest::Approx(256.0F).epsilon(0.01));

    character.status_effects.held = character.status_effects.rooted = 1.0F;
    rises_in_tenth();
    CHECK(rises_in_tenth() == 0.0F);
    CHECK(player.movement.is_on_ladder());
    CHECK(!player.can_climb(ladder_on_wall, in_reach));
    character.status_effects = {};
    rises_in_tenth();
    CHECK(rises_in_tenth() == doctest::Approx(256.0F).epsilon(0.01));

    character.hit_points = 0;
    rises_in_tenth();
    CHECK(!player.movement.is_on_ladder());
}

TEST_CASE("a player climbs out of the water onto a bank with a jump") {
    const World world({box({-4000, -464, -4000}, {4000, -400, 4000}), box({-4000, -400, 40}, {4000, 10, 400})},
                      box({-4000, -400, -4000}, {4000, 0, 40}));
    auto player = world.player_at({0, -90.0F * units, -500});
    run(player, forward(), world.paths, 2.0F);
    CHECK(player.swims());
    CHECK(player.feet().z < 40.0F * units);
    auto steering = forward();
    steering.jumps = true;
    player.update(frame, steering, world.paths);
    run(player, forward(), world.paths, 0.2F);
    CHECK(player.motion() == Motion::Climbs);
    CHECK(!player.swims());
    run(player, {}, world.paths, 2.0F);
    CHECK(player.motion() == Motion::Stands);
    CHECK(player.feet().y == doctest::Approx(10.0F * units + rest));
}

TEST_CASE("a player does not turn while it jumps, and does not jump again before it is down") {
    const World world({ground});
    auto player = world.player_at({0, rest, 0});
    Steering steering;
    steering.jumps = true;
    player.update(frame, steering, world.paths);
    CHECK(player.motion() == Motion::Jumps);
    run(player, {}, world.paths, 0.25F);
    const float high = player.feet().y;
    steering.turn = 100.0F;
    steering.pitch = 1000.0F;
    player.update(frame, steering, world.paths);
    CHECK(player.heading() == 0.0F);
    CHECK(player.pitch() == 224.0F);
    CHECK(player.feet().y - high < 30.0F);
}

TEST_CASE("a push throws a player back until a wall or its own end stops it, on top of where it goes") {
    const World world({ground, box({-4000, 0, -400}, {4000, 200, -300})});
    const Vec3 start{0, rest, 0};
    const auto pushed_by = [&](const Vec3& push, float each, const Steering& steering = {}) {
        auto player = world.player_at(start);
        player.push(push);
        run(player, steering, world.paths, 3.0F, each);
        return player.feet();
    };
    // The push carries the player half of the speed it loses before it stops at 480.
    constexpr float distance = (3360.0F - 480.0F) / 2.0F;
    CHECK(pushed_by({3360, 0, 0}, frame).x == doctest::Approx(distance).epsilon(0.02));
    CHECK(pushed_by({3360, 0, 0}, 1.0F / 200.0F).x == doctest::Approx(distance).epsilon(0.02));
    // The vertical part of a push is lost.
    CHECK(pushed_by({3360, 2000, 0}, frame) == pushed_by({3360, 0, 0}, frame));
    // Pushes at the same time add up, to at most 8192.
    auto twice = world.player_at(start);
    twice.push({3360, 0, 0});
    twice.push({3360, 0, 0});
    twice.push({3360, 0, 0});
    run(twice, {}, world.paths, 3.0F);
    CHECK(twice.feet().x == doctest::Approx((8192.0F - 480.0F) / 2.0F).epsilon(0.02));

    const auto at_wall = pushed_by({0, 0, -20000}, frame);
    CHECK(at_wall.z < 0.0F);
    CHECK(at_wall.z > -300.0F * units);
    const auto moving_push = pushed_by({3360, 0, 0}, frame, forward());
    CHECK(moving_push.x == doctest::Approx(distance).epsilon(0.02));
    CHECK(moving_push.z > 7000.0F);

    // It stands while it is pushed.
    auto player = world.player_at(start);
    player.push({3360, 0, 0});
    run(player, {}, world.paths, 0.2F);
    CHECK(player.feet().x > 400.0F);
    CHECK(player.motion() == Motion::Stands);
}

TEST_CASE("a ceiling ends a jump") {
    const World world({ground, box({-4000, 120, -4000}, {4000, 200, 4000})});
    auto player = world.player_at({0, rest, 0});
    const auto cut_short = jump(player, {}, world.paths);
    CHECK(cut_short.highest == doctest::Approx(120.0F * units - height - 2.0F * rest).epsilon(0.02));
    CHECK(cut_short.seconds < 0.6F);
    CHECK(player.feet().y == doctest::Approx(rest));
}

TEST_CASE("a player goes up and down steps, and falls off what is higher") {
    const World world({box({-4000, -124, -4000}, {4000, -60, 4000}), box({-4000, -60, -4000}, {400, 0, 4000}),
                       box({20, 0, -4000}, {60, 40, 4000}), box({60, 0, -4000}, {400, 80, 4000})});
    auto player = world.player_at({0, rest, 0}, 256.0F);
    float max_behind = 0.0F;
    for (int i = 0; i < 60; ++i) {
        player.update(frame, forward(), world.paths);
        max_behind = std::max(max_behind, player.feet().y - player.drawn_feet().y);
    }
    CHECK(player.feet().y == doctest::Approx(80 * units + rest));
    CHECK(player.motion() == Motion::Walks);
    CHECK(max_behind > 100.0F);
    CHECK(max_behind <= 192.0F);
    player.update(frame, {}, world.paths);
    run(player, {}, world.paths, 1.0F);
    CHECK(player.drawn_feet() == player.feet());
    CHECK(player.motion() == Motion::Stands);

    std::vector<Motion> seen;
    std::optional<float> fallen;
    for (int i = 0; i < 180; ++i) {
        player.update(frame, forward(), world.paths);
        if (seen.empty() || seen.back() != player.motion()) {
            seen.push_back(player.motion());
        }
        fallen = player.landed_fall() ? player.landed_fall() : fallen;
    }
    CHECK(seen == std::vector{Motion::Walks, Motion::Falls, Motion::Walks});
    REQUIRE(fallen);
    CHECK(*fallen == doctest::Approx(140.0F * units));
    CHECK(player.feet().y == doctest::Approx(rest - 60.0F * units));
}

TEST_CASE("a player keeps to a slope at its own pace, and slides down one that is too steep") {
    const auto ramp = [](float degrees) {
        const float angle = degrees * 3.14159265F / 180.0F;
        return Planes{{{-std::sin(angle), std::cos(angle), 0}, 0.0F, 3}, {{0, -1, 0}, 64, 4}, {{1, 0, 0}, 3000, 0}};
    };
    const World gentle({ground, ramp(30.0F)});
    auto player = gentle.player_at({16, 16, 0}, 256.0F);
    run(player, forward(), gentle.paths, 1.0F);
    const auto from = player.feet();
    run(player, forward(), gentle.paths, 0.5F);
    CHECK(length(player.feet() - from) == doctest::Approx(1344.0F).epsilon(0.02));
    CHECK(player.feet().y > 1000.0F);
    // Down again: it never leaves the ground.
    Steering turn;
    turn.turn = 512.0F;
    player.update(frame, turn, gentle.paths);
    for (int i = 0; i < 60; ++i) {
        player.update(frame, forward(true), gentle.paths);
        CHECK(!player.is_airborne());
    }
    run(player, {}, gentle.paths, 2.0F);
    const auto stands = player.feet();
    run(player, {}, gentle.paths, 1.0F);
    CHECK(player.feet() == stands);

    const World steep({ground, ramp(55.0F)});
    auto slips = steep.player_at({100 * units, 150 * units, 0}, 256.0F);
    run(slips, {}, steep.paths, 3.0F);
    CHECK(slips.feet().y == doctest::Approx(rest));
    CHECK(slips.feet().x < 0.0F);
}

TEST_CASE("a player swims with its head over the water, dives where it looks and wades out") {
    const World world({box({-4000, -1000, -4000}, {4000, -900, 4000}), box({200, -1000, -4000}, {4000, 0, 4000})},
                      box({-4000, -900, -4000}, {200, -10, 4000}));
    auto player = world.player_at({0, 0, 0}, 256.0F);
    run(player, {}, world.paths, 4.0F);
    CHECK(player.swims());
    CHECK(player.motion() == Motion::Stands);
    const float floats_at = -10.0F * units - 0.8F * height;
    CHECK(player.feet().y == doctest::Approx(floats_at).epsilon(0.02));

    auto diver = player;
    Steering down = forward();
    down.pitch = 500.0F;
    diver.update(frame, down, world.paths);
    down.pitch = 0.0F;
    run(diver, down, world.paths, 1.0F);
    CHECK(diver.motion() == Motion::Swims);
    CHECK(diver.feet().y < floats_at - 800.0F);
    CHECK(speed_over_second(world.player_at({-3000 * units, floats_at, 0}, 256.0F), forward(), world.paths) ==
          doctest::Approx(2688.0F * 0.66F).epsilon(0.05));

    // The shore is too high to step onto: a jump in the water lifts it far enough.
    run(player, forward(), world.paths, 3.0F);
    CHECK(player.swims());
    for (int i = 0; i < 5 && player.feet().y < 0.0F; ++i) {
        auto steering = forward();
        steering.jumps = true;
        player.update(frame, steering, world.paths);
        run(player, forward(), world.paths, 1.0F);
    }
    CHECK(!player.swims());
    CHECK(player.feet().y == doctest::Approx(rest));
}

TEST_CASE("a player falls into water or lava from 512 units over it, and jumps into it from less") {
    World world({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, 0, 4000}));
    for (const int contents : {-3, -5}) {
        world.bsp.leaves[1].contents = contents;
        for (const float from : {400.0F, 600.0F, 3000.0F}) {
            CAPTURE(contents);
            CAPTURE(from);
            auto player = world.player_at({0, from, 0});
            int falls = 0;
            for (int i = 0; i < 120; ++i) {
                player.update(frame, {}, world.paths);
                falls += player.landed_in_liquid() ? 1 : 0;
            }
            CHECK(player.swims() == (contents == -3));
            CHECK(falls == (from < 512.0F ? 0 : 1));
        }
    }
}

TEST_CASE("a player stays at the surface until it looks far down, and then keeps its depth while it swims") {
    const World lake({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, 0, 4000}));
    const auto looks = [](float pitch) {
        Steering steering = forward();
        steering.pitch = pitch - 60.0F;
        return steering;
    };
    const float floats_at = -0.8F * height;
    for (const float pitch : {60.0F, 130.0F}) {
        CAPTURE(pitch);
        auto swimmer = lake.player_at({0, floats_at, 0});
        swimmer.update(frame, looks(pitch), lake.paths);
        run(swimmer, forward(), lake.paths, 5.0F);
        CHECK(swimmer.feet().y == doctest::Approx(floats_at).epsilon(0.001));
        CHECK(swimmer.tilt() == 0.0F);
    }
    auto diver = lake.player_at({0, floats_at, 0});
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

TEST_CASE("the body of a player under water leans to where it looks") {
    const World lake({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, 0, 4000}));
    const auto tilt_at = [&](float pitch, Steering steering) {
        auto player = lake.player_at({0, -400.0F * units, 0});
        auto looks = steering;
        looks.pitch = pitch - 60.0F;
        player.update(frame, looks, lake.paths);
        CHECK(std::abs(player.tilt()) <= 256.0F * frame * 1.001F);
        run(player, steering, lake.paths, 1.0F);
        return player.tilt();
    };
    CHECK(tilt_at(0.0F, forward()) == 64.0F);
    CHECK(tilt_at(100.0F, forward()) == 164.0F);
    CHECK(tilt_at(224.0F, forward()) == doctest::Approx(256.0F));
    CHECK(tilt_at(-150.0F, forward()) == 0.0F);
    CHECK(tilt_at(100.0F, {}) == 0.0F);

    Steering hovers;
    hovers.has_underwater_tilt = true;
    CHECK(tilt_at(100.0F, hovers) == 100.0F);
    CHECK(tilt_at(-150.0F, hovers) == -150.0F);

    data::ActionTable table;
    simulation::PlayerCharacter swimmer(30, {0, -400.0F * units, 0}, 256.0F, table);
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

TEST_CASE("a player does not run in water, however deep, and jumps from it as from a walk") {
    const auto lake = [](float bottom) {
        return World({box({-4000, bottom - 100.0F, -4000}, {4000, bottom, 4000})},
                     box({-4000, bottom, -4000}, {4000, 0, 4000}));
    };
    const World shallow = lake(-30.0F);
    auto player = shallow.player_at({0, -30.0F * units + rest, 0});
    CHECK(speed_over_second(player, forward(true), shallow.paths) == doctest::Approx(2688.0F).epsilon(0.003));
    run(player, forward(true), shallow.paths, 1.0F);
    CHECK(player.wades());
    CHECK(player.motion() == Motion::Walks);
    CHECK(jump(player, forward(true), shallow.paths).highest == doctest::Approx(754.0F).epsilon(0.02));

    const World deep = lake(-1000.0F);
    auto swimmer = deep.player_at({0, -0.8F * height, 0});
    CHECK(speed_over_second(swimmer, forward(true), deep.paths) == doctest::Approx(2688.0F * 0.66F).epsilon(0.05));
    run(swimmer, forward(true), deep.paths, 1.0F);
    CHECK(!swimmer.wades());

    // It runs again once it is out.
    const World shore({box({-4000, -100, -4000}, {4000, -10, 4000}), box({-4000, -100, 200}, {4000, 0, 4000})},
                      box({-4000, -10, -4000}, {4000, -2, 200}));
    auto leaves = shore.player_at({0, -10.0F * units + rest, 0});
    run(leaves, forward(true), shore.paths, 0.5F);
    CHECK(leaves.motion() == Motion::Walks);
    run(leaves, forward(true), shore.paths, 2.5F);
    CHECK(!leaves.wades());
    CHECK(leaves.motion() == Motion::Runs);
}

TEST_CASE("one that is under water sinks, and one in lava stands on it") {
    World world({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, -10, 4000}));
    auto diver = world.player_at({0, -400.0F * units, 0});
    Steering levelled;
    levelled.pitch = -60.0F;
    diver.update(frame, levelled, world.paths);
    const float high = diver.feet().y;
    run(diver, {}, world.paths, 1.0F);
    CHECK(diver.feet().y == doctest::Approx(high - 500.0F).epsilon(0.01));

    world.bsp.leaves[1].contents = -5;
    auto player = world.player_at({0, 0, 0});
    run(player, {}, world.paths, 2.0F);
    CHECK(!player.swims());
    CHECK(player.feet().y >= -10.0F * units);
    CHECK(player.feet().y < 0.0F);
}

TEST_CASE("one just over the ground can still jump, and one that falls out of the level is put back") {
    const World world({box({-4000, -64, -4000}, {0, 0, 4000})});
    for (const float height_over_ground : {200.0F, 900.0F}) {
        auto player = world.player_at({-100 * units, height_over_ground, 0});
        player.update(frame, {}, world.paths);
        CHECK(player.is_airborne());
        Steering jumps;
        jumps.jumps = true;
        player.update(frame, jumps, world.paths);
        CHECK((player.motion() == Motion::Jumps) == (height_over_ground < 256.0F));
    }
    auto player = world.player_at({-20 * units, rest, 0}, 256.0F);
    float lowest = 0.0F;
    for (int i = 0; i < 240; ++i) {
        player.update(frame, forward(), world.paths);
        lowest = std::min(lowest, player.feet().y);
        if (lowest < -60000.0F && player.feet().y > -100.0F) {
            break;
        }
    }
    CHECK(lowest < -60000.0F);
    CHECK(player.feet().y == doctest::Approx(rest));
    CHECK(player.feet().x <= 0.0F);
}

TEST_CASE("a player walks round a creature that stands in its way, and is pushed by one that comes") {
    World world({ground});
    const auto body = simulation::target_at({}).body;
    world.obstacles.set_creature(8, body, {2000, rest, 60});
    auto player = world.player_at({0, rest, 0}, 256.0F);
    float nearest = 1.0e9F;
    for (int i = 0; i < 120; ++i) {
        player.update(frame, forward(), world.paths);
        nearest = std::min(nearest, std::hypot(player.feet().x - 2000.0F, player.feet().z - 60.0F));
    }
    CHECK(nearest > 2.0F * body.radius - 1.0F);
    CHECK(player.feet().x > 3000.0F);

    auto stands = world.player_at({0, rest, 0});
    world.obstacles.set_creature(8, body, {-600, rest, 0});
    stands.update(frame, {}, world.paths);
    CHECK(stands.feet().x == doctest::Approx(2.0F * body.radius - 600.0F));
}

TEST_CASE("a player gets about on the overworld, and no further than its edge") {
    const simulation::Paths paths([](const Vec3& feet, const simulation::Obstacles&) { return feet.x * 0.5F; },
                                  [](const Vec3& place) { return place.z > 50000.0F && place.y < 40000.0F; });
    PlayerMovement player({20000, 10000, 20000}, 256.0F, simulation::target_at({}).body);
    run(player, forward(), paths, 1.0F);
    CHECK(player.feet().y == doctest::Approx(player.feet().x * 0.5F));
    CHECK(player.motion() == Motion::Walks);
    PlayerMovement edge_player({1000, 500, 20000}, 768.0F, simulation::target_at({}).body);
    run(edge_player, forward(), paths, 2.0F);
    CHECK(edge_player.feet().x == 256.0F);
    PlayerMovement in_lake({20000, 10000, 60000}, 0.0F, simulation::target_at({}).body);
    run(in_lake, {}, paths, 1.0F);
    CHECK(in_lake.swims());
}

TEST_CASE("a player swings in the combo of its weapon stance, and each hit lands after its time") {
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
    // player is not ready.
    const auto fight = [&](float attack_speed, std::vector<float> clicks, std::uint8_t style = 0) {
        simulation::PlayerCharacter player(30, {0, rest, 0}, 0.0F, table, style);
        CHECK(player.style() == style);
        CHECK(player.animations().contains(175));
        CHECK(player.animations().contains(176));
        CHECK(player.animations().contains(177) == (style != 0));
        double now = 0.0;
        player.start(set, now);
        std::vector<std::optional<Swung>> swung;
        for (const float seconds : clicks) {
            for (float left = seconds; left > frame / 2.0F; left -= frame) {
                now += frame;
                player.update(frame, now, {}, world.paths);
                player.take_hit();
            }
            player.strike(wait, attack_speed);
            now += frame;
            player.update(frame, now, {}, world.paths);
            const auto* over = player.playing().find(model::Playback::Role::Overlay);
            if (over == nullptr || over->started < now - frame / 2.0) {
                swung.emplace_back();
                continue;
            }
            auto ahead = player;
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
    // The first swing keeps the player busy for 0.8 seconds. A click in the 0.3 seconds after that gives the second
    // swing, and a later click gives the first again.
    auto swung = fight(1.0F, {0.1F, 0.4F, 0.5F, 0.3F, 0.4F, 1.3F});
    REQUIRE(swung.size() == 6);
    CHECK(is(swung[0], 175, 0.65F, 256.0F));
    CHECK(!swung[1]);
    CHECK(is(swung[2], 176, 0.5F, 0.0F));
    // The second swing keeps the player busy only for the attack delay.
    CHECK(!swung[3]);
    CHECK(is(swung[4], 175, 0.65F, 256.0F));
    CHECK(is(swung[5], 175, 0.65F, 256.0F));

    // Swinging twice as fast does not shorten the attack delay.
    swung = fight(2.0F, {0.1F, 0.3F, 0.2F});
    CHECK(is(swung[0], 175, 0.325F, 256.0F));
    CHECK(!swung[1]);
    CHECK(is(swung[2], 176, 0.25F, 0.0F));

    // With a weapon in one hand the combo has three swings, each of which keeps the player busy for less than the
    // attack delay. A click after 0.4 seconds continues the combo, and after the third swing the player waits as after
    // the first.
    swung = fight(1.0F, {0.1F, 0.3F, 0.15F, 0.45F, 0.45F, 0.2F}, 1);
    REQUIRE(swung.size() == 6);
    CHECK(is(swung[0], 175, 0.43F, 256.0F));
    CHECK(!swung[1]);
    CHECK(is(swung[2], 176, 0.36F, 0.0F));
    CHECK(is(swung[3], 177, 0.33F, 0.0F));
    CHECK(!swung[4]);
    CHECK(is(swung[5], 175, 0.43F, 256.0F));
}

TEST_CASE("a player strikes in the air as it leaps there, a quarter harder while a jump lasts, and not in a roll") {
    data::ActionTable table;
    table.actions.resize(200);
    const World world({ground, box({-4000, -4000, 200}, {4000, -3000, 4000})});
    // The first hit of a strike `after` seconds of `steering`, whose jump and roll are asked for once.
    const auto hit = [&](Steering steering, float after, float z = 0.0F) {
        steering.agility.athletics = 5;
        simulation::PlayerCharacter player(30, {0, rest, z}, 0.0F, table, 1);
        double now = 0.0;
        const auto live = [&] {
            now += frame;
            player.update(frame, now, steering, world.paths);
            steering.jumps = false;
            steering.rolls.reset();
        };
        for (float left = after; left > frame / 2.0F; left -= frame) {
            live();
        }
        player.strike(0.5F, 1.0F);
        auto landing = player.take_hit();
        for (float left = 1.0F; left > 0.0F && !landing; left -= frame) {
            live();
            landing = player.take_hit();
        }
        return landing;
    };
    Steering jumps;
    jumps.jumps = true;
    auto landing = hit(jumps, 0.1F);
    REQUIRE(landing);
    CHECK(landing->style == 1);
    CHECK(landing->bonus.damage_bonus_percent == 25);
    // The jump is over when this one lands.
    landing = hit(jumps, 0.5F);
    REQUIRE(landing);
    CHECK(landing->style == 1);
    CHECK(landing->bonus.damage_bonus_percent == 0);

    auto left_offset = jumps;
    left_offset.left = true;
    landing = hit(left_offset, frame);
    REQUIRE(landing);
    CHECK(landing->style == 0x1B);
    auto backwards = jumps;
    backwards.back = true;
    landing = hit(backwards, 0.1F);
    REQUIRE(landing);
    CHECK(landing->style == 1);
    CHECK(landing->bonus.damage_bonus_percent == 0);
    // It walks off the edge and falls.
    landing = hit(forward(), 1.0F, 4000.0F * units - 256.0F);
    REQUIRE(landing);
    CHECK(landing->style == 0x15);

    Steering rolls;
    rolls.rolls = simulation::Roll::Forward;
    CHECK(!hit(rolls, 0.1F));
}

TEST_CASE("the move that ends a combo roots a player and lands more than once, and the Steam release starts it on "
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
    const auto live = [&](simulation::PlayerCharacter& player, float seconds, const Steering& steering = {}) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            player.update(frame, now, steering, world.paths);
        }
    };
    const auto made = [&](std::uint8_t style) {
        simulation::PlayerCharacter player(30, {0, rest, 0}, 0.0F, table, style);
        player.start(set, now);
        live(player, 0.1F);
        return player;
    };
    const auto shown_by = [](const simulation::PlayerCharacter& player) {
        const auto* over = player.playing().find(model::Playback::Role::Overlay);
        return over != nullptr ? over->number : -1;
    };
    const rules::PlayerAttacker skilled{.steam_version = true, .skilled = true};
    Steering holds;
    holds.is_strike_held = true;

    SUBCASE("a button held for 0.4 seconds after a move starts the last one, and roots the player for 1.4") {
        auto character = made(one_weapon);
        character.strike(wait, 1.0F, skilled);
        live(character, 0.2F, holds);
        CHECK(shown_by(character) == 175);
        CHECK(!character.take_held_combo_state());
        // A click does nothing while that time runs.
        character.strike(wait, 1.0F, skilled);
        live(character, 0.25F, holds);
        CHECK(shown_by(character) == 175);
        const auto combo_state = character.take_held_combo_state();
        REQUIRE(combo_state);
        CHECK(*combo_state == 0x40);
        CHECK(!character.take_held_combo_state());
        while (character.take_hit()) {
        }

        auto held = skilled;
        held.combo_state = *combo_state;
        character.strike(wait, 1.0F, held);
        live(character, frame);
        CHECK(shown_by(character) == 178);
        const auto feet = character.movement.feet();
        const float heading = character.movement.heading();
        auto walks = forward();
        walks.turn = 1.0F;
        live(character, 1.0F, walks);
        CHECK(character.movement.feet() == feet);
        CHECK(character.movement.heading() != heading);
        const auto first = character.take_hit();
        const auto second = character.take_hit();
        REQUIRE(first);
        REQUIRE(second);
        CHECK(first->style == 0x1A);
        CHECK(first->bonus == rules::StyleBonus{4, 100, 256.0F});
        CHECK(!first->second);
        CHECK(second->second);
        CHECK(!character.take_hit());
        live(character, 0.6F, forward());
        CHECK(length(character.movement.feet() - feet) > 100.0F);
    }
    SUBCASE("a button that is let go starts nothing, and the next click goes on with the combo") {
        auto character = made(one_weapon);
        character.strike(wait, 1.0F, skilled);
        live(character, 0.45F);
        CHECK(!character.take_held_combo_state());
        character.strike(wait, 1.0F, skilled);
        live(character, frame);
        CHECK(shown_by(character) == 176);
    }
    SUBCASE("the Collector's Edition starts nothing on a held button") {
        auto character = made(one_weapon);
        character.strike(wait, 1.0F, {.skilled = true});
        live(character, 1.0F, holds);
        CHECK(!character.take_held_combo_state());
    }
    SUBCASE("each sweep lands on what is in its arc, the later the further along, and attack speed shortens that") {
        auto character = made(pair);
        constexpr std::size_t reached = 7;
        std::vector<rules::Hit::Sweep> asked;
        const auto in_arc = [&](const rules::Hit::Sweep& sweep) {
            asked.push_back(sweep);
            return std::vector<simulation::Swept>{{reached, 0.5F}};
        };
        // The last move of a pair hits at 0.73 and 0.76 seconds, and sweeps each weapon to its side from 1.1 on,
        // in 0.16 seconds.
        character.strike(wait, 2.0F, {.combo_state = 0x3F, .skilled = true}, in_arc);
        CHECK(asked == std::vector<rules::Hit::Sweep>{{0, 256, 0.16F}, {1024, 768, 0.16F}});
        struct Landed {
            float after;
            simulation::PlayerLanding landing;
        };
        std::vector<Landed> landed;
        for (float after = frame; after < 1.0F; after += frame) {
            live(character, frame);
            while (const auto landing = character.take_hit()) {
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

TEST_CASE("a light stagger keeps a player from attacking and shows over what it does, and a heavy one stops it") {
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
    simulation::PlayerCharacter player(30, {0, rest, 0}, 0.0F, table);
    player.character = &character;
    CHECK(player.animations().contains(42));
    CHECK(player.animations().contains(43));
    model::AnimationSet set;
    for (const auto number : player.animations()) {
        set.animations[number].duration = 0.5F;
    }
    double now = 0.0;
    player.start(set, now);
    const auto is_hit_within = [&](float seconds, const Steering& steering = {}) {
        bool lands = false;
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            player.update(frame, now, steering, world.paths);
            lands = player.take_hit() || lands;
        }
        return lands;
    };
    const auto plays = [&](Role role) {
        const auto* played = player.playing().find(role);
        return played != nullptr ? static_cast<int>(played->number) : -1;
    };

    // A fist swing lands after 0.65 seconds, unless damage comes first. This damage can be divided by 3 once before
    // it reaches 0, and the player keeps walking.
    player.strike(wait, 1.0F);
    CHECK(!is_hit_within(0.3F));
    player.lose(2, combat_rules);
    CHECK(character.hit_points == 998);
    auto from = player.movement.feet();
    CHECK(!is_hit_within(0.1F, forward()));
    CHECK(plays(Role::Overlay) == 42);
    CHECK(plays(Role::Base) == 1);
    CHECK(length(player.movement.feet() - from) > 10.0F);
    CHECK(!is_hit_within(1.0F));

    // A player that rolls loses hit points without a stagger, and starts no attack.
    is_hit_within(3.0F);
    Steering rolls;
    rolls.rolls = simulation::Roll::Forward;
    rolls.agility.athletics = 2;
    CHECK(!is_hit_within(frame, rolls));
    player.lose(27, combat_rules);
    player.strike(wait, 1.0F);
    CHECK(!is_hit_within(0.8F));
    CHECK(plays(Role::Overlay) == -1);
    CHECK(player.movement.motion() == Motion::RollsForward);
    character.hit_points = 998;

    // For 0.2 seconds after such a hit it does not swing.
    is_hit_within(3.0F);
    player.lose(2, combat_rules);
    player.strike(wait, 1.0F);
    CHECK(!is_hit_within(1.0F));
    player.strike(wait, 1.0F);
    CHECK(is_hit_within(0.7F));

    // Damage that can be divided by 3 four times before it reaches 0 stops the player for 1.3 seconds.
    is_hit_within(3.0F);
    player.strike(wait, 1.0F);
    CHECK(!is_hit_within(0.3F));
    player.lose(27, combat_rules);
    from = player.movement.feet();
    CHECK(!is_hit_within(frame, forward()));
    CHECK(plays(Role::Base) == 43);
    player.strike(wait, 1.0F);
    CHECK(!is_hit_within(1.2F, forward()));
    CHECK(length(player.movement.feet() - from) < 1.0F);
    is_hit_within(0.3F, forward());
    CHECK(length(player.movement.feet() - from) > 10.0F);
}

TEST_CASE("a player holds its guard up by the rule of each release, goes slowly behind it and stands as in a fight") {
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
    loops(action::guard_left, 27);
    loops(action::guard_right, 28);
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
            : player(30, {0, rest, 0}, 0.0F, actions), world(&in) {
            character.hit_points = 1000;
            player.character = &character;
            for (const auto number : player.animations()) {
                set.animations[number].duration = 0.5F;
            }
            player.start(set, now);
        }
        // Returns whether an attack of the player lands within `seconds`.
        bool live(float seconds, const rules::Guard& rules, Steering steering = {}) {
            bool lands = false;
            for (float left = seconds; left > frame / 2.0F; left -= frame) {
                now += frame;
                player.hold_guard(steering.blocks, rules);
                player.update(frame, now, steering, world->paths);
                steering.jumps = false;
                lands = player.take_hit() || lands;
            }
            return lands;
        }
        int plays(Role role = Role::Base) const {
            const auto* played = player.playing().find(role);
            return played != nullptr ? static_cast<int>(played->number) : -1;
        }
        float playing_speed() const {
            const auto* played = player.playing().find(Role::Base);
            return played != nullptr ? played->speed : 0.0F;
        }
        float speed(const rules::Guard& rules, const Steering& steering) {
            live(2.0F, rules, steering);
            const auto from = player.movement.feet();
            live(1.0F, rules, steering);
            return length(player.movement.feet() - from);
        }

        data::Character character;
        simulation::PlayerCharacter player;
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
        auto& player = fighting.player;
        CHECK(player.animations().contains(21));
        CHECK(player.animations().contains(45));
        fighting.live(frame, rules, blocks);
        CHECK(player.guards());
        CHECK(fighting.plays() == 21);

        // With the guard up, the player walks at 0.45 of its speed, sidesteps at 0.6 and walks back at full speed, and
        // it does not jump.
        CHECK(fighting.speed(rules, going(&Steering::forward)) == doctest::Approx(2688.0F * 0.45F).epsilon(0.02));
        CHECK(fighting.plays() == 45);
        CHECK(fighting.playing_speed() == 1.0F);
        fighting.live(0.5F, rules, going(&Steering::forward, &Steering::right));
        CHECK(fighting.plays() == 45);
        CHECK(fighting.speed(rules, going(&Steering::right)) == doctest::Approx(1650.0F * 0.6F).epsilon(0.02));
        CHECK(fighting.plays() == 28);
        // Moving diagonally backwards uses the sidestep.
        fighting.live(0.5F, rules, going(&Steering::back, &Steering::right));
        CHECK(fighting.plays() == 28);
        CHECK(fighting.speed(rules, going(&Steering::left)) == doctest::Approx(1650.0F * 0.6F).epsilon(0.02));
        CHECK(fighting.plays() == 27);
        CHECK(fighting.speed(rules, going(&Steering::back)) == doctest::Approx(1056.0F).epsilon(0.02));
        CHECK(fighting.plays() == 29);
        fighting.live(1.0F, rules, blocks);
        CHECK(fighting.plays() == 21);
        fighting.live(frame, rules, going(&Steering::jumps));
        CHECK(!player.movement.is_airborne());
        // Nor does it roll.
        auto rolls = blocks;
        rolls.rolls = simulation::Roll::Forward;
        rolls.agility.athletics = 2;
        fighting.live(frame, rules, rolls);
        CHECK(player.movement.motion() == Motion::Stands);

        // No swing starts while the guard is up.
        player.strike(wait, 1.0F);
        CHECK(!fighting.live(1.0F, rules, blocks));
        CHECK(player.guards());

        // It comes down with the button, and the player goes as before.
        fighting.live(frame, rules);
        CHECK(!player.guards());
        CHECK(fighting.plays() == 0);
        CHECK(fighting.speed(rules, forward(true)) == doctest::Approx(4704.0F).epsilon(0.02));
        fighting.live(1.0F, rules);

        // A press during a swing raises the guard once the attack delay is over.
        player.strike(wait, 1.0F);
        fighting.live(0.4F, rules, blocks);
        CHECK(!player.guards());
        CHECK(fighting.live(0.3F, rules, blocks));
        CHECK(!player.guards());
        fighting.live(0.2F, rules, blocks);
        CHECK(player.guards());

        // Staggering lowers the guard, and raising it again takes a new press.
        player.lose(2, collectors);
        fighting.live(1.0F, rules, blocks);
        CHECK(!player.guards());
        fighting.live(frame, rules);
        fighting.live(frame, rules, blocks);
        CHECK(player.guards());

        // The guard drops by itself after one to two seconds, and then also needs a new press.
        for (int press = 0; press < 20; ++press) {
            fighting.live(frame, timed);
            fighting.live(0.95F, timed, blocks);
            REQUIRE(player.guards());
            fighting.live(1.1F, timed, blocks);
            REQUIRE(!player.guards());
        }
        fighting.live(1.0F, timed, blocks);
        CHECK(!player.guards());

        // Without combat rules, the block input has no effect.
        Fighting peaceful(table, world);
        peaceful.player.update(frame, frame, blocks, world.paths);
        CHECK(!peaceful.player.guards());
    }

    SUBCASE("in the Steam release") {
        const auto rules = steam.guard();
        Fighting fighting(table, world);
        auto& player = fighting.player;
        fighting.live(frame, rules, blocks);
        CHECK(player.guards());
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
        CHECK(player.guards());
        CHECK(fighting.plays() == 21);
        CHECK(fighting.playing_speed() == 1.0F);

        // The player can jump with the guard up.
        fighting.live(frame, rules, going(&Steering::jumps));
        CHECK(player.movement.is_airborne());
        CHECK(player.guards());
        CHECK(fighting.plays() == 7);
        fighting.live(2.0F, rules, blocks);
        CHECK(!player.movement.is_airborne());
        CHECK(fighting.plays() == 21);
        // It rolls behind it as well.
        auto rolls = blocks;
        rolls.rolls = simulation::Roll::Forward;
        rolls.agility.athletics = 2;
        fighting.live(frame, rules, rolls);
        CHECK(player.movement.motion() == Motion::RollsForward);
        CHECK(player.guards());
        fighting.live(2.0F, rules, blocks);
        CHECK(player.movement.motion() == Motion::Stands);

        // A swing lowers the guard, which goes up again after the attack delay while the button is held.
        player.strike(wait, 1.0F);
        fighting.live(frame, rules, blocks);
        CHECK(!player.guards());
        CHECK(fighting.plays(Role::Overlay) == 175);
        CHECK(fighting.live(0.7F, rules, blocks));
        fighting.live(0.2F, rules, blocks);
        CHECK(player.guards());

        // The same happens after a stagger.
        player.lose(100, steam);
        fighting.live(frame, rules, blocks);
        CHECK(!player.guards());
        fighting.live(2.0F, rules, blocks);
        CHECK(player.guards());
    }

    SUBCASE("one to fight ahead has it stand as in a fight, and pass no time") {
        Fighting fighting(table, world);
        auto& player = fighting.player;
        CHECK(player.animations().contains(simulation::creature_stance::fighting));
        player.face(100, false);
        for (int i = 0; i < 600; ++i) {
            fighting.live(frame, collectors.guard());
            REQUIRE(fighting.plays() == 9);
        }
        fighting.live(0.5F, collectors.guard(), forward());
        CHECK(fighting.plays() == 1);
        // With a bow in hand it stands in another way.
        player.face(100, true);
        fighting.live(1.0F, collectors.guard());
        CHECK(fighting.plays() == 62);
        player.face(std::nullopt, true);
        fighting.live(1.0F, collectors.guard());
        CHECK(fighting.plays() == 0);
    }

    SUBCASE("it drinks a potion with its guard down, and is busy with it for a time") {
        table.actions[level::creature_action::use_item].plays = {
            {data::ActionTable::PlaybackMode::Overlay, 152, 152, std::nullopt, 0.0F, 0.0F}};
        Fighting fighting(table, world);
        auto& player = fighting.player;
        fighting.live(1.0F, collectors.guard(), blocks);
        CHECK(player.guards());
        CHECK(!player.can_use_items());
        fighting.live(frame, collectors.guard());
        // In Steam the use lowers the guard.
        fighting.live(1.0F, steam.guard(), blocks);
        CHECK(player.guards());
        REQUIRE(player.can_use_items());
        player.use_item(1.8F);
        fighting.live(frame, steam.guard(), blocks);
        CHECK(!player.guards());
        CHECK(fighting.plays(Role::Overlay) == 152);
        CHECK(!player.can_use_items());
        player.strike(wait, 1.0F);
        CHECK(!fighting.live(1.7F, steam.guard()));
        CHECK(!player.can_use_items());
        fighting.live(0.2F, steam.guard());
        CHECK(player.can_use_items());
        player.strike(wait, 1.0F);
        CHECK(fighting.live(1.0F, steam.guard()));
        fighting.character.hit_points = 0;
        CHECK(!player.can_use_items());
    }

    SUBCASE("at work at a prop it bends over the prop and does nothing else, until it is let go or a hit stops it") {
        loops(action::work_at_prop, 115);
        table.actions[action::stagger_heavy].plays = {{PlaybackMode::Once, 43, 43, std::uint8_t{0}, 0.0F, 0.0F}};
        Fighting fighting(table, world);
        auto& player = fighting.player;
        CHECK(player.animations().contains(115));
        fighting.live(1.0F, collectors.guard());
        player.set_working_at_prop(true);
        fighting.live(frame, collectors.guard());
        CHECK(fighting.plays() == 115);
        const auto from = player.movement.feet();
        auto walks = forward();
        walks.turn = 100.0F;
        fighting.live(1.0F, collectors.guard(), walks);
        CHECK(length(player.movement.feet() - from) < 1.0F);
        CHECK(player.movement.heading() == 0.0F);
        CHECK(!player.can_turn());
        CHECK(!player.can_use_items());
        player.strike(wait, 1.0F);
        CHECK(!fighting.live(1.0F, collectors.guard(), blocks));
        CHECK(!player.guards());
        CHECK(fighting.plays() == 115);

        player.set_working_at_prop(false);
        fighting.live(frame, collectors.guard());
        CHECK(fighting.plays() == 0);
        fighting.live(0.5F, collectors.guard(), forward());
        CHECK(fighting.plays() == 1);
        CHECK(length(player.movement.feet() - from) > 10.0F);

        // A heavy stagger ends the work: the player stands when it has recovered.
        player.set_working_at_prop(true);
        fighting.live(0.5F, collectors.guard());
        CHECK(fighting.plays() == 115);
        player.lose(27, collectors);
        fighting.live(frame, collectors.guard());
        CHECK(!player.is_working_at_prop());
        CHECK(fighting.plays() == 43);
        fighting.live(1.5F, collectors.guard());
        CHECK(fighting.plays() == 0);
    }

    SUBCASE("dressed again, it stops what its model plays and eases into standing, and its attack still lands") {
        table.actions[action::stand].plays.front().ease = 0.3F;
        table.actions[action::stand].plays.front().mirrored = 43;
        Fighting fighting(table, world);
        auto& player = fighting.player;
        const auto swings = [&] {
            fighting.live(2.0F, collectors.guard());
            player.strike(wait, 1.0F);
            fighting.live(frame, collectors.guard());
            REQUIRE(fighting.plays(Role::Overlay) == 175);
        };
        // The player as it was made stands at once.
        CHECK(!player.playing().find(Role::Base)->in);
        swings();
        // Another model alone goes on with what the player plays.
        player.start(fighting.set, fighting.now);
        CHECK(fighting.plays(Role::Overlay) == 175);

        player.redress(player.style(), false);
        CHECK(player.playing().layers.empty());
        player.start(fighting.set, fighting.now);
        REQUIRE(player.playing().layers.size() == 1);
        CHECK(fighting.plays() == 0);
        const auto& standing = *player.playing().find(Role::Base);
        REQUIRE(standing.in);
        CHECK(standing.in->from == doctest::Approx(fighting.now));
        CHECK(standing.in->to == doctest::Approx(fighting.now + 0.3));
        CHECK(fighting.live(1.0F, collectors.guard()));

        SUBCASE("a right-handed one is mirrored, and so are its animations") {
            CHECK(!player.drawn().mirrored);
            player.redress(player.style(), true);
            player.start(fighting.set, fighting.now);
            CHECK(fighting.plays() == 43);
            CHECK(player.drawn().mirrored);
        }

        SUBCASE("another weapon stance breaks its swing off as well") {
            swings();
            player.redress(5, false);
            CHECK(player.style() == 5);
            player.start(fighting.set, fighting.now);
            CHECK(fighting.plays(Role::Overlay) == -1);
            CHECK(!fighting.live(1.0F, collectors.guard()));
            CHECK(fighting.plays() == 0);
        }
    }
}

TEST_CASE("a player coughs without a break for as long as it is ill, and no longer") {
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
    simulation::PlayerCharacter player(30, {0, rest, 0}, 0.0F, table);
    player.character = &character;
    model::AnimationSet set;
    for (const auto number : player.animations()) {
        set.animations[number].duration = 0.5F;
    }
    double now = 0.0;
    player.start(set, now);
    const auto pass = [&](float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            player.update(frame, now, {}, world.paths);
        }
    };
    const auto shows_cough = [&] {
        const auto& layers = player.playing().layers;
        return std::any_of(layers.begin(), layers.end(), [](const auto& layer) { return layer.number == 81; });
    };
    auto& illness_seconds = character.status_effects.conditions[static_cast<std::size_t>(data::Condition::Ill)];

    illness_seconds = 5.0F;
    pass(frame);
    REQUIRE(player.playing().find(Role::OverlayLoop) != nullptr);
    const auto cough = *player.playing().find(Role::OverlayLoop);
    CHECK(cough.number == 81);
    pass(4.0F);
    REQUIRE(player.playing().find(Role::OverlayLoop) != nullptr);
    CHECK(player.playing().find(Role::OverlayLoop)->started == cough.started);

    illness_seconds = 0.0F;
    pass(frame);
    CHECK(player.playing().find(Role::OverlayLoop) == nullptr);
    pass(0.5F);
    CHECK(!shows_cough());

    illness_seconds = 5.0F;
    pass(1.0F);
    CHECK(shows_cough());
    character.hit_points = 0;
    pass(0.5F);
    CHECK(!shows_cough());
}

TEST_CASE("a player gets up before a hold ends, falls again when it is held anew, and dies even while it is frozen") {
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
    once(rules::action::rise_from_paralysis, 232, 0);
    once(rules::action::stunned, 236, 237);
    once(rules::action::rise_from_stun, 239, 0);
    const World world({ground});
    data::Character character;
    character.hit_points = 1000;
    simulation::PlayerCharacter player(30, {0, rest, 0}, 0.0F, table);
    player.character = &character;
    model::AnimationSet set;
    for (const auto number : player.animations()) {
        set.animations[number].duration = 0.5F;
    }
    set.animations[232].duration = 1.25F;
    double now = 0.0;
    player.start(set, now);
    auto& on = character.status_effects;
    const auto plays_after = [&](float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            player.update(frame, now, {}, world.paths);
            on.rooted = std::max(on.rooted - frame, 0.0F);
        }
        return static_cast<int>(player.playing().find(Role::Base)->number);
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
    player.lose(100, rules::CombatRules(false));
    CHECK(plays_after(0.1F) == 43);
    CHECK(plays_after(1.3F) == 0);

    plays_after(3.0F);
    on.conditions[static_cast<std::size_t>(data::Condition::Frozen)] = 5.0F;
    plays_after(0.5F);
    character.hit_points = 0;
    CHECK(plays_after(1.0F) == 55);
}

TEST_CASE("what a player plays follows from how it moves") {
    using PlaybackMode = data::ActionTable::PlaybackMode;
    namespace action = level::creature_action;
    data::ActionTable table;
    table.actions.resize(200);
    const auto loops = [&](std::size_t number, std::uint8_t animation) {
        table.actions[number].plays = {{PlaybackMode::Loop, animation, animation, std::nullopt, 0.0F, 0.0F}};
    };
    table.actions[action::stand].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}};
    loops(action::walk, 1);
    loops(action::run, 2);
    loops(action::wade, 40);
    loops(action::jump, 7);
    loops(action::hop_left, 30);
    loops(action::roll_forward, 32);
    table.actions[action::climb].plays = {{PlaybackMode::Once, 80, 80, std::uint8_t{0}, 0.0F, 0.3F}};
    table.actions[action::land].plays = {{PlaybackMode::Once, 8, 8, std::uint8_t{0}, 0.0F, 0.0F}};
    table.actions[action::land_hard].plays = {{PlaybackMode::Once, 19, 19, std::uint8_t{0}, 0.0F, 0.0F}};
    for (const std::uint8_t idle : std::array<std::uint8_t, 5>{32, 33, 37, 38, 39}) {
        const auto animation = static_cast<std::uint8_t>(idle + 100);
        table.actions[idle].plays = {{PlaybackMode::Once, animation, animation, std::nullopt, 0.0F, 0.0F}};
    }
    table.actions[34].plays = {{PlaybackMode::Overlay, 72, 72, std::nullopt, 0.0F, 0.0F}};
    const World world({ground});
    simulation::PlayerCharacter player(30, {0, rest, 0}, 0.0F, table);
    model::AnimationSet set;
    for (const auto number : player.animations()) {
        set.animations[number].duration = number == 80 ? 2.067F : 1.0F;
    }
    CHECK(player.animations() ==
          std::set<std::uint8_t>{0, 1, 2, 7, 8, 9, 19, 30, 32, 40, 62, 80, 132, 133, 137, 138, 139, 170});
    double now = 0.0;
    player.start(set, now);
    const auto plays_after = [&](const Steering& steering, float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            player.update(frame, now, steering, world.paths);
        }
        const auto* base = player.playing().find(model::Playback::Role::Base);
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
    // A hop ends without the animation of a landing.
    Steering hops;
    hops.left = hops.jumps = true;
    hops.agility.athletics = 2;
    CHECK(plays_after(hops, frame) == 30);
    CHECK(plays_after({}, 0.4F) == 30);
    CHECK(plays_after({}, 0.1F) == 0);
    Steering rolls;
    rolls.rolls = simulation::Roll::Forward;
    rolls.agility.athletics = 2;
    CHECK(plays_after(rolls, frame) == 32);
    CHECK(plays_after({}, 0.9F) == 32);
    CHECK(plays_after({}, 0.2F) == 0);
    CHECK(plays_after({}, 2.0F) == 132);
    CHECK(plays_after(forward(), frame) == 1);
    // A climb eases into standing by itself.
    const auto high = ledge(110.0F);
    simulation::PlayerCharacter climber(30, {0, rest, 0}, 0.0F, table);
    climber.start(set, 0.0);
    auto jumps_ahead = forward();
    jumps_ahead.jumps = true;
    std::vector<std::string_view> ledge_grip_bones;
    float climbs_for = 0.0F;
    for (int i = 1; i <= 300; ++i) {
        climber.update(frame, static_cast<double>(i) * frame, jumps_ahead, high.paths);
        jumps_ahead = climber.movement.climb() ? Steering{} : forward();
        const auto bone = climber.ledge_grip_bone();
        CHECK(bone.has_value() == climber.movement.climb().has_value());
        if (!bone) {
            if (climbs_for > 0.0F) {
                break;
            }
            continue;
        }
        climbs_for += frame;
        CHECK(!climber.can_use_items());
        CHECK(climber.playing().find(model::Playback::Role::Base)->number == 80);
        CHECK(climber.drawn().position == climber.movement.climb()->stands);
        if (ledge_grip_bones.empty() || ledge_grip_bones.back() != *bone) {
            ledge_grip_bones.push_back(*bone);
        }
    }
    CHECK(ledge_grip_bones == std::vector<std::string_view>{"Bip01 L Hand", "Bip01 R Calf", "Bip01 L Toe0"});
    CHECK(climber.movement.motion() == Motion::Stands);
    CHECK(climber.drawn().position.y == doctest::Approx(110.0F * units + rest));
    CHECK(climber.playing().find(model::Playback::Role::Base)->number == 80);
    CHECK(climber.playing().find(model::Playback::Role::Next)->number == 0);

    // From here on the player plays the game's idle animations in order, none of them on the `Overlay` layer.
    std::vector<int> idles;
    int before = 1;
    for (int i = 0; i < 60 * 60; ++i) {
        const int plays = plays_after({}, frame);
        CHECK(player.playing().find(model::Playback::Role::Overlay) == nullptr);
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
    // A player who holds something also plays an idle animation that needs a full hand.
    simulation::PlayerCharacter armed(30, {0, rest, 0}, 0.0F, table, 1);
    armed.start(set, 0.0);
    std::set<int> armed_actions;
    for (double then = frame; then < 30.0; then += frame) {
        armed.update(frame, then, {}, world.paths);
        armed_actions.insert(armed.playing().find(model::Playback::Role::Base)->number);
    }
    CHECK(armed_actions.contains(137));

    CHECK(player.drawn().body_type == 30);
    CHECK(player.drawn().position == player.movement.feet());
    // The drawn heading includes the turn of the body, here to the left of the movement heading.
    auto aside = forward();
    aside.left = true;
    plays_after(aside, 1.0F);
    CHECK(player.drawn().heading == 1024.0F - 48.0F);
    CHECK(plays_after({}, 1.5F) == 0);

    // In the Steam release it runs to a side, and what it plays goes at the pace of its feet.
    simulation::PlayerCharacter steam_player(30, {0, rest, 0}, 0.0F, table);
    steam_player.movement.set_steam_movement(true);
    steam_player.start(set, now);
    const auto plays = [&](const Steering& steering) {
        for (int i = 0; i < 30; ++i) {
            now += frame;
            steam_player.update(frame, now, steering, world.paths);
        }
        const auto* base = steam_player.playing().find(model::Playback::Role::Base);
        REQUIRE(base != nullptr);
        return std::pair{static_cast<int>(base->number), base->speed};
    };
    Steering to_right;
    to_right.right = true;
    CHECK(plays(to_right) == std::pair{2, 1.0F});
    CHECK(plays(forward(true)) == std::pair{2, 1.35F});
    auto slowly = forward(true);
    slowly.pace = 0.5F;
    CHECK(plays(slowly) == std::pair{2, 0.675F});
    CHECK(plays(forward()) == std::pair{1, 1.0F});
    CHECK(plays({}) == std::pair{0, 1.0F});

    player.movement.set_position({0, 3000, 0});
    CHECK(plays_after({}, 0.9F) == 19);

    const World lake({box({-4000, -1000, -4000}, {4000, -900, 4000})}, box({-4000, -900, -4000}, {4000, -10, 4000}));
    simulation::PlayerCharacter swimmer(30, {0, -100.0F * units, 0}, 0.0F, table);
    swimmer.start(set, now);
    for (int i = 0; i < 60; ++i) {
        now += frame;
        swimmer.update(frame, now, {}, lake.paths);
    }
    REQUIRE(swimmer.playing().find(model::Playback::Role::Base) != nullptr);
    CHECK(swimmer.playing().find(model::Playback::Role::Base)->number == 170);

    const World puddle({box({-4000, -100, -4000}, {4000, -10, 4000})}, box({-4000, -10, -4000}, {4000, 0, 4000}));
    simulation::PlayerCharacter wader(30, {0, -10.0F * units + rest, 0}, 0.0F, table);
    wader.start(set, now);
    for (int i = 0; i < 60; ++i) {
        now += frame;
        wader.update(frame, now, forward(true), puddle.paths);
    }
    REQUIRE(wader.playing().find(model::Playback::Role::Base) != nullptr);
    CHECK(wader.playing().find(model::Playback::Role::Base)->number == 40);
}
