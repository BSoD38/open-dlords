#include "walled_level.h"

#include "engine/level/floor.h"
#include "engine/model/world_transform.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/walking.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <random>
#include <thread>
#include <utility>
#include <vector>

using namespace odl;
using formats::MonsterRecord;
using formats::PropRecord;
using formats::Vec3;
using simulation::Body;
using simulation::Medium;
using simulation::Obstacles;
using simulation::SolidProp;
using simulation::Walk;

namespace {

constexpr float frame = 1.0F / 30.0F;
constexpr Body person{400.0F, 1600.0F};

float flat_distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

SolidProp solid(std::vector<Vec3> triangles) {
    SolidProp prop;
    const auto [left, right] = std::ranges::minmax(triangles, {}, &Vec3::x);
    const auto [near, far] = std::ranges::minmax(triangles, {}, &Vec3::z);
    prop.centre = {(left.x + right.x) / 2.0F, 0.0F, (near.z + far.z) / 2.0F};
    prop.radius = std::hypot(right.x - left.x, far.z - near.z) / 2.0F;
    prop.triangles = std::move(triangles);
    return prop;
}

SolidProp round_prop(const Vec3& position, const Body& body) {
    SolidProp prop;
    prop.body = body;
    prop.centre = position;
    prop.radius = body.radius;
    return prop;
}

// Four walls and a top.
SolidProp box(const Vec3& low, const Vec3& high) {
    std::vector<Vec3> triangles;
    const auto face = [&](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
        triangles.insert(triangles.end(), {a, b, c, a, c, d});
    };
    const auto wall = [&](float x1, float z1, float x2, float z2) {
        face({x1, low.y, z1}, {x2, low.y, z2}, {x2, high.y, z2}, {x1, high.y, z1});
    };
    wall(low.x, low.z, high.x, low.z);
    wall(high.x, low.z, high.x, high.z);
    wall(high.x, high.z, low.x, high.z);
    wall(low.x, high.z, low.x, low.z);
    face({low.x, high.y, low.z}, {high.x, high.y, low.z}, {high.x, high.y, high.z}, {low.x, high.y, high.z});
    return solid(std::move(triangles));
}

Obstacles with(std::vector<SolidProp> props) {
    Obstacles obstacles;
    obstacles.set_props(0, std::move(props));
    return obstacles;
}

// The overworld with its ground at a height of 0.
simulation::Paths overworld_paths(const Obstacles& obstacles, simulation::UnderWater under_water = {}) {
    return simulation::Paths([](const Vec3&, const Obstacles&) { return 0.0F; }, std::move(under_water), obstacles);
}

Walk walker_at(const Vec3& position, std::uint32_t number = 1) {
    Walk walk;
    walk.position = position;
    walk.heading = 256.0F;
    walk.speed = 64.0F;
    walk.radius = 300.0F;
    walk.body = person;
    walk.number = number;
    walk.turn_rate = 1536.0F;
    return walk;
}

struct WalkedPath {
    std::vector<Vec3> places;
    bool gave_up = false;

    float length() const {
        float length = 0.0F;
        for (std::size_t i = 1; i < places.size(); ++i) {
            length += flat_distance(places[i - 1], places[i]);
        }
        return length;
    }
    float nearest_to(const Vec3& place) const {
        float nearest = flat_distance(places.front(), place);
        for (const auto& at : places) {
            nearest = std::min(nearest, flat_distance(at, place));
        }
        return nearest;
    }
};

// Updates `walk` until it arrives, gives up, or a minute has passed.
WalkedPath walked_path(Walk& walk, const simulation::Paths& paths) {
    WalkedPath path{{walk.position}};
    for (int i = 0; i < 1800 && walk.on_its_way(); ++i) {
        path.gave_up = !walk.update(frame, paths);
        path.places.push_back(walk.position);
    }
    return path;
}

} // namespace

TEST_CASE("creatures and round props collide by a cylinder of part of their kind's radius") {
    MonsterRecord creature;
    creature.radius = 1000;
    creature.height = 900;
    CHECK(simulation::body_of(creature).radius == doctest::Approx(700.0F));
    CHECK(simulation::body_of(creature).height == 900.0F);
    creature.height = 0;
    CHECK(simulation::body_of(creature).height == 1648.0F);
    creature.height = 900;
    creature.radius = 0;
    CHECK(simulation::body_of(creature).radius == doctest::Approx(358.4F));
    CHECK(simulation::body_of(creature).height == 1648.0F);
    creature.radius = -1;
    CHECK(simulation::body_of(creature) == Body{});
    creature.radius = 1000;
    creature.flags = MonsterRecord::Passable;
    CHECK(simulation::body_of(creature) == Body{});

    PropRecord prop;
    prop.radius = 1000.0F;
    prop.height = 300.0F;
    CHECK(simulation::body_of(prop).radius == doctest::Approx(358.4F));
    CHECK(simulation::body_of(prop).height == 1024.0F);
    prop.flags = PropRecord::Sized;
    CHECK(simulation::body_of(prop).radius == doctest::Approx(700.0F));
    CHECK(simulation::body_of(prop).height == 600.0F);
    prop.flags = PropRecord::Sized | PropRecord::Passable;
    CHECK(simulation::body_of(prop) == Body{});
}

TEST_CASE("a round prop is a cylinder no higher than its model or a creature, any other prop its triangles") {
    // Model space has Z up: 3000 high from the model's origin.
    model::Drawable drawable;
    drawable.models.push_back({"post", {}});
    model::Mesh mesh;
    mesh.name = "post";
    mesh.vertices = {{{0, 0, 0}, {}, {}}, {{100, 0, 0}, {}, {}}, {{0, 0, 3000}, {}, {}}};
    mesh.indices = {0, 1, 2};
    drawable.meshes.push_back(mesh);
    const Vec3 position{5000, 200, 7000};
    const auto transform = model::world_transform(position, {}, 1.0F);

    PropRecord kind;
    kind.flags = PropRecord::Sized | PropRecord::Round;
    kind.radius = 1000.0F;
    const auto height_for = [&](float height) {
        kind.height = height;
        const auto prop = simulation::solid_prop(kind, position, drawable, drawable.initial_pose(), transform);
        REQUIRE(prop);
        REQUIRE(prop->body);
        CHECK(prop->triangles.empty());
        CHECK(prop->centre == position);
        CHECK(prop->body->radius == doctest::Approx(700.0F));
        return prop->body->height;
    };
    CHECK(height_for(1000.0F) == doctest::Approx(2000.0F));
    CHECK(height_for(9000.0F) == doctest::Approx(3000.0F));
    drawable.meshes[0].vertices[2].position.z = 500.0F;
    CHECK(height_for(9000.0F) == doctest::Approx(1648.0F));
    CHECK(simulation::solid_prop(kind, position, drawable, drawable.initial_pose(), transform, 1.8F)->body->radius ==
          doctest::Approx(1260.0F));

    kind.flags = PropRecord::Sized;
    const auto prop = simulation::solid_prop(kind, position, drawable, drawable.initial_pose(), transform);
    REQUIRE(prop);
    CHECK(!prop->body);
    CHECK(prop->triangles.size() == 3);
    for (const auto& corner : prop->triangles) {
        CHECK(flat_distance(corner, prop->centre) <= prop->radius * 1.001F);
    }
    CHECK(prop->position == position);
    CHECK(prop->full_body.radius == doctest::Approx(1000.0F));
    CHECK(prop->full_body.height == doctest::Approx(18000.0F));
    CHECK(!prop->has_path_map);
    kind.flags = PropRecord::Sized | PropRecord::HasPathMap | PropRecord::HoldsCreatures;
    const auto building = simulation::solid_prop(kind, position, drawable, drawable.initial_pose(), transform);
    REQUIRE(building);
    CHECK(building->has_path_map);
    CHECK(building->holds_creatures);
    kind.flags = PropRecord::Sized | PropRecord::Passable;
    CHECK(!simulation::solid_prop(kind, position, drawable, drawable.initial_pose(), transform));
    kind.flags = PropRecord::Sized;
    CHECK(!simulation::solid_prop(kind, position, model::Drawable{}, {}, transform));
}

TEST_CASE("a creature has in its way the others and the round props that are at its height") {
    auto obstacles = with({round_prop({1000, 0, 0}, {300, 500})});
    obstacles.set_creature(1, person, {0, 0, 0});
    obstacles.set_creature(2, {200, 1000}, {0, 0, 900});
    obstacles.set_creature(3, {}, {100, 0, 0});
    const auto around = [&](std::uint32_t number, const Vec3& feet, float reach) {
        return obstacles.around(number, person, feet, Walk::max_step_height, reach);
    };
    // The prop and the other creature are each 300 away.
    CHECK(around(1, {0, 0, 0}, 299).empty());
    const auto both = around(1, {0, 0, 0}, 301);
    REQUIRE(both.size() == 2);
    CHECK(both[0].from == Vec3{0, 0, 900});
    CHECK(both[0].to == both[0].from);
    CHECK(both[0].radius == 200.0F);
    CHECK(both[1].from == Vec3{1000, 0, 0});
    CHECK(both[1].radius == 300.0F);
    // Above the prop, above both, and with the head below both.
    CHECK(around(1, {0, 501, 0}, 301).size() == 1);
    CHECK(around(1, {0, 1001, 0}, 301).empty());
    CHECK(around(1, {0, -1601, 0}, 301).empty());
    CHECK(around(1, {0, -1599, 0}, 301).size() == 2);
    CHECK(obstacles.around(1, {}, {1000, 100, 0}, Walk::max_step_height, 301).empty());

    // A creature that has moved is no longer found at its old place.
    obstacles.set_creature(2, {200, 1000}, {0, 0, 5000});
    CHECK(around(1, {0, 0, 0}, 301).size() == 1);
    obstacles.drop_props(0);
    CHECK(!obstacles.has_props(0));
    CHECK(around(1, {0, 0, 0}, 301).empty());
}

TEST_CASE("a creature has in its way what of a prop's triangles is between what it steps onto and its head") {
    const auto count = [](const SolidProp& prop, float feet) {
        return with({prop}).around(1, person, {0, feet, 0}, Walk::max_step_height, 0.0F).size();
    };
    const auto high = box({300, 0, -100}, {2000, 3000, 100});
    CHECK(count(high, 0) > 0);
    // As high as a step, and just over it.
    CHECK(count(box({300, 0, -100}, {2000, 768, 100}), 0) == 0);
    CHECK(count(box({300, 0, -100}, {2000, 780, 100}), 0) > 0);
    CHECK(count(high, 3000 - 768) == 0);
    CHECK(count(high, -1600) == 0);
    CHECK(count(high, -1590) > 0);
    CHECK(count(box({401, 0, -100}, {2000, 3000, 100}), 0) == 0);

    // Within the box round this triangle, and far from its sides.
    CHECK(count(solid({{-2000, 1000, -2000}, {-2000, 1000, 3000}, {3000, 1000, -2000}}), 0) == 0);

    // The outline of a triangle is cut at both heights: at 768 the gable is 232/1000 as wide as its base, and at 1600
    // the funnel is 1600/4000 as wide as its top.
    const auto width_of = [](const SolidProp& prop) {
        float left = 0.0F;
        float right = 0.0F;
        for (const auto& side : with({prop}).around(1, person, {0, 0, 0}, Walk::max_step_height, 5000.0F)) {
            for (const auto& end : {side.from, side.to}) {
                CHECK(end.y >= doctest::Approx(768.0F));
                CHECK(end.y <= doctest::Approx(1600.0F));
                left = std::min(left, end.x);
                right = std::max(right, end.x);
            }
        }
        return right - left;
    };
    CHECK(width_of(solid({{-1000, 0, 200}, {1000, 0, 200}, {0, 1000, 200}})) == doctest::Approx(464.0F));
    CHECK(width_of(solid({{-1000, 4000, 200}, {1000, 4000, 200}, {0, 0, 200}})) == doctest::Approx(800.0F));
}

TEST_CASE("there is room for a new creature where no creature, no prop and no box of a prop with a path map is near") {
    constexpr float radius = 500.0F;
    // A creature of this radius collides with 700 units around it.
    MonsterRecord kind;
    kind.radius = 1000;
    kind.height = 900;
    Obstacles by_a_creature;
    by_a_creature.set_creature(7, simulation::body_of(kind), {0, 0, 0});
    CHECK_FALSE(by_a_creature.has_room({1499, 0, 0}, radius));
    CHECK(by_a_creature.has_room({1501, 0, 0}, radius));
    CHECK_FALSE(by_a_creature.has_room({0, 931, 0}, radius));
    CHECK(by_a_creature.has_room({0, 933, 0}, radius));
    CHECK_FALSE(by_a_creature.has_room({0, -2047, 0}, radius));
    CHECK(by_a_creature.has_room({0, -2049, 0}, radius));

    // A long wall with a cylinder of 400 units around its place.
    auto wall = box({-3000, 0, -100}, {3000, 5000, 100});
    wall.full_body = {400.0F, 1000.0F};
    CHECK_FALSE(with({wall}).has_room({0, 0, 899}, radius));
    CHECK(with({wall}).has_room({0, 0, 901}, radius));
    CHECK(with({wall}).has_room({2000, 0, 0}, radius));
    CHECK(with({wall}).has_room({0, 1033, 0}, radius));

    wall.has_path_map = true;
    CHECK_FALSE(with({wall}).has_room({2000, 0, 599}, radius));
    CHECK(with({wall}).has_room({2000, 0, 601}, radius));
    CHECK_FALSE(with({wall}).has_room({3499, 0, 0}, radius));

    // The hall of a building.
    auto building = box({-3000, 0, -3000}, {3000, 5000, 3000});
    building.has_path_map = true;
    CHECK_FALSE(with({building}).has_room({0, 0, 0}, radius));
    building.holds_creatures = true;
    CHECK(with({building}).has_room({0, 0, 0}, radius));
    CHECK_FALSE(with({building}).has_room({2600, 0, 0}, radius));
}

TEST_CASE("a creature steps over what is no higher than half its radius") {
    constexpr Body dragon{3000.0F, 2500.0F};
    const auto count = [&](float height) {
        const auto obstacles = with({box({300, 0, -100}, {2000, height, 100})});
        return obstacles.around(1, dragon, {0, 0, 0}, Walk::max_step_height, 0.0F).size();
    };
    CHECK(count(1500) == 0);
    CHECK(count(1510) > 0);

    // A nest with a rim that rises over a step's height all around it.
    std::vector<Vec3> nest;
    constexpr int sides = 16;
    const auto corner = [](int side, float radius, float height) {
        const float angle = 6.2831853F * static_cast<float>(side) / sides;
        return Vec3{radius * std::cos(angle), height, radius * std::sin(angle)};
    };
    for (int i = 0; i < sides; ++i) {
        for (const float foot : {1500.0F, 3900.0F}) {
            nest.insert(nest.end(), {corner(i, foot, 0), corner(i, 2700, 1100), corner(i + 1, 2700, 1100),
                                     corner(i, foot, 0), corner(i + 1, 2700, 1100), corner(i + 1, foot, 0)});
        }
    }
    const auto obstacles = with({solid(std::move(nest))});
    const simulation::Paths paths(
        [](const Vec3& at, const Obstacles& props) {
            return props.surface_at(at.x, at.z, at.y + Walk::max_step_height).value_or(0.0F);
        },
        {}, obstacles);
    auto walk = walker_at({0, 0, 0});
    walk.body = dragon;
    REQUIRE(walk.go_to({9000, 0, 0}, paths));
    CHECK(!walked_path(walk, paths).gave_up);
    CHECK(flat_distance(walk.position, {9000, 0, 0}) <= Walk::arrival);
    REQUIRE(walk.go_to({0, 0, 0}, paths));
    CHECK(!walked_path(walk, paths).gave_up);
    CHECK(flat_distance(walk.position, {0, 0, 0}) <= Walk::arrival);
}

TEST_CASE("the distance to an obstacle is to the nearest point of its line, over the ground") {
    const simulation::Obstacle side{{0, 0, 0}, {1000, 700, 0}, 0};
    CHECK(side.distance_to({500, -900, 300}) == doctest::Approx(300.0F));
    CHECK(side.distance_to({-300, 0, 400}) == doctest::Approx(500.0F));
    CHECK(side.distance_to({1300, 0, 400}) == doctest::Approx(500.0F));
    const simulation::Obstacle cylinder{{100, 0, 100}, {100, 0, 100}, 50};
    CHECK(cylinder.distance_to({400, 0, 500}) == doctest::Approx(500.0F));
}

TEST_CASE("the surface of the props at a point is the highest in reach, and none of a round prop") {
    auto obstacles = with({box({-500, 0, -500}, {500, 300, 500}), round_prop({3000, 0, 0}, {500, 200})});
    obstacles.set_props(7, {box({0, 0, 0}, {900, 700, 900})});
    CHECK(obstacles.surface_at(-100, -100, 5000) == 300.0F);
    CHECK(obstacles.surface_at(100, 200, 5000) == 700.0F);
    CHECK(obstacles.surface_at(100, 200, 600) == 300.0F);
    CHECK(!obstacles.surface_at(100, 200, 200));
    CHECK(!obstacles.surface_at(3000, 0, 5000));
    CHECK(!obstacles.surface_at(-600, 0, 5000));
}

TEST_CASE("a copy of the obstacles stays as it was") {
    auto obstacles = with({box({-500, 0, -500}, {500, 300, 500})});
    obstacles.set_creature(2, person, {0, 0, 0});
    const auto copy = obstacles;
    obstacles.drop_props(0);
    obstacles.set_creature(2, person, {9000, 0, 0});
    CHECK(copy.surface_at(0, 0, 5000) == 300.0F);
    CHECK(copy.around(1, person, {0, 0, 0}, Walk::max_step_height, 0.0F).size() == 1);
}

TEST_CASE("a creature goes round what is in its way, not much further than it must") {
    const Vec3 goal{12000, 0, 0};
    SUBCASE("a round prop, or another creature that stands there") {
        for (const bool alive : {false, true}) {
            CAPTURE(alive);
            const Vec3 middle{6000, 0, 100};
            const Body body{900, 2000};
            auto obstacles = with({});
            if (alive) {
                obstacles.set_creature(2, body, middle);
            } else {
                obstacles.set_props(0, {round_prop(middle, body)});
            }
            const auto paths = overworld_paths(obstacles);
            auto walk = walker_at({0, 0, 0});
            REQUIRE(walk.go_to(goal, paths));
            const auto path = walked_path(walk, paths);
            CHECK(!path.gave_up);
            CHECK(walk.distance_to(goal) <= Walk::arrival);
            CHECK(path.nearest_to(middle) > 1299.0F);
            CHECK(path.nearest_to(middle) < 1700.0F);
            CHECK(path.length() < 12800.0F);
        }
    }
    SUBCASE("a wall, from far away and from where the first look reaches beyond it") {
        const auto obstacles = with({box({6000, 0, -2000}, {6200, 2000, 2000})});
        const auto paths = overworld_paths(obstacles);
        for (const float start : {0.0F, 3800.0F}) {
            CAPTURE(start);
            auto walk = walker_at({start, 0, 0});
            REQUIRE(walk.go_to(goal, paths));
            const auto path = walked_path(walk, paths);
            CHECK(!path.gave_up);
            CHECK(walk.distance_to(goal) <= Walk::arrival);
            CHECK(path.length() < 14000.0F - start);
            for (const auto& at : path.places) {
                const Vec3 nearest{std::clamp(at.x, 6000.0F, 6200.0F), 0.0F, std::clamp(at.z, -2000.0F, 2000.0F)};
                CHECK(flat_distance(at, nearest) > 399.0F);
                // It turns off long before it is at the wall.
                CHECK((std::abs(at.z) > 1500.0F || at.x < 5300.0F || at.x > 6200.0F));
            }
        }
    }
    SUBCASE("a prop between it and a level's wall, on the side away from the wall") {
        const auto bsp = walled_level();
        constexpr float units = formats::world_units_per_level_unit;
        const auto obstacles = with({round_prop({-60 * units, 0, -200 * units}, {500, 2000})});
        const simulation::Paths paths(bsp, {}, obstacles);
        auto walk = walker_at({-60 * units, level::rest_before_a_plane * units, -500 * units});
        const Vec3 beyond{-60 * units, 0, 50 * units};
        REQUIRE(walk.go_to(beyond, paths));
        const auto path = walked_path(walk, paths);
        CHECK(!path.gave_up);
        CHECK(walk.distance_to(beyond) <= Walk::arrival);
        CHECK(path.nearest_to({-60 * units, 0, -200 * units}) > 899.0F);
        CHECK(std::ranges::max(path.places, {}, &Vec3::x).x < -20 * units);
    }
}

TEST_CASE("a creature steps onto a low prop and walks over it") {
    const auto obstacles = with({box({4000, 0, -3000}, {8000, 600, 3000})});
    const auto paths = overworld_paths(obstacles);
    auto walk = walker_at({0, 0, 0});
    REQUIRE(walk.go_to({12000, 0, 0}, paths));
    const auto path = walked_path(walk, paths);
    CHECK(walk.distance_to({12000, 0, 0}) <= Walk::arrival);
    for (const auto& at : path.places) {
        CHECK(at.z == doctest::Approx(0.0F));
        CHECK(at.y == (at.x >= 4000.0F && at.x <= 8000.0F ? 600.0F : 0.0F));
    }
}

TEST_CASE("a creature crosses a gap in a level's floor on a prop") {
    const auto bsp = walled_level();
    constexpr float units = formats::world_units_per_level_unit;
    const auto obstacles = with({box({390 * units, -100, -1000}, {610 * units, 50, 1000})});
    const simulation::Paths paths(bsp, {}, obstacles);
    auto walk = walker_at({300 * units, level::rest_before_a_plane * units, 0});
    const Vec3 beyond{700 * units, 0, 0};
    REQUIRE(walk.go_to(beyond, paths));
    const auto path = walked_path(walk, paths);
    CHECK(walk.distance_to(beyond) <= Walk::arrival);
    for (const auto& at : path.places) {
        CHECK((at.x < 400 * units || at.x > 600 * units || at.y == 50.0F));
    }
    CHECK(!simulation::Paths(bsp, {}).walkable({300 * units, 0, 0}, beyond));
}

TEST_CASE("a creature gives up only when it is stopped for half a second on end") {
    Obstacles obstacles;
    const auto paths = overworld_paths(obstacles);
    auto walk = walker_at({0, 0, 0});
    REQUIRE(walk.go_to({30000, 0, 0}, paths));
    // Somebody steps in front of it for a third of every second.
    for (int i = 0; i < 300; ++i) {
        const bool in_front = i % 30 < 10;
        obstacles.set_creature(2, {5000, 2000}, in_front ? walk.position + Vec3{5450, 0, 0} : Vec3{-90000, 0, 0});
        CHECK(walk.update(frame, paths));
    }
    CHECK(walk.on_its_way());
    CHECK(walk.position.x > 5000.0F);
}

TEST_CASE("two creatures that meet pass each other") {
    Obstacles obstacles;
    const auto paths = overworld_paths(obstacles);
    auto one = walker_at({0, 0, 0}, 1);
    auto other = walker_at({12000, 0, 0}, 2);
    other.heading = 768.0F;
    REQUIRE(one.go_to({12000, 0, 0}, paths));
    REQUIRE(other.go_to({0, 0, 0}, paths));
    float nearest = 12000.0F;
    int frames = 0;
    for (int i = 0; i < 600; ++i) {
        frames += one.on_its_way() || other.on_its_way();
        for (auto* walk : {&one, &other}) {
            CHECK(walk->update(frame, paths));
            obstacles.set_creature(walk->number, walk->body, walk->position);
        }
        nearest = std::min(nearest, flat_distance(one.position, other.position));
    }
    CHECK(nearest > 798.0F);
    CHECK(nearest < 1500.0F);
    // A walker alone takes 201 frames. The limit fails if both dodge to the same side.
    CHECK(frames < 215);
    CHECK(one.distance_to({12000, 0, 0}) <= Walk::arrival);
    CHECK(other.distance_to({0, 0, 0}) <= Walk::arrival);
}

TEST_CASE("a creature that cannot get on gives up, and one that can still get nearer goes there first") {
    const auto obstacles = with({box({-1500, 0, -1500}, {1500, 3000, 1500})});
    const auto paths = overworld_paths(obstacles);
    auto walk = walker_at({-900, 0, 0});
    REQUIRE(walk.go_to({9000, 0, 0}, paths));
    const auto path = walked_path(walk, paths);
    CHECK(path.gave_up);
    CHECK(!walk.on_its_way());
    CHECK(walk.position.x > 500.0F);
    CHECK(walk.position.x < 1101.0F);

    // It cannot get any nearer: after standing still for half a second it gives up.
    const auto there = walk.position;
    REQUIRE(walk.go_to({9000, 0, walk.position.z}, paths));
    const auto still = walked_path(walk, paths);
    CHECK(still.gave_up);
    CHECK(flat_distance(there, walk.position) < 200.0F);
    CHECK(still.places.size() < 45);
}

TEST_CASE("a creature walks out of the prop that it stands in, across its middle too") {
    const auto obstacles = with({round_prop({0, 0, 0}, {1000, 2000})});
    const auto paths = overworld_paths(obstacles);
    for (const float goal : {6000.0F, -6000.0F}) {
        CAPTURE(goal);
        auto walk = walker_at({300, 0, 0});
        REQUIRE(walk.go_to({goal, 0, 0}, paths));
        const auto path = walked_path(walk, paths);
        CHECK(!path.gave_up);
        CHECK(walk.distance_to({goal, 0, 0}) <= Walk::arrival);
        CHECK(path.length() < 6400.0F);
    }
    // A walker that starts on the rim goes round the nest, as from anywhere else.
    auto walk = walker_at({1350, 0, 0});
    REQUIRE(walk.go_to({-6000, 0, 0}, paths));
    const auto path = walked_path(walk, paths);
    CHECK(walk.distance_to({-6000, 0, 0}) <= Walk::arrival);
    CHECK(path.nearest_to({0, 0, 0}) > 1299.0F);
}

TEST_CASE("a creature that stands in another does not walk through it") {
    Obstacles obstacles;
    obstacles.set_creature(2, {1000, 2000}, {0, 0, 0});
    const auto paths = overworld_paths(obstacles);
    auto walk = walker_at({300, 0, 0});
    REQUIRE(walk.go_to({-6000, 0, 0}, paths));
    CHECK(walked_path(walk, paths).nearest_to({0, 0, 0}) > 298.0F);
    REQUIRE(walk.go_to({6000, 0, 0}, paths));
    CHECK(!walked_path(walk, paths).gave_up);
    CHECK(walk.distance_to({6000, 0, 0}) <= Walk::arrival);
}

TEST_CASE("on the overworld a creature stays on its side of the water's edge") {
    Obstacles obstacles;
    // A lake 4000 long and 3000 wide, with its surface 1000 above the ground.
    const auto paths = overworld_paths(obstacles, [](const Vec3& place) {
        return place.x > 4000.0F && place.x < 8000.0F && std::abs(place.z) < 1500.0F && place.y < 1000.0F;
    });
    auto walk = walker_at({0, 0, 100});
    REQUIRE(walk.go_to({12000, 0, 100}, paths));
    const auto round = walked_path(walk, paths);
    CHECK(!round.gave_up);
    CHECK(walk.distance_to({12000, 0, 100}) <= Walk::arrival);
    const auto in_the_lake = [](const Vec3& at) {
        return at.x > 4000.0F && at.x < 8000.0F && std::abs(at.z) < 1500.0F;
    };
    CHECK(std::ranges::none_of(round.places, in_the_lake));

    walk = walker_at({0, 0, 0});
    walk.medium = Medium::Both;
    REQUIRE(walk.go_to({12000, 0, 0}, paths));
    CHECK(walked_path(walk, paths).length() < 12001.0F);
    CHECK(walk.distance_to({12000, 0, 0}) <= Walk::arrival);

    walk = walker_at({6000, 0, 0});
    walk.medium = Medium::Water;
    REQUIRE(walk.go_to({12000, 0, 0}, paths));
    const auto swum = walked_path(walk, paths);
    CHECK(swum.gave_up);
    CHECK(std::ranges::all_of(swum.places, in_the_lake));
    CHECK(walk.position.x > 7000.0F);

    // A tall body wades through.
    walk = walker_at({0, 0, 0});
    walk.body.height = 2100.0F;
    REQUIRE(walk.go_to({12000, 0, 0}, paths));
    CHECK(walked_path(walk, paths).length() < 12001.0F);
    CHECK(walk.distance_to({12000, 0, 0}) <= Walk::arrival);
}

TEST_CASE("a creature takes the same path every time, however long the search for it takes") {
    const auto props = [] {
        return with({box({3000, 0, -3000}, {3200, 2000, 1000}), box({6000, 0, -1000}, {6200, 2000, 4000}),
                     round_prop({9000, 0, 0}, {800, 2000})});
    };
    const auto path = [&](bool waits) {
        const auto obstacles = props();
        const auto paths = overworld_paths(obstacles);
        auto walk = walker_at({0, 0, 0});
        walk.go_to({12000, 0, 0}, paths);
        std::vector<Vec3> places;
        while (places.size() < 400) {
            walk.update(frame, paths);
            places.push_back(walk.position);
            if (waits) {
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        }
        return places;
    };
    const auto first = path(false);
    CHECK(flat_distance(first.back(), {12000, 0, 0}) <= Walk::arrival);
    CHECK(path(true) == first);
}

TEST_CASE("a creature that something stops stands, and tries again a second later") {
    level::Creature made;
    made.number = 1;
    MonsterRecord kind;
    kind.speed = 64;
    std::minstd_rand random;
    simulation::WorldFlags flags;
    // It wanders between two waypoints of a level, and is walled in at the first.
    const auto bsp = walled_level();
    constexpr float units = formats::world_units_per_level_unit;
    made.position = {-500 * units, level::rest_before_a_plane * units, 0};
    const auto& at = made.position;
    auto obstacles = with({box({at.x - 360, at.y - 100, -360}, {at.x + 360, at.y + 3000, 360})});
    const simulation::Paths paths(bsp, waypoints_at({{{-500, 64, 0}, {1}}, {{-900, 64, 0}, {0}}}), obstacles);
    simulation::ActingCreature creature(made, kind, 300.0F);
    CHECK(creature.body() == simulation::body_of(kind));
    std::vector<std::size_t> started;
    const auto live = [&](float seconds) {
        for (float now = 0.0F; now < seconds; now += frame) {
            creature.update(frame, {paths, 2, flags, random, std::nullopt});
            obstacles.set_creature(made.number, creature.body(), creature.position());
            if (const auto action = creature.take_action()) {
                started.push_back(*action);
            }
        }
    };
    live(6.0F);
    CHECK(flat_distance(creature.position(), at) < 2.0F);
    CHECK(started == std::vector<std::size_t>{level::creature_action::walk, level::creature_action::stand});

    obstacles.drop_props(0);
    live(3.0F);
    CHECK(started.back() == level::creature_action::walk);
    CHECK(flat_distance(creature.position(), at) > 1000.0F);
}

TEST_CASE("a line stops at the side of a prop that is nearest, whichever way that faces") {
    Obstacles obstacles;
    SolidProp post;
    post.body = Body{100.0F, 500.0F};
    post.centre = {1000.0F, 0.0F, 0.0F};
    post.radius = 100.0F;
    SolidProp board;
    board.triangles = {{2000.0F, 0.0F, -500.0F}, {2000.0F, 1000.0F, -500.0F}, {2000.0F, 0.0F, 500.0F}};
    board.centre = {2000.0F, 0.0F, 0.0F};
    board.radius = 500.0F;
    const auto meets = [&](const Vec3& from, const Vec3& to) { return obstacles.meets_a_prop(from, to); };
    for (const auto& props : {std::vector{board, post}, std::vector{post, board}}) {
        obstacles.set_props(3, props);
        const auto nearest = meets({0.0F, 200.0F, 0.0F}, {3000.0F, 200.0F, 0.0F});
        REQUIRE(nearest);
        CHECK(nearest->x == doctest::Approx(900.0F));
        CHECK(nearest->y == doctest::Approx(200.0F));
    }

    // A line above the post hits the board behind it, and a line straight down hits the post's top.
    const auto at_the_board = meets({0.0F, 600.0F, -300.0F}, {3000.0F, 600.0F, -300.0F});
    REQUIRE(at_the_board);
    CHECK(at_the_board->x == doctest::Approx(2000.0F));
    CHECK(meets({3000.0F, 600.0F, -300.0F}, {1500.0F, 600.0F, -300.0F}).has_value());
    const auto on_the_top = meets({1000.0F, 900.0F, 0.0F}, {1000.0F, 100.0F, 0.0F});
    REQUIRE(on_the_top);
    CHECK(on_the_top->y == doctest::Approx(500.0F));

    CHECK(!meets({0.0F, 900.0F, 400.0F}, {3000.0F, 900.0F, 400.0F}));
    CHECK(!meets({0.0F, 200.0F, 0.0F}, {800.0F, 200.0F, 0.0F}));
    CHECK(!meets({1000.0F, 200.0F, 0.0F}, {1500.0F, 200.0F, 0.0F}));
    CHECK(!meets({1000.0F, 700.0F, 0.0F}, {1000.0F, 600.0F, 0.0F}));
}

TEST_CASE("the first creature near a line is found, however near the line starts to it") {
    Obstacles obstacles;
    const Vec3 from{0.0F, 1200.0F, 0.0F};
    const Vec3 to{8000.0F, 1200.0F, 0.0F};
    const auto first = [&](float radius, std::uint32_t but = 9) {
        return obstacles.first_creature_on(from, to, radius, but);
    };
    CHECK(!first(384.0F));
    obstacles.set_creature(9, person, from);
    CHECK(!first(384.0F));
    obstacles.set_creature(0, person, {8000.0F, 0.0F, 0.0F});
    CHECK(first(128.0F) == 0U);

    // One beside the line counts within the radius of its body and that of the ball.
    obstacles.set_creature(5, person, {4000.0F, 0.0F, 700.0F});
    CHECK(first(128.0F) == 0U);
    CHECK(first(384.0F) == 5U);
    // One above or below it does not.
    obstacles.set_creature(5, person, {4000.0F, 3000.0F, 0.0F});
    CHECK(first(384.0F) == 0U);
    obstacles.set_creature(5, person, {4000.0F, -700.0F, 0.0F});
    CHECK(first(384.0F) == 5U);
    obstacles.set_creature(5, person, {4000.0F, -900.0F, 0.0F});
    CHECK(first(384.0F) == 0U);
    // One that stands by the start of the line counts.
    obstacles.set_creature(5, person, {-100.0F, 0.0F, 700.0F});
    CHECK(first(384.0F) == 5U);
    obstacles.set_creature(5, person, {-100.0F, 0.0F, 800.0F});
    CHECK(first(384.0F) == 0U);
}
