#include "engine/level/fog.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using formats::Vec3;
using level::MovingLight;
using level::PlayerLight;
using level::PointLight;

namespace {

constexpr float far_away = 100000.0F;

// Solid wherever z is 200 or more, empty before it.
LevelBsp level_with_rock_ahead() {
    LevelBsp bsp;
    bsp.planes = {{{0, 0, 1}, 200.0F, 2}};
    bsp.leaves.resize(2);
    bsp.leaves[0].contents = LevelBsp::ClipNode::solid;
    bsp.leaves[1].contents = LevelBsp::ClipNode::empty;
    bsp.nodes.resize(1);
    bsp.nodes[0].plane = 0;
    bsp.nodes[0].children = {-1, -2};
    LevelBsp::Model world;
    world.mins = {-far_away, -far_away, -far_away};
    world.maxs = {far_away, far_away, far_away};
    world.head_nodes[0] = 0;
    bsp.models.push_back(world);
    return bsp;
}

// A wall that faces along z, whose lightmap runs along x and y.
const LevelBsp::Plane wall{{0, 0, 1}, 0.0F, 2};
constexpr formats::LightmapAxes along_x_and_y{0, 1};
constexpr level::Colour warm{1.0F, 0.5F, 0.25F};

level::Colour times(const level::Colour& colour, float share) {
    return {colour[0] * share, colour[1] * share, colour[2] * share};
}

void check_colour(const level::Colour& found, const level::Colour& expected) {
    for (std::size_t part = 0; part < 3; ++part) {
        CHECK(found[part] == doctest::Approx(expected[part]).epsilon(0.0001));
    }
}

void check_position(const Vec3& found, const Vec3& expected) {
    CHECK(found.x == doctest::Approx(expected.x).epsilon(0.0001));
    CHECK(found.y == doctest::Approx(expected.y).epsilon(0.0001));
    CHECK(found.z == doctest::Approx(expected.z).epsilon(0.0001));
}

constexpr data::LightFactors usual{1.33F, 0.5F, 0.5F};

} // namespace

TEST_CASE("a moving light on a wall falls off linearly from its foot, by the game's metric along the lightmap's axes") {
    const MovingLight on_the_wall{{0, 0, 0}, 100.0F, 0.0F, warm};

    check_colour(on_the_wall.on(wall, along_x_and_y, {0, 0, 0}), warm);
    check_colour(on_the_wall.on(wall, along_x_and_y, {50, 0, 0}), times(warm, 0.5F));
    check_colour(on_the_wall.on(wall, along_x_and_y, {0, -25, 0}), times(warm, 0.75F));
    // The longer of the two steps and half the shorter.
    check_colour(on_the_wall.on(wall, along_x_and_y, {40, 20, 0}), times(warm, 0.5F));
    check_colour(on_the_wall.on(wall, along_x_and_y, {-20, 40, 0}), times(warm, 0.5F));
    CHECK(on_the_wall.on(wall, along_x_and_y, {100, 0, 0}) == level::Colour{});
    CHECK(on_the_wall.on(wall, along_x_and_y, {80, 40, 0}) == level::Colour{});

    SUBCASE("the axes are those of the wall's lightmap, whichever way the wall faces") {
        const LevelBsp::Plane floor{{0, 1, 0}, 0.0F, 1};
        check_colour(on_the_wall.on(floor, {0, 2}, {40, 0, 20}), times(warm, 0.5F));
        check_colour(on_the_wall.on(floor, {0, 2}, {0, 0, -90}), times(warm, 0.1F));
    }
    SUBCASE("a light off the wall has a shorter range on it, from either side") {
        for (const float z : {30.0F, -30.0F}) {
            const MovingLight away{{0, 0, z}, 100.0F, 0.0F, warm};
            check_colour(away.on(wall, along_x_and_y, {0, 0, 0}), times(warm, 0.7F));
            check_colour(away.on(wall, along_x_and_y, {35, 0, 0}), times(warm, 0.35F));
            CHECK(away.on(wall, along_x_and_y, {70, 0, 0}) == level::Colour{});
        }
    }
    SUBCASE("the extra gives back some of that, and no more than the light's radius") {
        const MovingLight a_little{{0, 0, 30}, 100.0F, 20.0F, warm};
        check_colour(a_little.on(wall, along_x_and_y, {0, 0, 0}), times(warm, 0.9F));
        check_colour(MovingLight{{0, 0, 30}, 100.0F, 50.0F, warm}.on(wall, along_x_and_y, {0, 0, 0}), warm);
        const MovingLight widened{{0, 0, 0}, 100.0F, 50.0F, warm};
        check_colour(widened.on(wall, along_x_and_y, {50, 0, 0}), times(warm, 0.5F));
    }
    SUBCASE("a wall that the light reaches by less than one unit takes nothing") {
        CHECK(MovingLight{{0, 0, 99.5F}, 100.0F, 0.0F, warm}.on(wall, along_x_and_y, {0, 0, 0}) == level::Colour{});
        CHECK(MovingLight{{0, 0, 300}, 100.0F, 32.0F, warm}.on(wall, along_x_and_y, {0, 0, 0}) == level::Colour{});
        const MovingLight just_within{{0, 0, 98}, 100.0F, 0.0F, warm};
        check_colour(just_within.on(wall, along_x_and_y, {0, 0, 0}), times(warm, 0.02F));
    }
    SUBCASE("a radius below one counts as one") {
        check_colour(MovingLight{{0, 0, 0}, 0.0F, 0.0F, warm}.on(wall, along_x_and_y, {0.5F, 0, 0}), times(warm, 0.5F));
    }
}

TEST_CASE("the player's light on the walls is in front of the player, no farther than the level lets it") {
    const LevelBsp open;
    const PlayerLight players{warm};
    const float quarter_turn = std::numbers::pi_v<float> / 2.0F;

    const auto ahead = players.on_walls(open, {10, 20, 30}, 0.0F, 0);
    check_position(ahead.position, {10, 84, 110});
    CHECK(ahead.radius == 384.0F);
    CHECK(ahead.extra == 32.0F);
    CHECK(ahead.colour == warm);
    check_position(players.on_walls(open, {10, 20, 30}, quarter_turn, 0).position, {90, 84, 30});
    check_position(players.on_walls(open, {10, 20, 30}, -quarter_turn, 0).position, {-70, 84, 30});

    SUBCASE("it flickers by one of eight intensities") {
        CHECK(players.on_walls(open, {}, 0.0F, 7).extra == 39.0F);
        CHECK(players.on_walls(open, {}, 0.0F, 8).extra == 32.0F);
        CHECK(PlayerLight::flickers == 8);
    }
    SUBCASE("a solid stops it") {
        const auto bsp = level_with_rock_ahead();
        check_position(players.on_walls(bsp, {0, 0, 100}, 0.0F, 0).position, {0, 64, 180});
        check_position(players.on_walls(bsp, {0, 0, 150}, 0.0F, 0).position, {0, 64, 200});
        check_position(players.on_walls(bsp, {0, 0, 150}, quarter_turn, 0).position, {80, 64, 150});
    }
    SUBCASE("the releases differ in its colour") {
        CHECK(level::collectors_player_light.colour == level::Colour{1.0F, 224.0F / 255.0F, 180.0F / 255.0F});
        CHECK(level::steam_player_light.colour == level::Colour{1.0F, 224.0F / 255.0F, 224.0F / 255.0F});
    }
}

TEST_CASE("the player's light on objects is special, above the player's head and beside the direction to the camera") {
    const LevelBsp open;
    const PlayerLight players{warm};
    const float head = 1766.0F / 16.0F;
    const float turn = std::numbers::pi_v<float> / 8.0F;

    const auto seen_from_ahead = players.on_objects(open, {0, 0, 0}, {0, 300, 500});
    check_position(seen_from_ahead.position, {32.0F * std::sin(turn), head, 32.0F * std::cos(turn)});
    CHECK(seen_from_ahead.range == 384.0F);
    CHECK(seen_from_ahead.colour == warm);
    CHECK(seen_from_ahead.special);
    CHECK_FALSE(seen_from_ahead.occluded_by_walls);

    const auto seen_from_the_side = players.on_objects(open, {10, 20, 30}, {500, 0, 30});
    check_position(seen_from_the_side.position, {10 + 32.0F * std::cos(turn), 20 + head, 30 - 32.0F * std::sin(turn)});

    SUBCASE("a camera straight above counts as one along z") {
        check_position(players.on_objects(open, {0, 0, 0}, {0, 144, 0}).position, seen_from_ahead.position);
    }
    SUBCASE("a solid stops it") {
        const auto bsp = level_with_rock_ahead();
        check_position(players.on_objects(bsp, {0, 0, 190}, {0, 0, 500}).position, {10.0F * std::tan(turn), head, 200});
    }
}

TEST_CASE("trace gives how far a straight segment gets through a level") {
    const auto bsp = level_with_rock_ahead();

    check_position(level::trace(bsp, {0, 0, 0}, {0, 0, 150}), {0, 0, 150});
    check_position(level::trace(bsp, {0, 0, 0}, {0, 0, 400}), {0, 0, 200});
    check_position(level::trace(bsp, {0, 0, 100}, {300, 30, 400}), {100, 10, 200});
    check_position(level::trace(LevelBsp{}, {0, 0, 0}, {0, 0, 400}), {0, 0, 400});

    SUBCASE("a segment that starts in a solid gets nowhere") {
        check_position(level::trace(bsp, {5, 6, 300}, {0, 0, 0}), {5, 6, 300});
    }
    SUBCASE("a model that has moved stops it at the model's placement") {
        std::vector<level::ModelPlacement> placements(1);
        placements[0].translation = {0, 0, -50};
        check_position(level::trace(bsp, {0, 0, 0}, {0, 0, 400}, placements), {0, 0, 150});
    }
}

TEST_CASE("lighting_of has a special light as the main light, before those that are more intense") {
    const LevelBsp open;
    std::vector<PointLight> lights{
        {{100, 0, 0}, 200.0F, {1.0F, 1.0F, 1.0F}},
        {{0, 50, 0}, 200.0F, {0.5F, 0.5F, 0.5F}},
        {{0, 0, -10}, 400.0F, {1.0F, 0.0F, 0.0F}},
        {{0, 0, 300}, 400.0F, warm, false, true},
    };

    const auto lighting = level::lighting_of(lights, open, {0, 0, 0}, 0.0F, usual);
    REQUIRE(lighting.lights.size() == 4);
    CHECK(lighting.lights[0].source == 3);
    CHECK(lighting.lights[0].range == 400.0F);
    check_colour(lighting.lights[0].colour, times(warm, 1.33F));
    CHECK(lighting.lights[1].source == 2);
    CHECK(lighting.lights[2].source == 0);
    CHECK(lighting.lights[3].source == 1);
    // A quarter of the special light is left at the centre. It gives 0.7 times the ambient light that another main
    // light would, added to the per-channel maximum of the others. The highlight is that quarter times the second
    // factor.
    const float share = 0.33F * 0.5F;
    const float lesser = share * 0.7F;
    check_colour(lighting.ambient, {0.25F * lesser + 0.975F * share, 0.125F * lesser + 0.5F * share, 0.0625F * lesser + 0.5F * share});
    check_colour(lighting.specular, times(warm, 0.25F * 0.5F));

    SUBCASE("without a special light there is no specular highlight") {
        lights.pop_back();
        const auto plain = level::lighting_of(lights, open, {0, 0, 0}, 0.0F, usual);
        CHECK(plain.lights.size() == 3);
        check_colour(plain.ambient, {0.975F * share, 0.5F * share, 0.5F * share});
        CHECK(plain.specular == level::Colour{});
        // And the player character is lit as any object.
        const auto in_reach = level::lights_in_reach(lights, open, {0, 0, 0}, 0.0F, {});
        const auto leading = level::lighting_by(in_reach, lights, {0, 0, 0}, 0.0F, usual, true);
        CHECK(leading.lights[0].colour == plain.lights[0].colour);
        CHECK(leading.ambient == plain.ambient);
    }
    SUBCASE("the player character takes 0.7 of the special light, and its ambient light whole") {
        const auto in_reach = level::lights_in_reach(lights, open, {0, 0, 0}, 0.0F, {});
        const auto leading = level::lighting_by(in_reach, lights, {0, 0, 0}, 0.0F, usual, true);
        REQUIRE(leading.lights.size() == 4);
        CHECK(leading.lights[0].source == 3);
        check_colour(leading.lights[0].colour, times(warm, 1.33F * 0.7F));
        CHECK(leading.lights[1].colour == lighting.lights[1].colour);
        check_colour(leading.ambient,
                     {0.25F * share + 0.975F * share, 0.125F * share + 0.5F * share, 0.0625F * share + 0.5F * share});
        CHECK(leading.specular == lighting.specular);
    }
    SUBCASE("a special light alone gives its smaller share of ambient light") {
        const auto alone = level::lighting_of(std::span(lights).last(1), open, {0, 0, 0}, 0.0F, usual);
        REQUIRE(alone.lights.size() == 1);
        check_colour(alone.ambient, times(warm, 0.25F * share * 0.7F));
        check_colour(alone.specular, times(warm, 0.25F * 0.5F));
    }
    SUBCASE("a special light whose range does not reach the object is left out") {
        lights.back().position = {0, 0, 500};
        const auto out_of_reach = level::lighting_of(lights, open, {0, 0, 0}, 0.0F, usual);
        REQUIRE(out_of_reach.lights.size() == 3);
        CHECK(out_of_reach.lights[0].source == 2);
        CHECK(out_of_reach.specular == level::Colour{});
    }
    SUBCASE("one that reaches only the object's bounding sphere is the main light with no intensity left") {
        lights.back().position = {0, 0, 420};
        const auto at_the_edge = level::lighting_of(lights, open, {0, 0, 0}, 50.0F, usual);
        REQUIRE(at_the_edge.lights.size() == 4);
        CHECK(at_the_edge.lights[0].source == 3);
        check_colour(at_the_edge.ambient, {0.975F * share, 0.5F * share, 0.5F * share});
        CHECK(at_the_edge.specular == level::Colour{});
    }
    SUBCASE("of two special lights the more intense is the main one and the other is ranked with the rest") {
        lights.push_back({{0, 0, 100}, 400.0F, warm, false, true});
        const auto chosen = level::lighting_of(lights, open, {0, 0, 0}, 0.0F, usual);
        REQUIRE(chosen.lights.size() == 5);
        CHECK(chosen.lights[0].source == 4);
        CHECK(chosen.lights[1].source == 2);
        CHECK(chosen.lights[2].source == 0);
    }
}

TEST_CASE("fog leaves a point all of its colour up to the start and none from the end on") {
    using level::Fog;
    CHECK(Fog::factor(100.0F, 300.0F, 0.0F) == 1.0F);
    CHECK(Fog::factor(100.0F, 300.0F, 100.0F) == 1.0F);
    CHECK(Fog::factor(100.0F, 300.0F, 150.0F) == doctest::Approx(0.75F));
    CHECK(Fog::factor(100.0F, 300.0F, 250.0F) == doctest::Approx(0.25F));
    CHECK(Fog::factor(100.0F, 300.0F, 300.0F) == 0.0F);
    CHECK(Fog::factor(100.0F, 300.0F, 5000.0F) == 0.0F);

    SUBCASE("a fog that ends where it starts hides everything past that") {
        CHECK(Fog::factor(100.0F, 100.0F, 100.0F) == 1.0F);
        CHECK(Fog::factor(100.0F, 100.0F, 100.5F) == 0.0F);
    }
    SUBCASE("a fog that ends before it starts hides nothing") {
        CHECK(Fog::factor(100.0F, 50.0F, 75.0F) == 1.0F);
        CHECK(Fog::factor(100.0F, 50.0F, 5000.0F) == 1.0F);
    }
}

TEST_CASE("under water a level's fog starts at the camera, and a third of it is off the walls") {
    data::SegmentSettings closed;
    closed.view_distance = 65536.0F;
    closed.fog_colour = 2;
    closed.fog_start = 4096.0F;
    closed.fog_end = 6552.0F;
    closed.device_fog_start = 40960.0F;
    closed.device_fog_end = 82178.0F;
    const level::Colour murk{8.0F / 255.0F, 24.0F / 255.0F, 28.0F / 255.0F};

    const auto steam = level::fog_under_water(closed, murk, level::WallFogEnd::AsSet);
    CHECK(steam.colour == murk);
    CHECK(steam.wall_start == 0.0F);
    CHECK(steam.wall_end == 400.0F);
    CHECK(steam.start == -1600.0F);
    CHECK(steam.end == 1600.0F);
    CHECK(steam.wall_opacity == doctest::Approx(170.0F / 255.0F));
    CHECK(steam.on_wall(1.0F) == 1.0F);
    CHECK(steam.on_wall(0.5F) == doctest::Approx(2.0F / 3.0F));
    CHECK(steam.on_wall(0.0F) == doctest::Approx(1.0F / 3.0F));
    CHECK(level::Fog::factor(steam.start, steam.end, 0.0F) == doctest::Approx(0.5F));

    const auto collectors = level::fog_under_water(closed, murk, level::WallFogEnd::ByViewDistance);
    CHECK(collectors.wall_end == doctest::Approx(400.0F * 65536.0F / 71680.0F));
    CHECK(collectors.end == steam.end);

    CHECK(level::fog_of(closed, murk, level::WallFogEnd::AsSet).wall_opacity == 1.0F);
}

TEST_CASE("fog_of converts the settings of a segment to level units, the walls' by ten world units for each") {
    data::SegmentSettings closed;
    closed.view_distance = 65536.0F;
    closed.fog_colour = 2;
    closed.fog_start = 4096.0F;
    closed.fog_end = 6552.0F;
    closed.device_fog_start = 40960.0F;
    closed.device_fog_end = 82178.0F;
    const level::Colour dusk{0.1F, 0.2F, 0.3F};

    const auto steam = level::fog_of(closed, dusk, level::WallFogEnd::AsSet);
    CHECK(steam.colour == dusk);
    CHECK(steam.wall_start == 2560.0F);
    CHECK(steam.wall_end == 4095.0F);
    CHECK(steam.start == 2560.0F);
    CHECK(steam.end == doctest::Approx(5136.125F));

    SUBCASE("the Collector's Edition ends the walls' fog nearer by the view distance over 71680") {
        const auto collectors = level::fog_of(closed, dusk, level::WallFogEnd::ByViewDistance);
        CHECK(collectors.wall_start == 2560.0F);
        CHECK(collectors.wall_end == doctest::Approx(4095.0F * 65536.0F / 71680.0F));
        CHECK(collectors.start == steam.start);
        CHECK(collectors.end == steam.end);

        closed.view_distance = 71680.0F;
        CHECK(level::fog_of(closed, dusk, level::WallFogEnd::ByViewDistance).wall_end == doctest::Approx(4095.0F));
    }
}
