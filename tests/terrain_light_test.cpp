#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/ground_light.h"
#include "engine/terrain/object_light.h"
#include "engine/terrain/party_light.h"
#include "engine/terrain/rules.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using namespace odl;
using terrain::collectors_rules;
using terrain::GroundLight;
using terrain::LitGround;
using terrain::ObjectLight;
using terrain::steam_rules;

namespace {

using Rgb = std::array<float, 3>;

constexpr data::LightFactors usual{1.33F, 0.5F, 0.5F};

void check_colour(const level::Colour& colour, const level::Colour& expected) {
    for (std::size_t part = 0; part < 3; ++part) {
        CAPTURE(part);
        CHECK(colour[part] == doctest::Approx(expected[part]));
    }
}

} // namespace

TEST_CASE("a light on the ground reaches a point by its distance, and raises the shade there in the Collector's "
          "Edition") {
    const std::vector<GroundLight> lights{{{10000.0F, 500.0F, 20000.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}};

    CHECK(terrain::lit(collectors_rules, lights, {10000.0F, 500.0F, 20000.0F}, 90) == LitGround{200, 255});
    CHECK(terrain::lit(collectors_rules, lights, {11000.0F, 500.0F, 20000.0F}, 90) == LitGround{150, 191});
    CHECK(terrain::lit(collectors_rules, lights, {12000.0F, 500.0F, 20000.0F}, 90) == LitGround{100, 127});

    SUBCASE("the distance counts the height") {
        CHECK(terrain::lit(collectors_rules, lights, {12000.0F, 2000.0F, 20000.0F}, 10) == LitGround{75, 95});
        CHECK(terrain::lit(collectors_rules, lights, {12000.0F, -1000.0F, 20000.0F}, 10) == LitGround{75, 95});
    }
    SUBCASE("a point at the light's radius or beyond it takes nothing") {
        CHECK(terrain::lit(collectors_rules, lights, {10000.0F, -1900.0F, 23200.0F}, 90) == LitGround{90, 0});
        CHECK(terrain::lit(collectors_rules, lights, {15000.0F, 500.0F, 20000.0F}, 90) == LitGround{90, 0});
    }
    SUBCASE("a shade above the light's intensity stays, and the light still shows") {
        CHECK(terrain::lit(collectors_rules, lights, {11000.0F, 500.0F, 20000.0F}, 220) == LitGround{220, 191});
    }
    SUBCASE("the Steam release leaves the shade as it is") {
        CHECK(terrain::lit(steam_rules, lights, {10000.0F, 500.0F, 20000.0F}, 90) == LitGround{90, 255});
        CHECK(terrain::lit(steam_rules, lights, {11000.0F, 500.0F, 20000.0F}, 90) == LitGround{90, 191});
    }
    SUBCASE("of several lights a point takes the most of each") {
        const std::vector<GroundLight> two{lights[0], {{12000.0F, 500.0F, 20000.0F}, 2000.0F, {0.0F, 60.0F, 0.0F}}};
        // Half of the first, which is the stronger, and three quarters of the second.
        CHECK(terrain::lit(collectors_rules, two, {12000.0F, 500.0F, 20500.0F}, 0) ==
              terrain::LitGround{96, 191});
        CHECK(terrain::lit(collectors_rules, two, {12000.0F, 500.0F, 20500.0F}, 0).shade ==
              terrain::lit(collectors_rules, lights, {12000.0F, 500.0F, 20500.0F}, 0).shade);
    }
    SUBCASE("no lights and a light without a radius leave a point as it is") {
        CHECK(terrain::lit(collectors_rules, {}, {10000.0F, 500.0F, 20000.0F}, 90) == LitGround{90, 0});
        const std::vector<GroundLight> none{{{10000.0F, 500.0F, 20000.0F}, 0.0F, {200.0F, 100.0F, 50.0F}}};
        CHECK(terrain::lit(collectors_rules, none, {10000.0F, 500.0F, 20000.0F}, 90) == LitGround{90, 0});
    }
}

TEST_CASE("what stands on the ground takes the light at the corner of its cell and a shade raised by the nine "
          "points round it") {
    // At the corner of cell (5, 7), on the ground.
    const std::vector<GroundLight> lights{{{5120.0F, 100.0F, 7168.0F}, 4096.0F, {255.0F, 255.0F, 255.0F}}};

    // 255 at the corner eight times, 191 at four points and 164 at four, over sixteen.
    CHECK(terrain::lit_under(collectors_rules, lights, 5420.0F, 7868.0F, 100.0F, 100) == LitGround{216, 255});
    CHECK(terrain::lit_under(collectors_rules, lights, 5120.0F, 7168.0F, 100.0F, 100) == LitGround{216, 255});
    CHECK(terrain::lit_under(collectors_rules, lights, 6143.0F, 8191.0F, 100.0F, 100) == LitGround{216, 255});

    SUBCASE("in the next cell the corner is a cell from the light") {
        CHECK(terrain::lit_under(collectors_rules, lights, 6149.0F, 7200.0F, 100.0F, 100) == LitGround{177, 191});
    }
    SUBCASE("a shade above what the lights raise it to stays") {
        CHECK(terrain::lit_under(collectors_rules, lights, 5420.0F, 7868.0F, 100.0F, 230) == LitGround{230, 255});
    }
    SUBCASE("the points are as high as the ground under the object") {
        CHECK(terrain::lit_under(collectors_rules, lights, 5420.0F, 7868.0F, 3172.0F, 0).light == 63);
        CHECK(terrain::lit_under(collectors_rules, lights, 5420.0F, 7868.0F, 4300.0F, 9) == LitGround{9, 0});
    }
    SUBCASE("the Steam release leaves the shade as it is") {
        CHECK(terrain::lit_under(steam_rules, lights, 5420.0F, 7868.0F, 100.0F, 100) == LitGround{100, 255});
        CHECK(terrain::lit_under(steam_rules, lights, 6149.0F, 7200.0F, 100.0F, 100) == LitGround{100, 191});
    }
    SUBCASE("without lights nothing changes") {
        CHECK(terrain::lit_under(collectors_rules, {}, 5420.0F, 7868.0F, 100.0F, 100) == LitGround{100, 0});
    }
}

TEST_CASE("the Collector's Edition shows the ground's own colour where a light source reaches it") {
    const Rgb own{200.0F, 100.0F, 50.5F};
    const Rgb day{128.0F, 255.0F, 64.0F};

    CHECK(terrain::ground_colour(collectors_rules, own, day, 0, 0.0F) == Rgb{100.0F, 100.0F, 12.0F});
    CHECK(terrain::ground_colour(collectors_rules, own, day, 0, 0.0F) == terrain::in_daylight(own, day));
    CHECK(terrain::ground_colour(collectors_rules, own, day, 255, 0.0F) == Rgb{200.0F, 100.0F, 50.0F});
    // A fifth of the ground's own colour and four fifths of its colour in daylight.
    CHECK(terrain::ground_colour(collectors_rules, own, day, 51, 0.0F) == Rgb{120.0F, 100.0F, 19.0F});

    SUBCASE("whatever the hour") {
        CHECK(terrain::ground_colour(collectors_rules, own, day, 51, 12.0F) == Rgb{120.0F, 100.0F, 19.0F});
    }
    SUBCASE("and its cover the shade under it as a grey") {
        CHECK(terrain::cover_colour(collectors_rules, 150, day, 0, 0.0F) == Rgb{75.0F, 150.0F, 37.0F});
        CHECK(terrain::cover_colour(collectors_rules, 150, day, 102, 0.0F) == Rgb{105.0F, 150.0F, 82.0F});
        CHECK(terrain::cover_colour(collectors_rules, 150, day, 255, 12.0F) == Rgb{150.0F, 150.0F, 150.0F});
    }
}

TEST_CASE("the Steam release tints the ground a pale blue where a light source reaches it, the most at midnight") {
    const Rgb own{200.0F, 100.0F, 50.5F};
    const Rgb day{128.0F, 255.0F, 64.0F};

    CHECK(terrain::ground_colour(steam_rules, own, day, 0, 0.0F) == Rgb{100.0F, 100.0F, 12.0F});
    CHECK(terrain::ground_colour(steam_rules, own, day, 255, 0.0F) == Rgb{81.0F, 91.0F, 191.0F});
    CHECK(terrain::ground_colour(steam_rules, own, day, 255, 24.0F) == Rgb{81.0F, 91.0F, 191.0F});

    SUBCASE("half as much at noon, and three quarters at six") {
        CHECK(terrain::ground_colour(steam_rules, own, day, 255, 12.0F) == Rgb{90.0F, 95.0F, 101.0F});
        CHECK(terrain::ground_colour(steam_rules, own, day, 255, 6.0F) == Rgb{85.0F, 93.0F, 146.0F});
        CHECK(terrain::ground_colour(steam_rules, own, day, 255, 18.0F) == Rgb{85.0F, 93.0F, 146.0F});
    }
    SUBCASE("its cover likewise") {
        CHECK(terrain::cover_colour(steam_rules, 150, day, 0, 0.0F) == Rgb{75.0F, 150.0F, 37.0F});
        CHECK(terrain::cover_colour(steam_rules, 150, day, 102, 0.0F) == Rgb{77.0F, 126.0F, 99.0F});
    }
}

TEST_CASE("an hour has nothing of the day at midnight and half of it at noon") {
    CHECK(terrain::share_of_the_day(0.0F) == 0.0F);
    CHECK(terrain::share_of_the_day(6.0F) == 0.25F);
    CHECK(terrain::share_of_the_day(12.0F) == 0.5F);
    CHECK(terrain::share_of_the_day(18.0F) == 0.25F);
    CHECK(terrain::share_of_the_day(24.0F) == 0.0F);
    CHECK(terrain::share_of_the_day(-3.0F) == 0.0F);
    CHECK(terrain::share_of_the_day(30.0F) == 0.0F);
}

TEST_CASE("the party's light on the ground of the overworld is ahead of the member and over the ground") {
    const formats::Vec3 feet{1000.0F, 200.0F, 3000.0F};
    const auto light = terrain::collectors_party_light.on_ground(feet, 0.0F, 3.0F);
    CHECK(light == GroundLight{{1000.0F, 1224.0F, 4280.0F}, 10432.0F, {255.0F, 224.0F, 180.0F}});

    SUBCASE("along the member's heading") {
        const auto east = terrain::collectors_party_light.on_ground(feet, std::numbers::pi_v<float> / 2.0F, 3.0F);
        CHECK(east.position.x == doctest::Approx(2280.0F));
        CHECK(east.position.y == 1224.0F);
        CHECK(east.position.z == doctest::Approx(3000.0F).epsilon(0.0001));
    }
    SUBCASE("the Steam release's is wider, and its colour goes by the hour") {
        const auto midnight = terrain::steam_party_light.on_ground(feet, 0.0F, 0.0F);
        CHECK(midnight.position == light.position);
        CHECK(midnight.radius == 12288.0F);
        CHECK(midnight.colour == Rgb{81.0F, 91.8F, 191.25F});
        const auto noon = terrain::steam_party_light.on_ground(feet, 0.0F, 12.0F);
        CHECK(noon.colour == Rgb{168.0F, 157.9F, 207.625F});
    }
}

TEST_CASE("the party's light on the objects of the overworld is over the member's head, a step to the side of the "
          "camera") {
    const formats::Vec3 feet{1000.0F, 200.0F, 3000.0F};
    const float step_x = 512.0F * std::sin(std::numbers::pi_v<float> / 8.0F);
    const float step_z = 512.0F * std::cos(std::numbers::pi_v<float> / 8.0F);

    const auto light = terrain::collectors_party_light.on_objects(feet, {1000.0F, 5000.0F, 3800.0F}, 3.0F);
    CHECK(light.position.x == doctest::Approx(1000.0F + step_x));
    CHECK(light.position.y == 1966.0F);
    CHECK(light.position.z == doctest::Approx(3000.0F + step_z));
    CHECK(light.range == 10432.0F);
    CHECK(light.special);
    check_colour(light.colour, {1.0F, 224.0F / 255.0F, 180.0F / 255.0F});

    SUBCASE("clockwise of the direction to the camera, seen from above") {
        const auto from_the_east = terrain::collectors_party_light.on_objects(feet, {9000.0F, 0.0F, 3000.0F}, 3.0F);
        CHECK(from_the_east.position.x == doctest::Approx(1000.0F + step_z));
        CHECK(from_the_east.position.z == doctest::Approx(3000.0F - step_x));
    }
    SUBCASE("a camera straight overhead counts as one to the north") {
        const auto overhead = terrain::collectors_party_light.on_objects(feet, {1000.0F, 9000.0F, 3000.0F}, 3.0F);
        CHECK(overhead.position == light.position);
    }
    SUBCASE("the Steam release's reaches less far, and the objects take half of its colour at the hour") {
        const auto midnight = terrain::steam_party_light.on_objects(feet, {1000.0F, 5000.0F, 3800.0F}, 0.0F);
        CHECK(midnight.position == light.position);
        CHECK(midnight.range == 9216.0F);
        CHECK(midnight.special);
        check_colour(midnight.colour, {40.0F / 255.0F, 45.0F / 255.0F, 95.0F / 255.0F});
        const auto noon = terrain::steam_party_light.on_objects(feet, {1000.0F, 5000.0F, 3800.0F}, 12.0F);
        check_colour(noon.colour, {84.0F / 255.0F, 78.0F / 255.0F, 103.0F / 255.0F});
    }
}

TEST_CASE("an object of the overworld takes every light that reaches it besides the sun") {
    const ObjectLight strong{{100.0F, 0.0F, 0.0F}, 400.0F, {1.0F, 0.5F, 0.25F}};
    const ObjectLight middling{{0.0F, 300.0F, 0.0F}, 400.0F, {1.0F, 1.0F, 1.0F}};
    const ObjectLight weak{{0.0F, 0.0F, 50.0F}, 100.0F, {0.2F, 0.2F, 0.2F}};

    const std::vector<ObjectLight> lights{weak, middling, strong};
    const auto beside = terrain::lights_beside_the_sun(lights, {}, 0.0F, usual);
    REQUIRE(beside.lights.size() == 3);
    CHECK(beside.lights[0].source == 0);
    CHECK(beside.lights[0].range == 100.0F);
    check_colour(beside.lights[0].colour, {0.266F, 0.266F, 0.266F});
    CHECK(beside.lights[1].source == 1);
    check_colour(beside.lights[1].colour, {1.33F, 1.33F, 1.33F});
    CHECK(beside.lights[2].source == 2);
    CHECK(beside.lights[2].range == 400.0F);
    check_colour(beside.lights[2].colour, {1.33F, 0.665F, 0.3325F});
    CHECK_FALSE(beside.special_main);
    CHECK(beside.ambient == level::Colour{});
    CHECK(beside.specular == level::Colour{});

    SUBCASE("a special light is the main light") {
        const ObjectLight special{{0.0F, 0.0F, -200.0F}, 1000.0F, {1.0F, 0.8F, 0.6F}, true};
        const std::vector<ObjectLight> with_it{weak, special, middling, strong};
        const auto lit = terrain::lights_beside_the_sun(with_it, {}, 0.0F, usual);
        REQUIRE(lit.lights.size() == 4);
        CHECK(lit.special_main);
        CHECK(lit.lights[0].source == 1);
        CHECK(lit.lights[0].range == 1000.0F);
        check_colour(lit.lights[0].colour, {1.33F, 1.064F, 0.798F});
        CHECK(lit.lights[1].source == 0);
        CHECK(lit.lights[2].source == 2);
        CHECK(lit.lights[3].source == 3);
        // Four fifths of the special light reach the centre. Its ambient light is a third of that, times the ambient
        // factor, times 0.7.
        check_colour(lit.ambient, {0.8F * 0.1155F, 0.64F * 0.1155F, 0.48F * 0.1155F});
        check_colour(lit.specular, {0.4F, 0.32F, 0.24F});

        // The member that the player controls takes 0.7 of the light itself, and its ambient light without the 0.7.
        const auto leading = terrain::lights_beside_the_sun(with_it, {}, 0.0F, usual, true);
        REQUIRE(leading.lights.size() == 4);
        CHECK(leading.lights[0].source == 1);
        check_colour(leading.lights[0].colour, {0.931F, 0.7448F, 0.5586F});
        CHECK(leading.lights[1] == lit.lights[1]);
        check_colour(leading.ambient, {0.8F * 0.165F, 0.64F * 0.165F, 0.48F * 0.165F});
        CHECK(leading.specular == lit.specular);
        // Without a special light it is lit as any object.
        CHECK(terrain::lights_beside_the_sun(lights, {}, 0.0F, usual, true) == beside);
    }
    SUBCASE("however dim the special light is at the centre") {
        const ObjectLight far_special{{0.0F, 0.0F, -990.0F}, 1000.0F, {1.0F, 1.0F, 1.0F}, true};
        const std::vector<ObjectLight> with_it{strong, middling, far_special};
        const auto lit = terrain::lights_beside_the_sun(with_it, {}, 0.0F, usual);
        REQUIRE(lit.lights.size() == 3);
        CHECK(lit.special_main);
        CHECK(lit.lights[0].source == 2);
        CHECK(lit.lights[1].source == 0);
        check_colour(lit.specular, {0.005F, 0.005F, 0.005F});
    }
    SUBCASE("of two special lights the more intense is the main light") {
        const ObjectLight near_special{{0.0F, 0.0F, -200.0F}, 1000.0F, {1.0F, 1.0F, 1.0F}, true};
        const ObjectLight far_special{{0.0F, 0.0F, -800.0F}, 1000.0F, {1.0F, 1.0F, 1.0F}, true};
        const std::vector<ObjectLight> with_them{far_special, near_special};
        const auto lit = terrain::lights_beside_the_sun(with_them, {}, 0.0F, usual);
        REQUIRE(lit.lights.size() == 2);
        CHECK(lit.special_main);
        CHECK(lit.lights[0].source == 1);
        CHECK(lit.lights[1].source == 0);
        check_colour(lit.specular, {0.4F, 0.4F, 0.4F});
        const std::vector<ObjectLight> other_way_round{near_special, far_special};
        CHECK(terrain::lights_beside_the_sun(other_way_round, {}, 0.0F, usual).lights[0].source == 0);
    }
    SUBCASE("a special light that reaches only the bounding sphere is the main light, without a highlight") {
        const ObjectLight at_the_edge{{0.0F, 0.0F, -1050.0F}, 1000.0F, {1.0F, 1.0F, 1.0F}, true};
        const std::vector<ObjectLight> with_it{strong, at_the_edge};
        const auto lit = terrain::lights_beside_the_sun(with_it, {}, 100.0F, usual);
        CHECK(lit.special_main);
        CHECK(lit.lights[0].source == 1);
        CHECK(lit.specular == level::Colour{});
    }
    SUBCASE("a light reaches an object whose bounding sphere it reaches") {
        const std::vector<ObjectLight> one{{{500.0F, 0.0F, 0.0F}, 400.0F, {1.0F, 1.0F, 1.0F}}};
        CHECK(terrain::lights_beside_the_sun(one, {}, 0.0F, usual).lights.empty());
        CHECK(terrain::lights_beside_the_sun(one, {}, 100.0F, usual).lights.empty());
        const auto reached = terrain::lights_beside_the_sun(one, {}, 150.0F, usual);
        REQUIRE(reached.lights.size() == 1);
        CHECK(reached.lights[0].range == 400.0F);
    }
    SUBCASE("a range below one world unit counts as one") {
        const std::vector<ObjectLight> tiny{{{0.0F, 0.0F, 0.25F}, 0.5F, {1.0F, 1.0F, 1.0F}}};
        const auto lit = terrain::lights_beside_the_sun(tiny, {}, 0.0F, usual);
        REQUIRE(lit.lights.size() == 1);
        CHECK(lit.lights[0].range == 1.0F);
    }
    SUBCASE("the centre is where the object is") {
        const auto moved = terrain::lights_beside_the_sun(lights, {0.0F, 300.0F, 0.0F}, 0.0F, usual);
        REQUIRE(moved.lights.size() == 2);
        CHECK(moved.lights[0].source == 1);
        CHECK(moved.lights[1].source == 2);
    }
    SUBCASE("the object's factors scale what it takes") {
        const ObjectLight special{{0.0F, 0.0F, -200.0F}, 1000.0F, {1.0F, 0.8F, 0.6F}, true};
        const std::vector<ObjectLight> with_it{special, strong};
        const auto lit = terrain::lights_beside_the_sun(with_it, {}, 0.0F, {2.0F, 0.0F, 1.0F});
        check_colour(lit.lights[0].colour, {2.0F, 1.6F, 1.2F});
        check_colour(lit.lights[1].colour, {2.0F, 1.0F, 0.5F});
        check_colour(lit.ambient, {0.8F * 0.231F, 0.64F * 0.231F, 0.48F * 0.231F});
        CHECK(lit.specular == level::Colour{});
    }
    SUBCASE("without lights there is nothing beside the sun") {
        CHECK(terrain::lights_beside_the_sun({}, {}, 100.0F, usual) == terrain::BesideTheSun{});
    }
}
