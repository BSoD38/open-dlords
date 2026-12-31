#include "solid_level.h"

#include "engine/level/floor.h"
#include "engine/simulation/collision.h"

#include <doctest/doctest.h>

#include <cmath>
#include <optional>

using namespace odl;
using formats::Vec3;
using simulation::Body;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float rest = level::rest_before_a_plane * units;
constexpr float step = simulation::Walk::max_step_height;
constexpr Body body{358.0F, 1600.0F};

const Planes ground = box({-4000, -64, -4000}, {4000, 0, 4000});

struct World {
    explicit World(const std::vector<std::vector<Planes>>& models) : bsp(solid_level(models)) {}

    formats::LevelBsp bsp;
    simulation::Obstacles obstacles;
    simulation::Paths paths{bsp, {}, obstacles};
};

void check_near(const Vec3& found, const Vec3& expected) {
    CHECK(found.x == doctest::Approx(expected.x).epsilon(0.001));
    CHECK(found.y == doctest::Approx(expected.y).epsilon(0.001));
    CHECK(found.z == doctest::Approx(expected.z).epsilon(0.001));
}

} // namespace

TEST_CASE("a sweep gives the plane that stops it, turned to where it comes from") {
    const auto bsp = solid_level({{box({10, 0, -50}, {20, 50, 50})}, {box({40, 0, -50}, {50, 50, 50})}});

    const auto from_the_left = level::sweep(bsp, {0, 10, 0}, {100, 10, 0});
    REQUIRE(from_the_left.normal);
    CHECK(*from_the_left.normal == Vec3{-1, 0, 0});
    CHECK(from_the_left.end.x == doctest::Approx(10.0F - level::rest_before_a_plane));
    CHECK(from_the_left.share == doctest::Approx(from_the_left.end.x / 100.0F));

    CHECK(!level::sweep(bsp, {0, 60, 0}, {100, 60, 0}).normal);
    CHECK(level::sweep(bsp, {0, 60, 0}, {100, 60, 0}).end == Vec3{100, 60, 0});

    // The first model has been turned by a quarter about the y axis, and taken away along z.
    const std::vector<level::ModelPlacement> placements{{{0, 0, 1, 0, 1, 0, -1, 0, 0}, {0, 0, 500}}, {}};
    const auto turned = level::sweep(bsp, {0, 10, 700}, {0, 10, 400}, placements);
    REQUIRE(turned.normal);
    CHECK(turned.normal->z == doctest::Approx(1.0F));
    CHECK(turned.end.z == doctest::Approx(490.0F + level::rest_before_a_plane));
    CHECK(level::passes_through(bsp, 0, placements[0], {0, 10, 700}, {0, 10, 400}));
    CHECK(!level::passes_through(bsp, 0, {}, {0, 10, 700}, {0, 10, 400}));
}

TEST_CASE("a body slides along a wall, and stops in a corner") {
    World world({{ground, box({50, 0, -200}, {60, 200, 200}), box({-200, 0, 100}, {200, 200, 110})}});
    const Vec3 feet{0, rest, 0};

    const auto along = simulation::slide(world.paths, body, feet, {900, 0, 400}, step);
    check_near(along, {50 * units - rest, rest, 400});
    const auto corner = simulation::slide(world.paths, body, feet, {1800, 0, 3200}, step);
    check_near(corner, {50 * units - rest, rest, 100 * units - rest});
    const auto free = simulation::slide(world.paths, body, feet, {-900, 0, -400}, step);
    check_near(free, {-900, rest, -400});
}

TEST_CASE("a body goes up what is low enough, unless there is no room for its head") {
    World world({{ground, box({20, 0, -100}, {200, 40, 100}), box({20, 0, 200}, {200, 60, 400}),
                  box({20, 0, 500}, {200, 40, 700}), box({20, 130, 500}, {200, 200, 700})}});

    check_near(simulation::slide(world.paths, body, {0, rest, 0}, {480, 0, 0}, step), {480, 40 * units + rest, 0});
    check_near(simulation::slide(world.paths, body, {0, rest, 300 * units}, {480, 0, 0}, step),
               {20 * units - rest, rest, 300 * units});
    check_near(simulation::slide(world.paths, body, {0, rest, 0}, {480, 0, 0}, 384.0F), {20 * units - rest, rest, 0});
    // The passage is 90 units high from the step on, and the body 100.
    check_near(simulation::slide(world.paths, body, {0, rest, 600 * units}, {480, 0, 0}, step),
               {20 * units - rest, rest, 600 * units});
}

TEST_CASE("a body goes under a lintel that it could not go under if it were lifted") {
    World world({{ground, box({20, 110, -100}, {30, 200, 100})}});

    check_near(simulation::slide(world.paths, body, {0, rest, 0}, {960, 0, 0}, step), {960, rest, 0});
    CHECK(simulation::headroom(world.paths, body, {25 * units, rest, 0}, 800.0F) ==
          doctest::Approx(10.0F * units - 2.0F * rest));
    CHECK(simulation::headroom(world.paths, body, {0, rest, 0}, 800.0F) == 800.0F);
}

TEST_CASE("on the overworld the head stops under a prop, and nothing else is over it") {
    simulation::Obstacles obstacles;
    simulation::SolidProp slab;
    for (const auto& corner : std::initializer_list<Vec3>{
             {-500, 2000, -500}, {500, 2000, -500}, {500, 2000, 500},
             {-500, 500, -500}, {500, 500, 500}, {-500, 500, 500}}) {
        slab.triangles.push_back(corner);
    }
    slab.radius = 800.0F;
    obstacles.set_props(0, {slab});
    const simulation::Paths paths([](const Vec3&, const simulation::Obstacles&) { return 0.0F; }, {}, obstacles);

    // The head is at 1,600: a rise of 300 stays under the half of the slab at 2,000, and one of 400 would not.
    CHECK(simulation::headroom(paths, body, {200, 0, -200}, 300.0F) == 300.0F);
    CHECK(simulation::headroom(paths, body, {200, 0, -200}, 400.0F) == 0.0F);
    CHECK(simulation::headroom(paths, body, {200, 0, -200}, -50.0F) == 0.0F);
    // The other half goes through the body, and beside the slab the sky is open.
    CHECK(simulation::headroom(paths, body, {-200, 0, 200}, 5000.0F) == 5000.0F);
    CHECK(simulation::headroom(paths, body, {900, 0, 0}, 5000.0F) == 5000.0F);
}

TEST_CASE("the floor near a body is that of the level or the top of a prop, and has a slope") {
    const float lean = std::sqrt(0.5F);
    World world({{ground, {{{-lean, lean, 0}, -200.0F * lean, 3}, {{1, 0, 0}, 400, 0}}}});
    simulation::SolidProp crate;
    for (const auto& corner : std::initializer_list<Vec3>{
             {-500, 300, -500}, {500, 300, -500}, {500, 300, 500},
             {-500, 300, -500}, {500, 300, 500}, {-500, 300, 500}}) {
        crate.triangles.push_back(corner);
    }
    crate.radius = 800.0F;
    world.obstacles.set_props(0, {crate});

    const auto on_top = simulation::floor_near(world.paths, {0, rest, 0}, step, 32.0F);
    REQUIRE(on_top);
    CHECK(on_top->height == doctest::Approx(300.0F));
    const auto beside = simulation::floor_near(world.paths, {-1000, rest + 20.0F, 0}, step, 32.0F);
    REQUIRE(beside);
    CHECK(beside->height == doctest::Approx(rest));
    CHECK(beside->normal == Vec3{0, 1, 0});
    CHECK(!simulation::floor_near(world.paths, {-1000, 200.0F, 0}, step, 32.0F));
    const auto slope = simulation::floor_near(world.paths, {300 * units, 110 * units, 0}, 0.0F, 400.0F);
    REQUIRE(slope);
    CHECK(slope->height == doctest::Approx(100.0F * units).epsilon(0.01));
    CHECK(slope->normal.y == doctest::Approx(lean));
}

TEST_CASE("a body is pushed out of what stands beside it, or has no room") {
    World world({{ground, box({50, 0, -200}, {60, 200, 200})}});
    world.obstacles.set_creature(9, body, {0, rest, 0});
    const float apart = 2.0F * body.radius;

    const auto away = simulation::out_of_the_way(world.paths, 0, body, {-800, rest, 0}, {-600, rest, 0}, step);
    REQUIRE(away);
    check_near(*away, {-apart, rest, 0});
    // A body at the creature's exact centre is pushed back to where it came from.
    const auto back = simulation::out_of_the_way(world.paths, 0, body, {-800, rest, 0}, {0, rest, 0}, step);
    REQUIRE(back);
    check_near(*back, {-apart, rest, 0});
    const Vec3 beside{-apart, rest, 0};
    CHECK(simulation::out_of_the_way(world.paths, 0, body, beside, beside, step) == beside);
    // Between the creature and the wall there are 800 units, and from its middle it needs 716.
    CHECK(simulation::out_of_the_way(world.paths, 0, body, {760, rest, 0}, {700, rest, 0}, step));
    world.obstacles.set_creature(9, body, {200, rest, 0});
    CHECK(!simulation::out_of_the_way(world.paths, 0, body, {780, rest, 700}, {780, rest, 100}, step));
}

TEST_CASE("a body is pushed across a wall only when it is well inside it") {
    // Away from the edge of the overworld.
    const Vec3 wall{50000, 0, 50000};
    simulation::Obstacles obstacles;
    simulation::SolidProp prop;
    // So high that the body is beside one of its two triangles only.
    for (const auto& corner : std::initializer_list<Vec3>{
             {0, 0, -4000}, {0, 0, 4000}, {0, 20000, 4000},
             {0, 0, -4000}, {0, 20000, 4000}, {0, 20000, -4000}}) {
        prop.triangles.push_back(wall + corner);
    }
    prop.centre = wall;
    prop.radius = 4100.0F;
    obstacles.set_props(0, {prop});
    const simulation::Paths paths([](const Vec3&, const simulation::Obstacles&) { return 0.0F; }, {}, obstacles);
    const auto pushed_from = [&](float from, float to) {
        return simulation::out_of_the_way(paths, 0, body, wall + Vec3{from, 0, 0}, wall + Vec3{to, 0, 0}, step);
    };

    const auto back = pushed_from(-400, -100);
    REQUIRE(back);
    check_near(*back, wall + Vec3{-body.radius, 0, 0});
    // A step that ends behind the wall is not corrected: the body is not pushed out on the far side.
    CHECK(!pushed_from(-400, 10));
    const auto out = pushed_from(-100, 10);
    REQUIRE(out);
    check_near(*out, wall + Vec3{body.radius, 0, 0});
}

TEST_CASE("a door pushes a body as far as it goes, or not at all") {
    World world({{ground, box({50, 0, -200}, {60, 200, 200}), box({-100, 150, -100}, {100, 160, 100})}});
    const Vec3 feet{0, rest, 0};

    check_near(simulation::pushed(world.paths, body, feet, {100, 0, 0}).value_or(Vec3{}), {100, rest, 0});
    CHECK(!simulation::pushed(world.paths, body, {780, rest, 0}, {100, 0, 0}));
    check_near(simulation::pushed(world.paths, body, feet, {0, 100, 0}).value_or(Vec3{}), {0, rest + 100, 0});
    CHECK(!simulation::pushed(world.paths, body, feet, {0, 900, 0}));
    CHECK(!simulation::pushed(world.paths, body, feet, {0, -100, 0}));
}

TEST_CASE("what falls slides down where it is too steep to stand, and lands on the overworld's ground") {
    const float steep = 0.1F;
    const float up = std::sqrt(1.0F - steep * steep);
    World world({{ground, {{{-up, steep, 0}, 0.0F, 0}, {{1, 0, 0}, 100, 0}}}});
    const auto down = simulation::fallen(world.paths, {0.9F * units, 10 * units, 0}, 5 * units);
    CHECK(down.y < 6 * units);
    CHECK(down.x < 0.6F * units);

    const simulation::Paths open([](const Vec3& feet, const simulation::Obstacles&) { return feet.x * 0.5F; });
    CHECK(simulation::fallen(open, {400, 1000, 400}, 100) == Vec3{400, 900, 400});
    CHECK(simulation::fallen(open, {400, 250, 400}, 100) == Vec3{400, 200, 400});
    check_near(simulation::slide(open, body, {400, 200, 400}, {100, 0, -300}, step), {500, 250, 256});
    const auto floor = simulation::floor_near(open, {400, 210, 400}, step, 32.0F);
    REQUIRE(floor);
    CHECK(floor->height == 200.0F);
    CHECK(floor->normal.x == doctest::Approx(-1.0F / std::sqrt(5.0F)));
    CHECK(floor->normal.y == doctest::Approx(2.0F / std::sqrt(5.0F)));
}

TEST_CASE("a body goes along a wall that leans, and does not climb it") {
    const float steep = 0.1F;
    const float up = std::sqrt(1.0F - steep * steep);
    World world({{ground, {{{-up, steep, 0}, -50.0F * up, 0}, {{1, 0, 0}, 400, 0}}}});
    const auto along = simulation::slide(world.paths, body, {0, rest, 0}, {1200, 0, 400}, step);
    CHECK(along.y == doctest::Approx(rest));
    CHECK(along.x > 45.0F * units);
    CHECK(along.x < 60.0F * units);
    CHECK(along.z == doctest::Approx(400.0F));
}

TEST_CASE("what only the head meets stops a body too") {
    World world({{ground, box({50, 80, -200}, {60, 200, 200})}});
    check_near(simulation::slide(world.paths, body, {0, rest, 0}, {1800, 0, 0}, step), {50 * units - rest, rest, 0});
}
