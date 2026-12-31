#include "walled_level.h"

#include "engine/level/floor.h"
#include "engine/simulation/walking.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <set>
#include <vector>

using namespace odl;
using formats::Vec3;
using simulation::Medium;
using simulation::Walk;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float frame = 1.0F / 30.0F;
constexpr std::uint16_t behind_a_door = 0x01;
constexpr std::uint16_t hazard = 0x02;
constexpr std::uint16_t kept_to_when_dry = 0x08;
constexpr std::uint16_t not_picked = 0x10;

constexpr float height_of_the_floor = level::rest_before_a_plane * units;

Vec3 on_the_floor(float x, float z) { return {x * units, height_of_the_floor, z * units}; }

Walk walker_at(float x, float z) {
    Walk walk;
    walk.position = on_the_floor(x, z);
    walk.heading = 256.0F;
    walk.speed = 64.0F;
    walk.radius = 300.0F;
    walk.turn_rate = 1536.0F;
    return walk;
}

// Updates `walk` until it arrives or a minute has passed, and returns the positions it went through.
std::vector<Vec3> walked_path(Walk& walk, const simulation::Paths& paths) {
    std::vector<Vec3> path{walk.position};
    for (int i = 0; i < 1800 && walk.on_its_way(); ++i) {
        walk.update(frame, paths);
        path.push_back(walk.position);
    }
    return path;
}

// The number of steps of a straight walk. `path` also holds the start position, and the last update only finds the
// arrival.
double steps_of(const std::vector<Vec3>& path) { return static_cast<double>(path.size()) - 2.0; }

using Route = std::optional<std::vector<std::size_t>>;

} // namespace

TEST_CASE("a creature starts from the first of the three nearest waypoints that it sees") {
    const auto bsp = walled_level();
    const simulation::Paths paths(bsp, waypoints_at({{{-300, 64, 0}, {}}, {{20, 64, 0}, {}}, {{30, 64, 0}, {}},
                                                     {{40, 64, 0}, {}}, {{-3000, 64, 0}, {}}}));
    const auto from = [](float x) { return Vec3{x * units, 64 * units, 0}; };
    CHECK(paths.nearest(from(21), Medium::Land) == 1);
    CHECK(paths.nearest(from(-200), Medium::Land) == 0);
    // The nearest is behind the wall, and the second is not.
    CHECK(paths.nearest(from(-138), Medium::Land) == 0);
    // The waypoints behind the wall are nearer. A visible one is only the fourth nearest.
    CHECK(paths.nearest(from(-20), Medium::Land) == 1);
    CHECK(paths.nearest(from(21), Medium::Water) == std::nullopt);
    CHECK(paths.nearest(from(21), Medium::Both) == 1);
    CHECK(simulation::Paths(bsp, {}).nearest(from(0), Medium::Both) == std::nullopt);
}

TEST_CASE("a waypoint is found by its id") {
    const auto bsp = walled_level();
    const simulation::Paths paths(bsp, round_the_wall());
    CHECK(paths.with_id(102) == 2);
    CHECK(paths.with_id(2) == std::nullopt);
    CHECK(paths.position(2) == Vec3{200 * units, 64 * units, 200 * units});
}

TEST_CASE("a route is the shortest that the waypoints' flags allow") {
    const auto bsp = walled_level();
    // Two routes from 0 to 3: via 1, and via 2, which is longer.
    const auto routes = [&](std::uint16_t start, std::uint16_t on_the_short_path) {
        return simulation::Paths(bsp, waypoints_at({{{0, 64, 200}, {2, 1}, start},
                                                    {{100, 64, 210}, {0, 3}, on_the_short_path},
                                                    {{100, 64, 400}, {0, 3}},
                                                    {{200, 64, 200}, {1, 2}}}));
    };
    CHECK(routes(0, 0).route(0, 3, Medium::Land) == Route({3, 1}));
    CHECK(routes(0, 0).route(3, 0, Medium::Both) == Route({0, 1}));
    CHECK(routes(0, not_picked).route(0, 3, Medium::Land) == Route({3, 1}));
    CHECK(routes(0, behind_a_door).route(0, 3, Medium::Land) == Route({3, 2}));
    CHECK(routes(0, hazard).route(0, 3, Medium::Land) == Route({3, 2}));
    CHECK(routes(hazard, hazard).route(0, 3, Medium::Land) == Route({3, 1}));
    CHECK(routes(0, 0).route(2, 2, Medium::Land) == Route(std::vector<std::size_t>{}));
    CHECK(routes(0, 0).route(0, 3, Medium::Water) == std::nullopt);
    CHECK(simulation::Paths(bsp, waypoints_at({{{0, 64, 200}, {}}, {{100, 64, 200}, {}}})).route(0, 1, Medium::Land) ==
          std::nullopt);
    // Waypoint 1 lies towards 4, so the search tries it first, but its route to 3 is the longer one.
    const simulation::Paths detour(bsp, waypoints_at({{{0, 64, 200}, {1, 2}}, {{400, 64, 200}, {3}},
                                                      {{200, 64, 500}, {3}}, {{500, 64, 800}, {4}},
                                                      {{1000, 64, 200}, {}}}));
    CHECK(detour.route(0, 4, Medium::Land) == Route({4, 3, 2}));
}

TEST_CASE("a shut door is in the way of creatures and of what they see, and an open one is not") {
    // The door closes the way past the end of the wall.
    auto bsp = walled_level();
    constexpr auto empty = formats::LevelBsp::ClipNode::empty;
    constexpr auto solid = formats::LevelBsp::ClipNode::solid;
    const auto clip = static_cast<std::int32_t>(bsp.clip_nodes.size());
    bsp.clip_nodes.insert(bsp.clip_nodes.end(),
                          {{0, {empty, clip + 1}}, {1, {clip + 2, empty}}, {2, {solid, empty}}});
    const auto node = static_cast<std::int32_t>(bsp.nodes.size());
    bsp.nodes.resize(bsp.nodes.size() + 3, bsp.nodes[0]);
    const auto put = [&](std::int32_t at, std::int32_t plane, std::int32_t front, std::int32_t back) {
        auto& made = bsp.nodes[static_cast<std::size_t>(at)];
        made.plane = plane;
        made.children = {front, back};
    };
    // Leaf 0 is solid and leaf 1 is empty.
    put(node, 0, -2, node + 1);
    put(node + 1, 1, node + 2, -2);
    put(node + 2, 2, -1, -2);
    auto door = bsp.models[0];
    door.head_nodes = {node, clip, empty, empty};
    bsp.models.push_back(door);

    simulation::Obstacles obstacles;
    simulation::Paths paths(bsp, waypoints_at({{{-200, 64, 200}, {1}}, {{0, 64, 200}, {0, 2}, behind_a_door},
                                               {{200, 64, 200}, {1}}}), obstacles);
    const auto here = on_the_floor(-200, 200);
    const auto there = on_the_floor(200, 200);
    const auto gets_there = [&] {
        auto walk = walker_at(-200, 200);
        walk.go_to({there.x, there.y + Walk::eye_height, there.z}, paths);
        return walked_path(walk, paths).back().x > there.x - 2.0F * Walk::arrival;
    };
    CHECK(!paths.sees(here, 1600.0F, there, 1600.0F));
    CHECK(paths.route(0, 2, Medium::Land) == std::nullopt);
    CHECK(!gets_there());

    // The door has slid far along the wall.
    obstacles.set_doors({level::ModelPlacement{}, level::ModelPlacement{.translation = {0, 0, 5000}}});
    paths.open_doors(true);
    CHECK(paths.sees(here, 1600.0F, there, 1600.0F));
    CHECK(paths.route(0, 2, Medium::Land) == Route({2, 1}));
    CHECK(gets_there());
}

TEST_CASE("what one creature sees of another is its middle or its top") {
    const auto bsp = walled_level();
    const simulation::Paths paths(bsp, round_the_wall());
    CHECK(paths.sees(on_the_floor(-200, 0), 1600.0F, on_the_floor(-500, 0), 1600.0F));
    CHECK(!paths.sees(on_the_floor(-200, 0), 1600.0F, on_the_floor(200, 0), 1600.0F));

    // The ground of the overworld has a ridge that is 1000 high.
    const simulation::Paths open([](const Vec3& at, const auto&) { return std::abs(at.x) < 500.0F ? 1000.0F : 0.0F; });
    CHECK(!open.sees({-5000, 0, 0}, 1800.0F, {5000, 0, 0}, 1800.0F));
    CHECK(open.sees({-5000, 0, 0}, 2200.0F, {5000, 0, 0}, 2200.0F));
    CHECK(open.sees({-5000, 0, 0}, 1800.0F, {-1000, 0, 0}, 1800.0F));
}

TEST_CASE("what is in the water at a waypoint decides who uses it") {
    auto bsp = walled_level();
    // The far side of the wall is under water, and beyond its end there is lava.
    bsp.leaves.resize(4);
    bsp.leaves[2].contents = -3;
    bsp.leaves[3].contents = -5;
    bsp.nodes[0].children[0] = -3;
    bsp.nodes[2].children[0] = -4;
    const simulation::Paths paths(
        bsp, waypoints_at({{{-100, 64, 200}, {1, 2}}, {{100, 64, 200}, {0}}, {{0, 64, 200}, {0}}}));
    CHECK(paths.route(0, 1, Medium::Land) == std::nullopt);
    CHECK(paths.route(0, 1, Medium::Both) == Route({1}));
    CHECK(paths.route(0, 2, Medium::Both) == std::nullopt);
    CHECK(paths.route(2, 0, Medium::Both) == Route({0}));
    CHECK(paths.nearest({0, 0, 200 * units}, Medium::Water) == 1);
    std::minstd_rand random;
    CHECK(paths.wander_destination(0, Medium::Land, random) == 0);
    CHECK(paths.wander_destination(0, Medium::Both, random) == 1);
}

TEST_CASE("a waypoint is kept to by either of two flags, one of which the water takes away") {
    auto bsp = walled_level();
    // The far side of the wall is under water.
    bsp.leaves.resize(3);
    bsp.leaves[2].contents = -3;
    bsp.nodes[0].children[0] = -3;
    const simulation::Paths paths(bsp, waypoints_at({{{-100, 64, 200}, {}, kept_to_when_dry},
                                                     {{100, 64, 200}, {}, kept_to_when_dry},
                                                     {{100, 64, 200}, {}, not_picked},
                                                     {{-100, 64, 200}, {}, behind_a_door | hazard}}));
    CHECK(paths.kept_to(0));
    CHECK(!paths.kept_to(1));
    CHECK(paths.kept_to(2));
    CHECK(!paths.kept_to(3));
    CHECK(!paths.kept_to(4));
}

TEST_CASE("wandering goes from link to link, and ends where it is far enough or cannot go on") {
    const auto bsp = walled_level();
    std::minstd_rand random;
    const auto ends_of = [&](const std::vector<WaypointAt>& waypoints, std::size_t from = 0) {
        const simulation::Paths paths(bsp, waypoints_at(waypoints));
        std::set<std::optional<std::size_t>> ends;
        for (int i = 0; i < 200; ++i) {
            ends.insert(paths.wander_destination(from, Medium::Land, random));
        }
        return ends;
    };
    using Ends = std::set<std::optional<std::size_t>>;
    // 2 is a dead end, 4 is one after 3.
    const std::vector<WaypointAt> fork{{{0, 64, 200}, {1}},      {{100, 64, 200}, {0, 2, 3}}, {{200, 64, 200}, {1}},
                                       {{100, 64, 300}, {1, 4}}, {{100, 64, 400}, {3}}};
    CHECK(ends_of(fork) == Ends{2, 4});
    CHECK(ends_of(fork, 4) == Ends{0, 2});
    for (const auto flags : {behind_a_door, hazard, not_picked, std::uint16_t{0x20}}) {
        CAPTURE(flags);
        auto barred = fork;
        barred[2].flags = flags;
        CHECK(ends_of(barred) == Ends{4});
    }
    auto shut_in = fork;
    shut_in[0].flags = behind_a_door;
    CHECK(ends_of(shut_in) == Ends{std::nullopt});
    auto in_lava = fork;
    in_lava[0].flags = in_lava[2].flags = hazard;
    CHECK(ends_of(in_lava) == Ends{2, 4});
    CHECK(ends_of({{{0, 64, 200}, {}}}) == Ends{0});

    // Far enough is 1152 level units.
    std::vector<WaypointAt> row;
    for (std::int16_t i = 0; i < 10; ++i) {
        const auto next = static_cast<std::int16_t>(i + 1);
        row.push_back({{0, 64, 200.0F + 300.0F * static_cast<float>(i)}, {}});
        if (next < 10) {
            row.back().links = {next};
        }
    }
    CHECK(ends_of(row) == Ends{4});
}

TEST_CASE("a creature walks to where it sees and has a floor, and round what is in between by the waypoints") {
    const auto bsp = walled_level();
    const simulation::Paths paths(bsp, round_the_wall());

    SUBCASE("straight on") {
        // The walk does not stop at the waypoint near its path.
        auto walk = walker_at(-300, -100);
        REQUIRE(walk.go_to(on_the_floor(-100, -100), paths));
        CHECK(walk.left_to_go() == 200 * units);
        const auto path = walked_path(walk, paths);
        CHECK(!walk.on_its_way());
        CHECK(walk.left_to_go() == 0.0F);
        CHECK(walk.distance_to(on_the_floor(-100, -100)) <= Walk::arrival);
        // 64 times 28 world units a second.
        CHECK(steps_of(path) == doctest::Approx(200 * units / (64 * 28 * frame)).epsilon(0.03));
        CHECK(std::ranges::all_of(path,
                                  [](const Vec3& at) { return at.z == -100 * units && at.y == height_of_the_floor; }));
    }
    SUBCASE("until it is near enough") {
        auto walk = walker_at(-300, 0);
        REQUIRE(walk.go_to(on_the_floor(-298, 0), paths));
        walk.update(frame, paths);
        CHECK(!walk.on_its_way());
        CHECK(walk.position == on_the_floor(-300, 0));
        REQUIRE(walk.go_to(on_the_floor(-297, 0), paths));
        walk.update(frame, paths);
        CHECK(walk.on_its_way());
        CHECK(walk.position != on_the_floor(-300, 0));
    }
    SUBCASE("faster when it runs") {
        auto walk = walker_at(-300, 0);
        walk.runs = true;
        REQUIRE(walk.go_to(on_the_floor(-100, 0), paths));
        CHECK(steps_of(walked_path(walk, paths)) ==
              doctest::Approx(200 * units / (64 * 28 * 1.75F * frame)).epsilon(0.03));
    }
    SUBCASE("round the wall") {
        auto walk = walker_at(-200, 20);
        REQUIRE(walk.go_to(on_the_floor(200, 20), paths));
        const auto path = walked_path(walk, paths);
        CHECK(walk.distance_to(on_the_floor(200, 20)) <= Walk::arrival);
        for (const auto& at : path) {
            CHECK((std::abs(at.x) > 10 * units || at.z > 100 * units));
        }
    }
    SUBCASE("round each waypoint at a distance that grows with its radius") {
        const auto nearest_to_the_corner = [&](float radius) {
            auto walk = walker_at(-200, 20);
            walk.radius = radius;
            REQUIRE(walk.go_to(on_the_floor(200, 20), paths));
            float nearest = 1000 * units;
            for (const auto& at : walked_path(walk, paths)) {
                nearest = std::min(nearest, std::hypot(at.x + 200 * units, at.z - 200 * units));
            }
            return nearest;
        };
        const float with_a_radius = nearest_to_the_corner(300.0F);
        CHECK(with_a_radius > 700.0F);
        CHECK(with_a_radius <= 812.0F);
        const float without = nearest_to_the_corner(-300.0F);
        CHECK(without > 300.0F);
        CHECK(without <= 384.0F);
    }
    SUBCASE("by the nearest waypoint only when it cannot go straight to the one after") {
        auto walk = walker_at(-200, 90);
        REQUIRE(walk.go_to(on_the_floor(200, 20), paths));
        CHECK(std::ranges::all_of(walked_path(walk, paths),
                                  [](const Vec3& at) { return at.x > 0.0F || at.z >= 90 * units; }));

        const simulation::Paths by_the_end(
            bsp, waypoints_at({{{-200, 64, 200}, {1}}, {{200, 64, 200}, {0, 2}}, {{200, 64, 0}, {1}}}));
        walk = walker_at(-200, -100);
        REQUIRE(walk.go_to(on_the_floor(200, 20), by_the_end));
        CHECK(std::ranges::all_of(walked_path(walk, by_the_end),
                                  [](const Vec3& at) { return std::abs(at.x) > 10 * units || at.z > 100 * units; }));
        CHECK(!walk.on_its_way());
    }
    SUBCASE("by the nearest waypoint all the same when that one is kept to") {
        auto kept = round_the_wall();
        kept.nodes[0].flags = kept_to_when_dry;
        const simulation::Paths keeping(bsp, kept);
        auto walk = walker_at(-200, 90);
        REQUIRE(walk.go_to(on_the_floor(200, 20), keeping));
        CHECK(std::ranges::any_of(walked_path(walk, keeping),
                                  [](const Vec3& at) { return at.x < 0.0F && at.z < 60 * units; }));
        CHECK(!walk.on_its_way());
    }
    SUBCASE("on to a waypoint that is kept to, even once it could go straight") {
        const auto farthest_along_the_wall = [&](std::uint16_t flags) {
            auto kept = round_the_wall();
            kept.nodes[1].flags = flags;
            const simulation::Paths keeping(bsp, kept);
            auto walk = walker_at(-200, 20);
            REQUIRE(walk.go_to(on_the_floor(200, 20), keeping));
            walk.update(frame, keeping);
            REQUIRE(walk.go_to(on_the_floor(-100, 20), keeping));
            float farthest = 0.0F;
            for (const auto& at : walked_path(walk, keeping)) {
                farthest = std::max(farthest, at.z);
            }
            CHECK(walk.distance_to(on_the_floor(-100, 20)) <= Walk::arrival);
            return farthest;
        };
        CHECK(farthest_along_the_wall(0) < 30 * units);
        CHECK(farthest_along_the_wall(kept_to_when_dry) > 140 * units);
        CHECK(farthest_along_the_wall(not_picked) > 140 * units);
    }
    SUBCASE("not at all without a path, and it forgets where it was going") {
        const simulation::Paths apart(bsp, waypoints_at({{{-200, 64, 0}, {}}, {{200, 64, 0}, {}}}));
        auto walk = walker_at(-200, 20);
        REQUIRE(walk.go_to(on_the_floor(-100, 20), apart));
        CHECK(!walk.go_to(on_the_floor(200, 20), apart));
        CHECK(!walk.on_its_way());
        walk.update(frame, apart);
        CHECK(walk.position == on_the_floor(-200, 20));
        CHECK(!walk.go_to(on_the_floor(200, 20), simulation::Paths(bsp, {})));
    }
    SUBCASE("nowhere without speed") {
        auto walk = walker_at(-300, 0);
        walk.speed = 0.0F;
        REQUIRE(walk.go_to(on_the_floor(-100, 0), paths));
        walk.update(frame, paths);
        CHECK(walk.position == on_the_floor(-300, 0));
    }
}

TEST_CASE("a creature crosses a pit on the bridge that its waypoints stand for, and never cuts across it") {
    const auto bsp = walled_level();
    // The way over the pit is 20 level units up.
    const simulation::Paths paths(bsp, waypoints_at({{{300, 64, 0}, {1}}, {{400, 64, 300}, {0, 2}},
                                                     {{500, 84, 300}, {1, 3}}, {{600, 64, 300}, {2, 4}},
                                                     {{700, 64, 0}, {3}}}));
    CHECK(paths.walkable(on_the_floor(200, 0), on_the_floor(380, 0)));
    CHECK(!paths.walkable(on_the_floor(300, 0), on_the_floor(700, 0)));
    CHECK(paths.standing_height(paths.position(0)) == height_of_the_floor);
    CHECK(paths.standing_height(paths.position(2)) == 20 * units);

    auto walk = walker_at(300, 0);
    REQUIRE(walk.go_to(on_the_floor(700, 0), paths));
    float highest = 0.0F;
    float lowest = 0.0F;
    float nearest_to_z_0 = 1000 * units;
    for (const auto& at : walked_path(walk, paths)) {
        highest = std::max(highest, at.y);
        lowest = std::min(lowest, at.y);
        if (at.x > 401 * units && at.x < 599 * units) {
            nearest_to_z_0 = std::min(nearest_to_z_0, at.z);
        }
    }
    CHECK(walk.distance_to(on_the_floor(700, 0)) <= Walk::arrival);
    CHECK(walk.position.y == height_of_the_floor);
    CHECK(highest > 10 * units);
    CHECK(highest <= 20 * units);
    CHECK(lowest >= 0.0F);
    CHECK(nearest_to_z_0 > 200 * units);
}

TEST_CASE("a creature sees over what it can step onto") {
    auto bsp = walled_level();
    // The wall is a step instead, 20 level units high and 200 deep.
    bsp.planes[0].distance = 100;
    bsp.planes[1].distance = -100;
    bsp.planes.push_back({{0, 1, 0}, 20, 1});
    bsp.clip_nodes[6].children[1] = 7;
    bsp.clip_nodes.push_back({7, {formats::LevelBsp::ClipNode::empty, formats::LevelBsp::ClipNode::solid}});
    bsp.nodes[2].children[1] = 3;
    bsp.nodes.push_back(bsp.nodes[2]);
    bsp.nodes[3].plane = 7;
    bsp.nodes[3].children = {-2, -1};
    const simulation::Paths paths(bsp, {});
    CHECK(paths.walkable(on_the_floor(-200, 0), on_the_floor(200, 0) + Vec3{0, Walk::eye_height, 0}));
}

TEST_CASE("a creature stays under what is low over it") {
    using formats::LevelBsp;
    auto bsp = walled_level();
    // Beyond the wall there is a slab from 20 to 30 level units over the floor.
    bsp.planes.push_back({{0, 1, 0}, 30, 1});
    bsp.planes.push_back({{0, 1, 0}, 20, 1});
    bsp.clip_nodes[4].children[0] = 7;
    bsp.clip_nodes.push_back({7, {LevelBsp::ClipNode::empty, 8}});
    bsp.clip_nodes.push_back({8, {LevelBsp::ClipNode::solid, LevelBsp::ClipNode::empty}});
    CHECK(simulation::Paths(bsp, {}).footing(on_the_floor(100, 0)) == on_the_floor(100, 0));
}

TEST_CASE("a creature turns the shorter way, ever faster for a second, and steps once it nearly faces its way") {
    const auto bsp = walled_level();
    const simulation::Paths paths(bsp, round_the_wall());

    Walk walk = walker_at(-300, 0);
    walk.heading = 1000.0F;
    // The turning factor grows with time: 1536 * 0.5 * 0.5 in the first half second.
    CHECK(walk.turn_to(500.0F, 0.5F) == doctest::Approx(-500.0F + 384.0F));
    CHECK(walk.heading == doctest::Approx(616.0F));
    CHECK(walk.turn_to(500.0F, 0.5F) == doctest::Approx(0.0F));
    CHECK(walk.heading == doctest::Approx(500.0F));

    walk = walker_at(-300, 0);
    walk.heading = 1000.0F;
    CHECK(walk.turn_to(24.0F, 0.1F) == doctest::Approx(48.0F - 15.36F));
    CHECK(walk.heading == doctest::Approx(1015.36F));
    CHECK(walk.turn_to(24.0F, 0.2F) == doctest::Approx(0.0F));
    CHECK(walk.heading == doctest::Approx(24.0F));
    // Turning the other way restarts the factor.
    CHECK(walk.turn_to(0.0F, 0.1F) == doctest::Approx(-24.0F + 15.36F));
    // A rest restarts it too.
    walk = walker_at(-300, 0);
    walk.turn_to(512.0F, 1.0F);
    CHECK(walk.heading == 512.0F);
    CHECK(walk.turn_to(512.0F, 0.1F) == 0.0F);
    CHECK(walk.turn_to(612.0F, 0.1F) == doctest::Approx(100.0F - 15.36F));

    // The path has a heading of 256, along x.
    walk = walker_at(-300, 0);
    walk.heading = 768.0F;
    REQUIRE(walk.go_to(on_the_floor(-100, 0), paths));
    while (walk.position == on_the_floor(-300, 0)) {
        CHECK(std::abs(std::remainder(walk.heading - 256.0F, 1024.0F)) > 100.0F);
        walk.update(frame, paths);
    }
    CHECK(std::abs(std::remainder(walk.heading - 256.0F, 1024.0F)) < 128.0F);
    walked_path(walk, paths);
    CHECK(walk.heading == doctest::Approx(256.0F));
}

TEST_CASE("large body types turn slower") {
    CHECK(simulation::turn_rate_of(0) == 1536.0F);
    CHECK(simulation::turn_rate_of(36) == 512.0F);
    CHECK(simulation::turn_rate_of(51) == 512.0F);
    CHECK(simulation::turn_rate_of(25) == 768.0F);
    CHECK(simulation::turn_rate_of(45) == 768.0F);
    CHECK(simulation::turn_rate_of(16) == 1024.0F);
}

TEST_CASE("on the overworld a creature walks straight to where it goes, on the floor under each step") {
    std::vector<Vec3> asked;
    const simulation::Paths paths([&](const Vec3& feet, const auto&) {
        asked.push_back(feet);
        return 500.0F + feet.x / 4.0F;
    });
    CHECK(!paths.nearest({0, 0, 0}, Medium::Both));
    CHECK(paths.walkable({0, 0, 0}, {90000, 0, 0}));

    auto walk = walker_at(0, 0);
    walk.position = {0, 500, 100};
    REQUIRE(walk.go_to({8000, -77, 100}, paths));
    const auto path = walked_path(walk, paths);
    CHECK(!walk.on_its_way());
    CHECK(walk.distance_to({8000, 0, 100}) <= Walk::arrival);
    CHECK(steps_of(path) == doctest::Approx(8000 / (64 * 28 * frame)).epsilon(0.03));
    CHECK(std::ranges::all_of(path, [](const Vec3& at) { return at.z == 100.0F && at.y == 500.0F + at.x / 4.0F; }));
    // The floor query receives the height that the creature comes from.
    REQUIRE(asked.size() >= 2);
    CHECK(asked[0].y == 500.0F);
    CHECK(asked[1].y == 500.0F + asked[0].x / 4.0F);
}
