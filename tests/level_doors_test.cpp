#include "engine/level/doors.h"

#include "engine/formats/byte_reader.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace odl;
using formats::FormatError;
using formats::LevelBsp;
using formats::Vec3;
using level::Door;
using level::doors_of;
using level::ModelPlacement;

namespace {

LevelBsp level_of(const std::string& entities, std::size_t models = 3) {
    LevelBsp bsp;
    bsp.entities = LevelBsp::parse_entities(entities);
    bsp.models.resize(models);
    return bsp;
}

const std::string world = R"({ "classname" "worldspawn" "worldtype" "0" })";

std::string door(const std::string& keys) {
    return world + "{ \"classname\" \"func_door\" " + keys + " }";
}

const std::string sliding = R"("model" "*2" "d6entid" "7" "d6type" "1" "d6axis" "1" "d6maxmove" "-96" "d6flags" "0")";

void check_position(const Vec3& found, const Vec3& expected) {
    CHECK(found.x == doctest::Approx(expected.x).epsilon(0.0001));
    CHECK(found.y == doctest::Approx(expected.y).epsilon(0.0001));
    CHECK(found.z == doctest::Approx(expected.z).epsilon(0.0001));
}

Door turning(std::uint8_t axis, float open_at, const Vec3& hinge = {}) {
    return {1, 0, Door::Kind::Rotating, axis, open_at, hinge};
}

} // namespace

TEST_CASE("doors_of makes a door of every entity that names a model, in the order of the entities") {
    const auto bsp = level_of(
        world + "{ \"classname\" \"func_door\" " + sliding + " }" +
        R"({ "classname" "light" "origin" "1 2 3" "d6light" "200" "d6entid" "3" "d6type" "3" })" +
        R"({ "classname" "gate" "model" "*1" "d6entid" "12" "d6type" "2" "d6axis" "2" "d6maxmove" "256"
             "d6rotx" "10" "d6roty" "0.5" "d6rotz" "-20" })");

    const auto doors = doors_of(bsp);

    REQUIRE(doors.size() == 2);
    CHECK(doors[0] == Door{2, 7, Door::Kind::Sliding, 1, -96.0F, {}});
    CHECK(doors[1] == Door{1, 12, Door::Kind::Rotating, 2, 256.0F, {10.0F, 0.5F, -20.0F}});
    CHECK(doors_of(level_of(world, 1)).empty());
}

TEST_CASE("doors_of refuses a door the game could not move") {
    const auto refused = [](const std::string& keys, std::size_t models = 3) {
        CHECK_THROWS_AS(doors_of(level_of(door(keys), models)), FormatError);
    };
    CHECK(doors_of(level_of(door(sliding))).size() == 1);

    SUBCASE("of a model the level does not have, of the level itself, or of none by its name") {
        refused(sliding, 2);
        refused(R"("model" "*0" "d6entid" "7" "d6type" "1" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "2" "d6entid" "7" "d6type" "1" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "*two" "d6entid" "7" "d6type" "1" "d6axis" "1" "d6maxmove" "-96")");
    }
    SUBCASE("of a model another door has") {
        CHECK_THROWS_AS(doors_of(level_of(door(sliding) + "{ " + sliding + " }")), FormatError);
    }
    SUBCASE("of an unknown kind or along an unknown axis") {
        refused(R"("model" "*2" "d6entid" "7" "d6type" "3" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "0" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "1" "d6axis" "3" "d6maxmove" "-96")");
    }
    SUBCASE("with an id beyond the game's table of doors") {
        refused(R"("model" "*2" "d6entid" "2048" "d6type" "1" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "*2" "d6entid" "-1" "d6type" "1" "d6axis" "1" "d6maxmove" "-96")");
        CHECK(doors_of(level_of(door(R"("model" "*2" "d6entid" "2047" "d6type" "1" "d6axis" "1" "d6maxmove" "1")")))
                  .front()
                  .id == 2047);
    }
    SUBCASE("without its kind, its axis, its id or how far it opens") {
        refused(R"("model" "*2" "d6entid" "7" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "1" "d6maxmove" "-96")");
        refused(R"("model" "*2" "d6type" "1" "d6axis" "1" "d6maxmove" "-96")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "1" "d6axis" "1")");
    }
    SUBCASE("with a length that is not a finite number") {
        refused(R"("model" "*2" "d6entid" "7" "d6type" "1" "d6axis" "1" "d6maxmove" "far")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "1" "d6axis" "1" "d6maxmove" "inf")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "2" "d6axis" "1" "d6maxmove" "256" "d6rotx" "nan")");
        refused(R"("model" "*2" "d6entid" "7" "d6type" "2" "d6axis" "1" "d6maxmove" "256" "d6rotz" "1 2")");
    }
}

TEST_CASE("a sliding door is translated by its position along its axis from where the file has it") {
    const Vec3 corner{4, 5, 6};
    check_position(Door{1, 0, Door::Kind::Sliding, 0, 64.0F, {}}.placement(16.0F).to_world(corner), {20, 5, 6});
    check_position(Door{1, 0, Door::Kind::Sliding, 1, -96.0F, {}}.placement(-96.0F).to_world(corner), {4, -91, 6});
    check_position(Door{1, 0, Door::Kind::Sliding, 2, 64.0F, {}}.placement(64.0F).to_world(corner), {4, 5, 70});
    CHECK(Door{1, 0, Door::Kind::Sliding, 2, 64.0F, {}}.placement(0.0F) == ModelPlacement{});
}

TEST_CASE("a rotating door rotates about its axis through its hinge, 1024 units to the turn") {
    SUBCASE("about x, from y towards z") {
        check_position(turning(0, 256.0F).placement(256.0F).to_world({5, 8, 0}), {5, 0, 8});
        check_position(turning(0, 256.0F).placement(256.0F).to_world({5, 0, 8}), {5, -8, 0});
    }
    SUBCASE("about y, from z towards x") {
        check_position(turning(1, 256.0F).placement(256.0F).to_world({0, 5, 8}), {8, 5, 0});
        check_position(turning(1, 256.0F).placement(256.0F).to_world({8, 5, 0}), {0, 5, -8});
    }
    SUBCASE("about z, from x towards y") {
        check_position(turning(2, 256.0F).placement(256.0F).to_world({8, 0, 5}), {0, 8, 5});
        check_position(turning(2, 256.0F).placement(256.0F).to_world({0, 8, 5}), {-8, 0, 5});
    }
    SUBCASE("the other way for a negative position") {
        check_position(turning(1, -256.0F).placement(-256.0F).to_world({0, 5, 8}), {-8, 5, 0});
        check_position(turning(1, -256.0F).placement(-128.0F).to_world({0, 0, 1}),
                       {-std::sqrt(0.5F), 0, std::sqrt(0.5F)});
    }
    SUBCASE("about the hinge, which stays where it is") {
        const auto door = turning(1, 256.0F, {10, 0, -20});
        check_position(door.placement(256.0F).to_world({10, 5, -82}), {-52, 5, -20});
        check_position(door.placement(100.0F).to_world({10, 77, -20}), {10, 77, -20});
        check_position(door.placement(512.0F).to_world({13, 5, -27}), {7, 5, -13});
    }
    SUBCASE("a door at position 0 stays as the file has it") {
        CHECK(turning(1, 256.0F, {10, 0, -20}).placement(0.0F) == ModelPlacement{});
    }
}

TEST_CASE("a placement's inverse takes a point back to where the file has it") {
    const auto placement = turning(2, 480.0F, {3, -4, 5}).placement(333.0F);
    const Vec3 corner{40, 50, 60};

    check_position(placement.to_model(placement.to_world(corner)), corner);
    check_position(Door{1, 0, Door::Kind::Sliding, 0, 64.0F, {}}.placement(16.0F).to_model({20, 5, 6}), {4, 5, 6});
    check_position(ModelPlacement{}.to_model(corner), corner);
}

TEST_CASE("a door moves towards open and towards shut and stops at either") {
    SUBCASE("one that opens towards positive positions") {
        const auto door = turning(1, 256.0F);
        CHECK(door.nearer_open(0.0F, 100.0F) == 100.0F);
        CHECK(door.nearer_open(200.0F, 100.0F) == 256.0F);
        CHECK(door.nearer_open(256.0F, 1.0F) == 256.0F);
        CHECK(door.nearer_shut(100.0F, 30.0F) == 70.0F);
        CHECK(door.nearer_shut(20.0F, 30.0F) == 0.0F);
        CHECK_FALSE(door.rotates_endlessly());
    }
    SUBCASE("one that opens towards negative positions") {
        const Door door{1, 0, Door::Kind::Sliding, 1, -96.0F, {}};
        CHECK(door.nearer_open(0.0F, 40.0F) == -40.0F);
        CHECK(door.nearer_open(-80.0F, 40.0F) == -96.0F);
        CHECK(door.nearer_shut(-40.0F, 30.0F) == -10.0F);
        CHECK(door.nearer_shut(-10.0F, 30.0F) == 0.0F);
    }
    SUBCASE("one that opens by a full turn rotates without end, in one direction") {
        const auto door = turning(2, 1024.0F);
        CHECK(door.rotates_endlessly());
        CHECK(door.nearer_open(1000.0F, 40.0F) == 16.0F);
        CHECK(door.nearer_shut(1000.0F, 40.0F) == 16.0F);
        const auto other = turning(2, -1024.0F);
        CHECK(other.rotates_endlessly());
        CHECK(other.nearer_open(10.0F, 40.0F) == 994.0F);
        CHECK(other.nearer_shut(994.0F, 40.0F) == 954.0F);
    }
    SUBCASE("a door that slides 1024 units is a door like any other") {
        const Door door{1, 0, Door::Kind::Sliding, 0, 1024.0F, {}};
        CHECK_FALSE(door.rotates_endlessly());
        CHECK(door.nearer_open(1000.0F, 40.0F) == 1024.0F);
    }
}

TEST_CASE("placements gives every model of a level its transform, those that are no doors as the file has them") {
    const auto bsp = level_of(world, 4);
    const std::vector<Door> doors{{3, 0, Door::Kind::Sliding, 0, 64.0F, {}}, turning(1, 256.0F, {10, 0, -20})};

    const auto made = level::placements(bsp, doors, std::vector<float>{16.0F, 256.0F});

    REQUIRE(made.size() == 4);
    CHECK(made[0] == ModelPlacement{});
    CHECK(made[2] == ModelPlacement{});
    CHECK(made[1] == doors[1].placement(256.0F));
    CHECK(made[3] == doors[0].placement(16.0F));
    CHECK_THROWS_AS(level::placements(bsp, doors, std::vector<float>{16.0F}), std::invalid_argument);
    CHECK_THROWS_AS(level::placements(level_of(world, 2), doors, std::vector<float>{16.0F, 256.0F}), std::out_of_range);
}

TEST_CASE("the doors of a level open and shut together, and are on their way until all have arrived") {
    const auto bsp = level_of(world);
    const Door slides{1, 0, Door::Kind::Sliding, 1, 40.0F, {}};
    const Door further{2, 0, Door::Kind::Sliding, 1, 80.0F, {}};
    level::MovingDoors doors(bsp, {slides, further}, 0.0F);
    const auto heights = [&] {
        return std::vector{doors.placements()[1].translation.y, doors.placements()[2].translation.y};
    };
    // They move 4 units in 35 ms.
    constexpr float step = 0.035F;
    REQUIRE(doors.placements().size() == 3);
    CHECK(!doors.update(step));
    doors.open(true);
    CHECK(doors.are_open());
    CHECK(doors.moving());
    CHECK(doors.update(step * 5.0F));
    CHECK(heights() == std::vector{20.0F, 20.0F});
    CHECK(!doors.update(0.0F));
    CHECK(doors.update(step * 10.0F));
    CHECK(heights() == std::vector{40.0F, 60.0F});
    CHECK(doors.update(step * 10.0F));
    CHECK(doors.moving());
    CHECK(!doors.update(step * 10.0F));
    CHECK(!doors.moving());
    CHECK(heights() == std::vector{40.0F, 80.0F});
    doors.open(false);
    CHECK(doors.update(step * 100.0F));
    CHECK(heights() == std::vector{0.0F, 0.0F});
}

TEST_CASE("doors can start open, and one that rotates endlessly does so while they are") {
    const auto bsp = level_of(world);
    const auto endless = turning(1, 1024.0F);
    level::MovingDoors doors(bsp, {endless}, 1.0F);
    CHECK(doors.are_open());
    CHECK(!doors.moving());
    const auto at_first = doors.placements()[1];
    CHECK(at_first == level::MovingDoors(bsp, {endless}, 0.0F).placements()[1]);
    CHECK(doors.update(0.35F));
    CHECK(!doors.moving());
    const auto later = doors.placements()[1];
    CHECK(later != at_first);
    doors.open(false);
    CHECK(!doors.update(0.35F));
    CHECK(doors.placements()[1] == later);

    const Door slides{1, 0, Door::Kind::Sliding, 1, 40.0F, {}};
    CHECK(level::MovingDoors(bsp, {slides}, 0.5F).placements()[1].translation.y == 20.0F);
    level::MovingDoors none(bsp, {}, 1.0F);
    CHECK(none.placements().empty());
    none.open(false);
    CHECK(!none.moving());
}

TEST_CASE("a door that is sent goes by itself at its own speed, and tells when it has arrived") {
    using Arrivals = std::vector<level::MovingDoors::Arrival>;
    const auto bsp = level_of(world);
    const Door slides{1, 7, Door::Kind::Sliding, 1, 40.0F, {}};
    const Door further{2, 9, Door::Kind::Sliding, 1, 80.0F, {}};
    level::MovingDoors doors(bsp, {slides, further}, 0.0F);
    const auto heights = [&] {
        return std::vector{doors.placements()[1].translation.y, doors.placements()[2].translation.y};
    };
    constexpr float step = level::seconds_per_door_speed;
    CHECK(doors.with_id(9) == 1);
    CHECK(!doors.with_id(8));

    doors.send(1, {true, 8.0F});
    CHECK(doors.moving());
    CHECK(doors.update(step * 5.0F));
    CHECK(heights() == std::vector{0.0F, 40.0F});
    CHECK(doors.take_arrivals().empty());
    CHECK(doors.update(step * 5.0F));
    CHECK(heights() == std::vector{0.0F, 80.0F});
    CHECK(doors.take_arrivals() == Arrivals{{9, true, true}});
    CHECK(!doors.update(step));
    CHECK(!doors.moving());
    CHECK(doors.take_arrivals().empty());

    // A door that is already at its destination arrives at once.
    doors.send(0, {false, 4.0F});
    CHECK(!doors.update(step));
    CHECK(doors.take_arrivals() == Arrivals{{7, false, true}});
}

TEST_CASE("a door tells when it starts to move one way and when it gets to the end of it") {
    using Legs = std::vector<level::MovingDoors::Leg>;
    const auto bsp = level_of(world);
    const Door slides{1, 7, Door::Kind::Sliding, 1, 40.0F, {}};
    const Door further{2, 9, Door::Kind::Sliding, 1, 80.0F, {}};
    level::MovingDoors doors(bsp, {slides, further}, 0.0F);
    constexpr float step = level::seconds_per_door_speed;
    bool in_the_way = false;
    const auto ask = [&](const Door&, const std::vector<ModelPlacement>&, const formats::Vec3&) {
        return in_the_way ? level::Clearance::Blocked : level::Clearance::Free;
    };
    const auto after = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            doors.update(step, ask);
        }
        return doors.take_legs();
    };
    // Of two doors that go together only the first tells, and it goes on without the other.
    doors.send(0, {true, 8.0F}, 1);
    CHECK(after(1) == Legs{{7, false}});
    CHECK(after(3).empty());
    CHECK(after(20) == Legs{{7, true}});
    // One that is there already.
    doors.send(0, {true, 8.0F});
    CHECK(after(3) == Legs{{7, true}});

    // One that is blocked goes back to the end and comes again.
    doors.send(0, {false, 8.0F});
    CHECK(after(2) == Legs{{7, false}});
    in_the_way = true;
    CHECK(after(1).empty());
    in_the_way = false;
    CHECK(after(3) == Legs{{7, false}, {7, true}});
    CHECK(after(20) == Legs{{7, false}, {7, true}});

    // One that stops before the end only starts, and one that no event has sent does not tell.
    doors.send(0, {true, 8.0F, 16.0F});
    CHECK(after(20) == Legs{{7, false}});
    doors.open(false);
    CHECK(after(20).empty());
}

TEST_CASE("a door that goes a limited way stops there, and turns round for good when it is blocked") {
    using Arrivals = std::vector<level::MovingDoors::Arrival>;
    const auto bsp = level_of(world);
    level::MovingDoors doors(bsp, {{1, 7, Door::Kind::Sliding, 1, 40.0F, {}}}, 0.0F);
    const auto height = [&] { return doors.placements()[1].translation.y; };
    constexpr float step = level::seconds_per_door_speed;
    doors.send(0, {true, 4.0F, 10.0F});
    doors.update(step);
    doors.update(step);
    CHECK(height() == 8.0F);
    CHECK(doors.take_arrivals().empty());
    doors.update(step);
    CHECK(height() == 10.0F);
    CHECK(doors.take_arrivals() == Arrivals{{7, true, false}});
    CHECK(!doors.update(step));

    const auto low = [&](const Door&, const std::vector<ModelPlacement>& next, const formats::Vec3&) {
        return next[1].translation.y > 15.0F ? level::Clearance::Blocked : level::Clearance::Free;
    };
    doors.send(0, {true, 4.0F, 12.0F});
    doors.update(step, low);
    CHECK(height() == 14.0F);
    doors.update(step, low);
    CHECK(height() == 14.0F);
    doors.update(step, low);
    doors.update(step, low);
    CHECK(height() == 6.0F);
    CHECK(doors.take_arrivals() == Arrivals{{7, false, false}});
}

TEST_CASE("of two doors that are sent together, both turn back when one is blocked") {
    const auto bsp = level_of(world);
    const Door slides{1, 7, Door::Kind::Sliding, 1, 40.0F, {}};
    const Door further{2, 9, Door::Kind::Sliding, 1, 80.0F, {}};
    level::MovingDoors doors(bsp, {slides, further}, 0.0F);
    const auto heights = [&] {
        return std::vector{doors.placements()[1].translation.y, doors.placements()[2].translation.y};
    };
    const auto second_is_held = [&](const Door& door, const std::vector<ModelPlacement>& next, const formats::Vec3&) {
        return door.id == 9 && next[2].translation.y > 10.0F ? level::Clearance::Blocked : level::Clearance::Free;
    };
    constexpr float step = level::seconds_per_door_speed;
    doors.send(0, {true, 4.0F}, 1);
    doors.update(step, second_is_held);
    doors.update(step, second_is_held);
    CHECK(heights() == std::vector{8.0F, 8.0F});
    doors.update(step, second_is_held);
    CHECK(heights() == std::vector{12.0F, 8.0F});
    doors.update(step, second_is_held);
    CHECK(heights() == std::vector{8.0F, 4.0F});

    // A door that is then sent on its own keeps moving when the other is blocked again.
    doors.send(0, {true, 4.0F});
    for (int i = 0; i < 6; ++i) {
        doors.update(step, second_is_held);
    }
    CHECK(heights() == std::vector{32.0F, 4.0F});
}

TEST_CASE("a door that rotates endlessly does so whichever way it is sent") {
    const auto bsp = level_of(world);
    level::MovingDoors doors(bsp, {turning(1, 1024.0F)}, 0.0F);
    const auto at_first = doors.placements()[1];
    doors.send(0, {false, 4.0F});
    CHECK(doors.update(0.35F));
    CHECK(doors.placements()[1] != at_first);
    CHECK(doors.take_arrivals().empty());
}

TEST_CASE("a door that is sent to loop starts again from shut once it is open, until it is stopped") {
    const auto bsp = level_of(world);
    level::MovingDoors doors(bsp, {{1, 7, Door::Kind::Sliding, 1, 40.0F, {}}}, 0.0F);
    const auto height = [&] { return doors.placements()[1].translation.y; };
    constexpr float step = level::seconds_per_door_speed;
    doors.send(0, {true, 16.0F, std::nullopt, true});
    doors.update(step);
    doors.update(step);
    CHECK(height() == 32.0F);
    CHECK(doors.update(step));
    CHECK(height() == 0.0F);
    doors.update(step);
    CHECK(height() == 16.0F);
    CHECK(!doors.moving());
    CHECK(doors.take_arrivals().empty());

    // A blocked door waits.
    const auto held = [&](const Door&, const std::vector<ModelPlacement>& next, const formats::Vec3&) {
        return next[1].translation.y > 20.0F ? level::Clearance::Blocked : level::Clearance::Free;
    };
    doors.update(step, held);
    doors.update(step, held);
    CHECK(height() == 16.0F);
    doors.update(step);
    CHECK(height() == 32.0F);

    doors.stop(0);
    CHECK(!doors.update(step));
    CHECK(height() == 32.0F);

    // Sent towards shut with `loops`, the door stays shut.
    doors.send(0, {false, 16.0F, std::nullopt, true});
    for (int i = 0; i < 4; ++i) {
        doors.update(step);
    }
    CHECK(height() == 0.0F);
    CHECK(doors.take_arrivals().empty());
}
