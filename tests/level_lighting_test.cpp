#include "engine/level/lighting.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using level::lighting_of;
using level::PointLight;
using level::has_line_of_sight;

namespace {

constexpr float far_away = 100000.0F;

std::int32_t leaf(std::int32_t number) {
    return -(number + 1);
}

// A solid slab from x = -10 to x = 0, as high and as long as the level, with empty space on both
// sides.
LevelBsp level_with_a_wall() {
    LevelBsp bsp;
    bsp.planes = {{{1, 0, 0}, 0.0F, 0}, {{1, 0, 0}, -10.0F, 0}};
    bsp.leaves.resize(3);
    bsp.leaves[0].contents = LevelBsp::ClipNode::solid;
    bsp.leaves[1].contents = LevelBsp::ClipNode::empty;
    bsp.leaves[2].contents = LevelBsp::ClipNode::empty;
    bsp.nodes.resize(2);
    bsp.nodes[0].plane = 0;
    bsp.nodes[0].children = {leaf(1), 1};
    bsp.nodes[1].plane = 1;
    bsp.nodes[1].children = {leaf(0), leaf(2)};
    LevelBsp::Model world;
    world.mins = {-far_away, -far_away, -far_away};
    world.maxs = {far_away, far_away, far_away};
    world.head_nodes[0] = 0;
    bsp.models.push_back(world);
    return bsp;
}

level::Colour grey(float brightness) {
    return {brightness, brightness, brightness};
}

constexpr data::LightFactors usual{1.33F, 0.5F, 0.5F};

} // namespace

TEST_CASE("point_lights gives a level's lights their range in level units and their colours from 0 to 1") {
    formats::LevelLights file;
    file.lights.push_back({{10, 20, 30}, 250.0F, {255, 51, 0}, 100, 7, 0});
    file.lights.push_back({{-1, -2, -3}, 0.0F, {255, 255, 255}, 0, 8, 0});

    const auto lights = level::point_lights(file);
    REQUIRE(lights.size() == 2);
    CHECK(lights[0].position == formats::Vec3{10, 20, 30});
    // 20 world units for each unit of radius, 16 world units to the level unit.
    CHECK(lights[0].range == 312.5F);
    CHECK(lights[0].colour[0] == 1.0F);
    CHECK(lights[0].colour[1] == doctest::Approx(0.2F));
    CHECK(lights[0].colour[2] == 0.0F);
    CHECK(lights[1].range == 0.0F);
}

TEST_CASE("sees traces a segment through the level's BSP tree and stops at a solid leaf") {
    const auto bsp = level_with_a_wall();

    SUBCASE("two points on one side of a wall see each other, two on either side do not") {
        CHECK(has_line_of_sight(bsp, {5, 0, 0}, {50, 3, 9}));
        CHECK(has_line_of_sight(bsp, {-20, 0, 0}, {-30, 40, -7}));
        CHECK_FALSE(has_line_of_sight(bsp, {5, 0, 0}, {-20, 0, 0}));
        CHECK_FALSE(has_line_of_sight(bsp, {-20, 0, 0}, {5, 0, 0}));
        CHECK_FALSE(has_line_of_sight(bsp, {5, 100, -100}, {-11, -100, 100}));
    }
    SUBCASE("a point inside a solid leaf sees nothing") {
        CHECK_FALSE(has_line_of_sight(bsp, {-5, 0, 0}, {5, 0, 0}));
        CHECK_FALSE(has_line_of_sight(bsp, {-5, 0, 0}, {-5, 9, 0}));
    }
    SUBCASE("a point on a plane counts for the side the other point is on") {
        CHECK(has_line_of_sight(bsp, {0, 0, 0}, {5, 0, 0}));
        CHECK_FALSE(has_line_of_sight(bsp, {0, 0, 0}, {-5, 0, 0}));
    }
    SUBCASE("a segment that lies in a plane is traced on the plane's front side") {
        CHECK(has_line_of_sight(bsp, {0.0005F, 0, 0}, {-0.0005F, 100, 0}));
        CHECK_FALSE(has_line_of_sight(bsp, {-0.002F, 0, 0}, {-0.002F, 100, 0}));
    }
    SUBCASE("a level without models occludes nothing") {
        CHECK(has_line_of_sight(LevelBsp{}, {5, 0, 0}, {-20, 0, 0}));
    }
}

TEST_CASE("sees tests every model whose bounding box the segment comes near, each relative to the model's position") {
    auto bsp = level_with_a_wall();
    // A door at x = 200: solid behind the plane through its own origin, 20 wide and high.
    bsp.planes.push_back({{1, 0, 0}, 0.0F, 0});
    bsp.nodes.push_back({});
    bsp.nodes[2].plane = 2;
    bsp.nodes[2].children = {leaf(1), leaf(0)};
    LevelBsp::Model door;
    door.mins = {-10, -10, -10};
    door.maxs = {10, 10, 10};
    door.origin = {200, 0, 0};
    door.head_nodes[0] = 2;
    door.kind = LevelBsp::Model::SlidingDoor;
    bsp.models.push_back(door);

    CHECK(has_line_of_sight(bsp, {205, 0, 0}, {209, 0, 0}));
    CHECK_FALSE(has_line_of_sight(bsp, {205, 0, 0}, {195, 0, 0}));
    // The door's tree is tested up to 8 units outside its bounding box and no farther.
    CHECK_FALSE(has_line_of_sight(bsp, {195, 17, 0}, {185, 17, 0}));
    CHECK(has_line_of_sight(bsp, {195, 19, 0}, {185, 19, 0}));
    CHECK(has_line_of_sight(bsp, {150, 0, 0}, {181, 0, 0}));
    CHECK_FALSE(has_line_of_sight(bsp, {150, 0, 0}, {183, 0, 0}));
}

// The level with the wall and a door in the open: a slab from x = 100 to x = 110, 100 high and
// from z = 0 to z = 60.
LevelBsp level_with_a_door() {
    auto bsp = level_with_a_wall();
    bsp.planes.push_back({{1, 0, 0}, 110.0F, 0});
    bsp.planes.push_back({{1, 0, 0}, 100.0F, 0});
    bsp.nodes.resize(4);
    bsp.nodes[2].plane = 2;
    bsp.nodes[2].children = {leaf(1), 3};
    bsp.nodes[3].plane = 3;
    bsp.nodes[3].children = {leaf(0), leaf(2)};
    LevelBsp::Model door;
    door.mins = {100, -50, 0};
    door.maxs = {110, 50, 60};
    door.head_nodes[0] = 2;
    door.kind = LevelBsp::Model::RotatingDoor;
    bsp.models.push_back(door);
    return bsp;
}

TEST_CASE("a nearby trace stops where a trace does, wherever the lines go and the doors stand") {
    const auto bsp = level_with_a_door();
    const level::Door sliding{1, 0, level::Door::Kind::Sliding, 2, 2000.0F, {}};
    const level::Door rotating{1, 0, level::Door::Kind::Rotating, 1, 256.0F, {100, 0, 0}};
    const auto shut = std::vector<level::ModelPlacement>{};
    const auto far_off = level::placements(bsp, std::span(&sliding, 1), std::vector<float>{2000.0F});
    const auto ajar = level::placements(bsp, std::span(&rotating, 1), std::vector<float>{100.0F});
    const auto open = level::placements(bsp, std::span(&rotating, 1), std::vector<float>{256.0F});
    for (const auto& placements : {shut, far_off, ajar, open}) {
        level::NearbyTrace nearby(bsp, placements);
        int stopped = 0;
        // Past the door and back, once by the door's first place and once 2,000 units along.
        for (const float z : {30.0F, 2030.0F, 30.0F}) {
            for (float x = -400.0F; x < 1200.0F; x += 7.0F) {
                for (const formats::Vec3 offset : {formats::Vec3{9, 1, 2}, {-9, 0, 3}, {0, 5, -60}}) {
                    const formats::Vec3 from{x, 0, z};
                    const auto end = nearby(from, from + offset);
                    REQUIRE(end == level::trace(bsp, from, from + offset, placements));
                    stopped += end == from + offset ? 0 : 1;
                }
            }
        }
        CHECK(stopped > 10);
        // From where a line has just been to far away, and to a door 200 units beside a line.
        for (const auto& [from, to] : {std::pair<formats::Vec3, formats::Vec3>{{500, 0, 30}, {495, 0, 30}},
                                       {{490, 0, 30}, {-50, 0, 30}},
                                       {{130, 0, 800}, {130, 0, 790}},
                                       {{130, 0, 200}, {130, 0, 190}},
                                       {{130, 0, 20}, {130, 0, -20}}}) {
            CHECK(nearby(from, to) == level::trace(bsp, from, to, placements));
        }
    }
    // With two obstacles in the way, the nearer one stops the line: the door, not the wall.
    CHECK(level::NearbyTrace(bsp, shut)({150, 0, 30}, {-50, 0, 30}).x == doctest::Approx(110.0F));
    CHECK(level::NearbyTrace(bsp, open)({130, 0, 20}, {130, 0, -20}).z == doctest::Approx(0.0F));
}

TEST_CASE("sees tests a model that has moved at its current placement") {
    const auto bsp = level_with_a_door();
    const formats::Vec3 before{50, 0, 30};
    const formats::Vec3 behind{150, 0, 30};
    CHECK_FALSE(has_line_of_sight(bsp, before, behind));

    SUBCASE("a door that has slid aside occludes what is behind its new position") {
        const level::Door door{1, 0, level::Door::Kind::Sliding, 2, 200.0F, {}};
        const auto open = level::placements(bsp, std::span(&door, 1), std::vector<float>{200.0F});
        CHECK(has_line_of_sight(bsp, before, behind, open));
        CHECK_FALSE(has_line_of_sight(bsp, {50, 0, 230}, {150, 0, 230}, open));
        CHECK(has_line_of_sight(bsp, {50, 0, 230}, {150, 0, 230}));

        const auto ajar = level::placements(bsp, std::span(&door, 1), std::vector<float>{20.0F});
        CHECK_FALSE(has_line_of_sight(bsp, before, behind, ajar));
        CHECK(has_line_of_sight(bsp, {50, 0, -15}, {150, 0, -15}, ajar));
    }
    SUBCASE("a door that has rotated about its hinge lies along another line") {
        const level::Door door{1, 0, level::Door::Kind::Rotating, 1, 256.0F, {100, 0, 0}};
        const auto open = level::placements(bsp, std::span(&door, 1), std::vector<float>{256.0F});
        // The door now extends from x = 100 to x = 160, between z = -10 and z = 0.
        CHECK(has_line_of_sight(bsp, before, behind, open));
        CHECK_FALSE(has_line_of_sight(bsp, {130, 0, -30}, {130, 0, 30}, open));
        CHECK(has_line_of_sight(bsp, {130, 0, -30}, {130, 0, 30}));
        CHECK(has_line_of_sight(bsp, {130, 0, 5}, {130, 0, 30}, open));
    }
    SUBCASE("the level itself and a model without a placement stay as the file has them") {
        const std::vector<level::ModelPlacement> world_alone(1);
        CHECK_FALSE(has_line_of_sight(bsp, before, behind, world_alone));
        CHECK_FALSE(has_line_of_sight(bsp, {5, 0, 0}, {-20, 0, 0}, world_alone));
    }
}

TEST_CASE("lighting_of lets through an open door the light that the door occludes when shut") {
    const auto bsp = level_with_a_door();
    const std::vector<PointLight> lights{{{150, 0, 30}, 500.0F, grey(1.0F)}};
    const level::Door door{1, 0, level::Door::Kind::Sliding, 2, 200.0F, {}};
    const auto open = level::placements(bsp, std::span(&door, 1), std::vector<float>{200.0F});

    CHECK(lighting_of(lights, bsp, {50, 0, 30}, 30.0F, usual).lights.empty());
    CHECK(lighting_of(lights, bsp, {50, 0, 30}, 30.0F, usual, open).lights.size() == 1);
}

TEST_CASE("sees terminates on a file whose tree is malformed") {
    auto bsp = level_with_a_wall();
    SUBCASE("children and planes out of range") {
        bsp.nodes[0].children = {7, leaf(9)};
        CHECK(has_line_of_sight(bsp, {5, 0, 0}, {-20, 0, 0}));
        bsp.nodes[0].plane = 5;
        CHECK(has_line_of_sight(bsp, {5, 0, 0}, {-20, 0, 0}));
        bsp.models[0].head_nodes[0] = -40;
        CHECK(has_line_of_sight(bsp, {5, 0, 0}, {-20, 0, 0}));
    }
}

TEST_CASE("lighting_of takes every light in reach of an object, the most intense at its centre first") {
    const LevelBsp open;
    const std::vector<PointLight> lights{
        {{100, 0, 0}, 200.0F, grey(1.0F)},       // attenuated to half its intensity: 0.5 in each channel
        {{0, 50, 0}, 200.0F, grey(0.5F)},        // three quarters of half as much
        {{0, 0, -10}, 400.0F, {1.0F, 0.0F, 0.0F}}, // nearly all of one channel, which outweighs the first
    };

    const auto lighting = lighting_of(lights, open, {0, 0, 0}, 0.0F, usual);
    REQUIRE(lighting.lights.size() == 3);
    CHECK(lighting.lights[0].source == 2);
    CHECK(lighting.lights[0].range == 400.0F);
    CHECK(lighting.lights[0].colour[0] == doctest::Approx(1.33F));
    CHECK(lighting.lights[0].colour[1] == 0.0F);
    CHECK(lighting.lights[1].source == 0);
    CHECK(lighting.lights[1].range == 200.0F);
    CHECK(lighting.lights[1].colour == level::Colour{1.33F, 1.33F, 1.33F});
    CHECK(lighting.lights[2].source == 1);
    CHECK(lighting.lights[2].colour == level::Colour{0.665F, 0.665F, 0.665F});
    // In each channel: a third of the maximum that a single light leaves there, times the ambient factor of a half.
    CHECK(lighting.ambient[0] == doctest::Approx(0.975F * 0.33F * 0.5F));
    CHECK(lighting.ambient[1] == doctest::Approx(0.5F * 0.33F * 0.5F));
    CHECK(lighting.ambient[2] == doctest::Approx(0.5F * 0.33F * 0.5F));

    SUBCASE("an object takes of its lights what its factors say") {
        const auto dim = lighting_of(lights, open, {0, 0, 0}, 0.0F, {0.6F, 0.0F, 1.9F});
        CHECK(dim.lights[0].colour[0] == doctest::Approx(0.6F));
        CHECK(dim.lights[1].colour[2] == doctest::Approx(0.6F));
        CHECK(dim.ambient[0] == doctest::Approx(0.975F * 0.33F * 1.9F));
    }
    SUBCASE("of two lights of equal intensity the earlier comes first") {
        const std::vector<PointLight> twins{
            {{0, 0, 30}, 60.0F, grey(1.0F)}, {{0, 30, 0}, 60.0F, grey(1.0F)}, {{30, 0, 0}, 60.0F, grey(1.0F)}};
        const auto chosen = lighting_of(twins, open, {0, 0, 0}, 0.0F, usual);
        REQUIRE(chosen.lights.size() == 3);
        CHECK(chosen.lights[0].source == 0);
        CHECK(chosen.lights[1].source == 1);
        CHECK(chosen.lights[2].source == 2);
    }
    SUBCASE("nothing is lit where there are no lights") {
        CHECK(lighting_of({}, open, {0, 0, 0}, 50.0F, usual) == level::ObjectLighting{});
    }
}

TEST_CASE("lighting_of takes a light that reaches an object's bounding sphere, even one too far to light its centre") {
    const LevelBsp open;
    const std::vector<PointLight> lights{{{300, 0, 0}, 200.0F, grey(1.0F)}};

    CHECK(lighting_of(lights, open, {0, 0, 0}, 0.0F, usual).lights.empty());
    CHECK(lighting_of(lights, open, {0, 0, 0}, 99.0F, usual).lights.empty());
    // A sphere that only just touches the light's range is not lit.
    CHECK(lighting_of(lights, open, {0, 0, 0}, 100.0F, usual).lights.empty());

    const auto lighting = lighting_of(lights, open, {0, 0, 0}, 150.0F, usual);
    REQUIRE(lighting.lights.size() == 1);
    CHECK(lighting.lights[0] == level::ObjectLighting::Light{0, 200.0F, {1.33F, 1.33F, 1.33F}});
    CHECK(lighting.ambient == level::Colour{});

    SUBCASE("such a light comes after any that lights the centre") {
        const std::vector<PointLight> both{{{300, 0, 0}, 200.0F, grey(1.0F)}, {{0, 190, 0}, 200.0F, grey(0.1F)}};
        const auto chosen = lighting_of(both, open, {0, 0, 0}, 150.0F, usual);
        REQUIRE(chosen.lights.size() == 2);
        CHECK(chosen.lights[0].source == 1);
        CHECK(chosen.ambient[0] == doctest::Approx(0.05F * 0.1F * 0.33F * 0.5F));
    }
}

TEST_CASE("lighting_of sums a light with a range of less than a world unit as having a range of one") {
    const LevelBsp open;
    const std::vector<PointLight> lights{{{0, 0, 0}, 0.0F, grey(0.8F)}};

    CHECK(lighting_of(lights, open, {0, 0, 0}, 0.0F, usual).lights.empty());
    const auto lighting = lighting_of(lights, open, {0, 0, 0}, 1.0F, usual);
    REQUIRE(lighting.lights.size() == 1);
    CHECK(lighting.lights[0].range == 1.0F / 16.0F);
    CHECK(lighting.ambient[0] == doctest::Approx(0.8F * 0.33F * 0.5F));
}

TEST_CASE("lighting_of skips the lights with no line of sight to the centre of an object") {
    const auto bsp = level_with_a_wall();
    const std::vector<PointLight> lights{
        {{-30, 0, 0}, 500.0F, grey(1.0F)}, // behind the wall
        {{60, 0, 0}, 500.0F, grey(0.2F)},
        {{-5, 0, 0}, 500.0F, grey(1.0F)},  // in the wall
    };

    const auto lighting = lighting_of(lights, bsp, {20, 0, 0}, 30.0F, usual);
    REQUIRE(lighting.lights.size() == 1);
    CHECK(lighting.lights[0].source == 1);

    // An object whose centre is in a solid leaf has no light at all.
    CHECK(lighting_of(lights, bsp, {-5, 10, 0}, 30.0F, usual).lights.empty());
}

TEST_CASE("lighting_of takes a light that a prop carries through a wall") {
    const auto bsp = level_with_a_wall();
    const std::vector<PointLight> lights{
        {{-30, 0, 0}, 500.0F, grey(1.0F)},
        {{-40, 0, 0}, 500.0F, grey(1.0F), false},
        {{60, 0, 0}, 500.0F, grey(0.2F)},
    };

    const auto lighting = lighting_of(lights, bsp, {20, 0, 0}, 30.0F, usual);
    REQUIRE(lighting.lights.size() == 2);
    CHECK(lighting.lights[0].source == 1);
    CHECK(lighting.lights[1].source == 2);

    CHECK(lighting_of(lights, bsp, {-5, 10, 0}, 30.0F, usual).lights.size() == 1);
}

TEST_CASE("fade moves the share of a light that a wall cuts off or lets through within the time it takes") {
    const auto bsp = level_with_a_wall();
    const std::vector<PointLight> lights{
        {{-30, 0, 0}, 500.0F, grey(1.0F)}, // behind the wall
        {{60, 0, 0}, 500.0F, grey(0.2F)},
        {{9000, 0, 0}, 500.0F, grey(1.0F)}, // out of range
    };
    const formats::Vec3 centre{20, 0, 0};
    const auto now = level::lights_in_reach(lights, bsp, centre, 0.0F);
    CHECK(now == std::vector<level::InReach>{{0, 0.0F}, {1, 1.0F}});

    const std::vector<level::InReach> before{{0, 1.0F}, {1, 0.0F}};
    const auto after = [&](float seconds) {
        auto fading = now;
        level::fade(fading, before, seconds);
        return fading;
    };
    CHECK(after(0.0F) == before);
    CHECK(after(level::seconds_to_fade / 4)[0].share == doctest::Approx(0.75F));
    CHECK(after(level::seconds_to_fade / 4)[1].share == doctest::Approx(0.25F));
    CHECK(after(level::seconds_to_fade) == now);
    CHECK(after(10.0F) == now);

    SUBCASE("a light that has just come in range is at its share at once, and one that has left is gone") {
        auto fading = now;
        level::fade(fading, std::vector<level::InReach>{{2, 1.0F}}, 0.0F);
        CHECK(fading == now);
    }
    SUBCASE("an object takes of a light, and of its part in the ambient light, what its share says") {
        const auto lit = [&](std::vector<level::InReach> by) {
            return level::lighting_by(by, lights, centre, 0.0F, usual);
        };
        CHECK(lit(now) == lighting_of(lights, bsp, centre, 0.0F, usual));
        const auto half = lit({{0, 0.5F}, {1, 1.0F}});
        REQUIRE(half.lights.size() == 2);
        CHECK(half.lights[0].source == 0);
        CHECK(half.lights[0].range == 500.0F);
        CHECK(half.lights[0].colour[0] == doctest::Approx(1.33F / 2));
        CHECK(half.ambient[0] == doctest::Approx(0.5F * 0.9F * 0.33F * 0.5F));
        // Dimmer than the other by now.
        CHECK(lit({{0, 0.1F}, {1, 1.0F}}).lights[0].source == 1);
        // The object has moved out of its range since.
        CHECK(lit({{2, 1.0F}}).lights.empty());
    }
}

TEST_CASE("the light on an object changes smoothly as it moves among lights that no wall occludes") {
    const LevelBsp open;
    const std::vector<PointLight> lights{{{0, 0, 40}, 200.0F, {1.0F, 0.2F, 0.0F}},
                                         {{150, 0, 40}, 180.0F, {0.0F, 0.3F, 1.0F}},
                                         {{300, 0, 40}, 220.0F, {0.7F, 0.7F, 0.1F}},
                                         {{450, 0, 40}, 160.0F, {0.4F, 0.0F, 0.6F}}};
    // The sum of what reaches the centre, and the ambient light.
    const auto at = [&](float x) {
        const auto lighting = lighting_of(lights, open, {x, 0, 0}, 20.0F, usual);
        auto sum = lighting.ambient;
        for (const auto& light : lighting.lights) {
            const auto reached = level::light_at(lights[light.source].position, light.range, light.colour, {x, 0, 0},
                                                 20.0F, 1.0F);
            REQUIRE(reached);
            for (std::size_t channel = 0; channel < 3; ++channel) {
                sum[channel] += reached->colour[channel];
            }
        }
        return sum;
    };
    auto before = at(-250.0F);
    float max_change = 0.0F;
    for (float x = -249.0F; x < 700.0F; x += 1.0F) {
        const auto now = at(x);
        for (std::size_t channel = 0; channel < 3; ++channel) {
            max_change = std::max(max_change, std::abs(now[channel] - before[channel]));
        }
        before = now;
    }
    // In one step, each of the four lights changes by less than the light factor divided by the light's range, and so
    // does the ambient light.
    CHECK(max_change < 0.03F);
    CHECK(max_change > 0.0F);
}

TEST_CASE("carried_lights creates the lights of a prop's kind at the positions the game gives them") {
    data::PropLightTable table;
    table.lights = {{{3, "", 0, 1, {0, 96, 0}, 2, 0, 0}, false, {255, 51, 0}, 1024},
                    {{3, "", 0, 1, {0, 96, 0}, 2, 0, 0}, false, {255, 180, 80}, 1024, true},
                    {{3, "Wick", 1, 0, {0, -32, 0}, 0, 0, 0}, true, {0, 255, 102}, 640},
                    {{3, "Wick", 1, 0, {0, -32, 0}, 0, 0, 0}, true, {255, 180, 80}, 320, true},
                    {{4, "", 0, 1, {}, 0, 160, 32}, false, {255, 255, 255}, 320},
                    {{5, "Wick", 0.5F, 0.5F, {16, 0, 0}, 0, 0, 0}, false, {255, 255, 255}, 800}};
    level::PlacedProp prop;
    prop.kind = 3;
    prop.position = {1600, 320, -480};
    formats::PropRecord kind;
    kind.flags = formats::PropRecord::Sized;
    kind.height = 64.0F;
    const level::BonePosition no_bones = [](std::string_view) { return std::optional<formats::Vec3>(); };
    const auto wick_at = [](const formats::Vec3& place) {
        return level::BonePosition([place](std::string_view bone) {
            return bone == "Wick" ? std::optional(place) : std::nullopt;
        });
    };
    const auto check_position = [](const PointLight& light, const formats::Vec3& place) {
        CHECK(light.position.x == doctest::Approx(place.x));
        CHECK(light.position.y == doctest::Approx(place.y));
        CHECK(light.position.z == doctest::Approx(place.z));
    };

    SUBCASE("above the prop by the height of its kind, in level units and colours from 0 to 1") {
        const auto lights = level::carried_lights(table, prop, kind, no_bones);
        REQUIRE(lights.size() == 1);
        // 96 and twice 64 above 320, a sixteenth of it in level units.
        CHECK(lights[0].position == formats::Vec3{100, 34, -30});
        CHECK(lights[0].range == 64.0F);
        CHECK(lights[0].colour == level::Colour{1.0F, 0.2F, 0.0F});
        CHECK(!lights[0].occluded_by_walls);
    }
    SUBCASE("a kind without a size of its own counts as 512 high") {
        kind.flags = 0;
        const auto lights = level::carried_lights(table, prop, kind, no_bones);
        REQUIRE(lights.size() == 1);
        CHECK(lights[0].position == formats::Vec3{100, 90, -30});
    }
    SUBCASE("a kind with an emitter has the lights that come with one") {
        kind.emitter = 2;
        const auto lights = level::carried_lights(table, prop, kind, wick_at({1616, 400, -448}));
        REQUIRE(lights.size() == 2);
        CHECK(lights[1].position == formats::Vec3{101, 23, -28});
        CHECK(lights[1].range == 40.0F);
        CHECK(lights[1].colour == level::Colour{0.0F, 1.0F, 0.4F});

        kind.emitter = -1;
        CHECK(level::carried_lights(table, prop, kind, wick_at({1616, 400, -448})).size() == 1);
    }
    SUBCASE("a light at a bone that the model lacks is skipped") {
        kind.emitter = 2;
        CHECK(level::carried_lights(table, prop, kind, no_bones).size() == 1);
    }
    SUBCASE("the ahead and aside offsets rotate with the prop") {
        prop.kind = 4;
        auto lights = level::carried_lights(table, prop, kind, no_bones);
        REQUIRE(lights.size() == 1);
        check_position(lights[0], {102, 20, -20});

        prop.angles = {100, 256, 300};
        lights = level::carried_lights(table, prop, kind, no_bones);
        REQUIRE(lights.size() == 1);
        check_position(lights[0], {110, 20, -32});
    }
    SUBCASE("a light may be positioned between a bone and the prop") {
        prop.kind = 5;
        const auto lights = level::carried_lights(table, prop, kind, wick_at({1680, 480, -400}));
        REQUIRE(lights.size() == 1);
        CHECK(lights[0].position == formats::Vec3{103.5F, 25, -27.5F});
    }
    SUBCASE("a kind that the table does not have carries no light") {
        prop.kind = 9;
        CHECK(level::carried_lights(table, prop, kind, no_bones).empty());
    }
}

TEST_CASE("wall_lights makes the lights that a prop's kind bakes into the lightmap, apart from those it carries") {
    data::PropLightTable table;
    table.lights = {{{3, "", 0, 1, {0, 96, 0}, 2, 0, 0}, false, {255, 51, 0}, 1024},
                    {{3, "", 0, 1, {0, 96, 0}, 2, 0, 0}, false, {255, 180, 80}, 1024, true},
                    {{3, "Wick", 1, 0, {0, -32, 0}, 0, 0, 0}, true, {0, 255, 102}, 640, true}};
    level::PlacedProp prop;
    prop.kind = 3;
    prop.position = {1600, 320, -480};
    formats::PropRecord kind;
    kind.flags = formats::PropRecord::Sized;
    kind.height = 64.0F;
    const level::BonePosition no_bones = [](std::string_view) { return std::optional<formats::Vec3>(); };
    const level::BonePosition wick = [](std::string_view bone) {
        return bone == "Wick" ? std::optional(formats::Vec3{1616, 400, -448}) : std::nullopt;
    };

    SUBCASE("in level units, with the colour as the table has it") {
        const auto lights = level::wall_lights(table, prop, kind, no_bones);
        REQUIRE(lights.size() == 1);
        CHECK(lights[0] == level::WallLight{{100, 34, -30}, 64, {255, 180, 80}});
        CHECK(level::carried_lights(table, prop, kind, no_bones).size() == 1);
    }
    SUBCASE("a kind with an emitter bakes the lights that come with one, each at its bone's position") {
        kind.emitter = 2;
        const auto lights = level::wall_lights(table, prop, kind, wick);
        REQUIRE(lights.size() == 2);
        CHECK(lights[1] == level::WallLight{{101, 23, -28}, 40, {0, 255, 102}});
        CHECK(level::wall_lights(table, prop, kind, no_bones).size() == 1);
        CHECK(level::carried_lights(table, prop, kind, wick).size() == 1);
    }
}

TEST_CASE("carried_emitter is the emitter that a prop's record names, where the game makes it for the prop's kind") {
    data::PropLightTable table;
    table.emitter_anchors = {{3, "Wick", 1, 0, {0, -32, 0}}, {4, "", 0, 1, {0, 96, 0}, 2, 160, 32}};
    table.emitter_setups = {{7, 1.0F, {{20}}}, {9, 2.5F, {{21, 22}}}};
    level::PlacedProp prop;
    prop.kind = 4;
    prop.position = {1600, 320, -480};
    // A quarter turn about the up axis: ahead is along x, and aside against z.
    prop.angles = {0, 256, 0};
    formats::PropRecord kind;
    kind.flags = formats::PropRecord::Sized;
    kind.height = 64.0F;
    kind.emitter = 2;
    const level::BonePosition no_bones = [](std::string_view) { return std::optional<formats::Vec3>(); };
    const level::BonePosition wick = [](std::string_view bone) {
        return bone == "Wick" ? std::optional(formats::Vec3{10, 20, 30}) : std::nullopt;
    };

    SUBCASE("in world units, by the anchor of the prop's kind") {
        const auto emitter = level::carried_emitter(table, prop, kind, no_bones);
        REQUIRE(emitter);
        // 96 and twice 64 above the prop, 160 ahead of it and 32 to its side.
        CHECK(emitter->position.x == doctest::Approx(1760.0));
        CHECK(emitter->position.y == doctest::Approx(544.0));
        CHECK(emitter->position.z == doctest::Approx(-512.0));
        CHECK(emitter->setup == table.emitter_setups[1]);
    }
    SUBCASE("at the prop for a kind without an anchor") {
        prop.kind = 9;
        CHECK(level::carried_emitter(table, prop, kind, no_bones) ==
              level::CarriedEmitter{prop.position, table.emitter_setups[1]});
    }
    SUBCASE("at a bone, and not made where the prop's model does not have it") {
        prop.kind = 3;
        CHECK(level::carried_emitter(table, prop, kind, wick) ==
              level::CarriedEmitter{{10, -12, 30}, table.emitter_setups[1]});
        CHECK(!level::carried_emitter(table, prop, kind, no_bones));
    }
    SUBCASE("none for a record that names none or one that the table lacks; a stopped one is there to be started") {
        kind.emitter = 0;
        CHECK(!level::carried_emitter(table, prop, kind, no_bones));
        kind.emitter = 3;
        CHECK(!level::carried_emitter(table, prop, kind, no_bones));
        kind.emitter = 1;
        CHECK(level::carried_emitter(table, prop, kind, no_bones));
        prop.emitter_stopped = true;
        CHECK(level::carried_emitter(table, prop, kind, no_bones));
    }
}
