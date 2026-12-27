#include "engine/level/floor.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using ClipNode = formats::LevelBsp::ClipNode;

namespace {

constexpr float rest = level::rest_before_a_plane;

std::int32_t add_plane(LevelBsp& bsp, formats::Vec3 normal, float distance) {
    bsp.planes.push_back({normal, distance, 0});
    return static_cast<std::int32_t>(bsp.planes.size() - 1);
}

std::int32_t add_node(LevelBsp& bsp, std::int32_t plane, std::int32_t front, std::int32_t back) {
    bsp.clip_nodes.push_back({plane, {front, back}});
    return static_cast<std::int32_t>(bsp.clip_nodes.size() - 1);
}

// A model whose collision hull for moving objects starts at `head`, and whose point hull is all empty.
void add_model(LevelBsp& bsp, std::int32_t head, formats::Vec3 origin = {}, float lowest = -100.0F) {
    LevelBsp::Model model;
    model.mins = {-1000.0F, lowest, -1000.0F};
    model.maxs = {1000.0F, 1000.0F, 1000.0F};
    model.origin = origin;
    model.head_nodes = {ClipNode::empty, head, ClipNode::empty, ClipNode::empty};
    bsp.models.push_back(model);
}

// Empty above the height, solid below it.
std::int32_t floor_at(LevelBsp& bsp, float height) {
    return add_node(bsp, add_plane(bsp, {0.0F, 1.0F, 0.0F}, height), ClipNode::empty, ClipNode::solid);
}

LevelBsp level_with_floor_at(float height) {
    LevelBsp bsp;
    add_model(bsp, floor_at(bsp, height));
    return bsp;
}

// Whether an object that is set down at a position comes to rest where it is expected, to a thousandth
// of a level unit.
bool rests(const LevelBsp& bsp, const formats::Vec3& place, const formats::Vec3& expected) {
    const auto rested = level::resting_position(bsp, place);
    const auto near = [](float one, float other) { return std::abs(one - other) < 0.001F; };
    return rested && near(rested->x, expected.x) && near(rested->y, expected.y) && near(rested->z, expected.z);
}

} // namespace

TEST_CASE("an object that is set down rests a thirty-second of a level unit short of the floor of the collision hull") {
    const auto bsp = level_with_floor_at(10.0F);
    CHECK(rests(bsp, {3.0F, 50.0F, -7.0F}, {3.0F, 10.0F + rest, -7.0F}));
    CHECK(rests(bsp, {900.0F, 10.5F, 0.0F}, {900.0F, 10.0F + rest, 0.0F}));

    SUBCASE("even when it is stored nearer to the floor than that, for it is lifted before it falls") {
        CHECK(rests(bsp, {0.0F, 10.0F + rest / 2.0F, 0.0F}, {0.0F, 10.0F + rest, 0.0F}));
        CHECK(rests(bsp, {0.0F, 10.0F, 0.0F}, {0.0F, 10.0F + rest, 0.0F}));
    }
    SUBCASE("on a slope that far from the slope's plane along its normal, not that far above it") {
        LevelBsp sloping;
        add_model(sloping, add_node(sloping, add_plane(sloping, {0.6F, 0.8F, 0.0F}, 8.0F), ClipNode::empty,
                                    ClipNode::solid));
        // 0.6 x + 0.8 y = 8 + 1/32
        const auto low = level::resting_position(sloping, {10.0F, 50.0F, 0.0F});
        REQUIRE(low);
        CHECK(low->x == 10.0F);
        CHECK(low->y == doctest::Approx(2.5390625F));
        const auto high = level::resting_position(sloping, {-10.0F, 50.0F, 4.0F});
        REQUIRE(high);
        CHECK(high->y == doctest::Approx(17.5390625F));
        CHECK(high->z == 4.0F);
    }
    SUBCASE("whichever way the plane it hits faces") {
        LevelBsp turned;
        add_model(turned, add_node(turned, add_plane(turned, {0.0F, -1.0F, 0.0F}, -10.0F), ClipNode::solid,
                                   ClipNode::empty));
        CHECK(rests(turned, {0.0F, 50.0F, 0.0F}, {0.0F, 10.0F + rest, 0.0F}));
    }
}

namespace {

// A slab from 60 to 70 over a floor at 10, and from x = 100 on a ledge at 40.
LevelBsp level_with_a_slab_and_a_ledge() {
    LevelBsp bsp;
    const auto ground = floor_at(bsp, 10.0F);
    const auto under_the_slab = add_node(bsp, add_plane(bsp, {0.0F, 1.0F, 0.0F}, 60.0F), ClipNode::solid, ground);
    const auto slab = add_node(bsp, add_plane(bsp, {0.0F, 1.0F, 0.0F}, 70.0F), ClipNode::empty, under_the_slab);
    const auto ledge = floor_at(bsp, 40.0F);
    add_model(bsp, add_node(bsp, add_plane(bsp, {1.0F, 0.0F, 0.0F}, 100.0F), ledge, slab));
    return bsp;
}

} // namespace

TEST_CASE("an object comes to rest on the first solid below it") {
    const auto bsp = level_with_a_slab_and_a_ledge();
    CHECK(rests(bsp, {0.0F, 90.0F, 0.0F}, {0.0F, 70.0F + rest, 0.0F}));
    CHECK(rests(bsp, {150.0F, 90.0F, 0.0F}, {150.0F, 40.0F + rest, 0.0F}));

    SUBCASE("and what it is lifted against before it falls does not hold it") {
        CHECK(rests(bsp, {0.0F, 55.0F, 0.0F}, {0.0F, 10.0F + rest, 0.0F}));
        CHECK(rests(bsp, {99.0F, 13.0F, 0.0F}, {99.0F, 10.0F + rest, 0.0F}));
    }
}

TEST_CASE("an object stored in the solid is moved out of it before it is set down") {
    const auto bsp = level_with_a_slab_and_a_ledge();

    SUBCASE("up before down, by the first step that is long enough: a tenth of a unit, doubled each time") {
        // 3.2 does not reach out of the ground, 6.4 does.
        CHECK(rests(bsp, {0.0F, 5.0F, 0.0F}, {0.0F, 10.0F + rest, 0.0F}));
        // Out of the slab's top, 5 away, and not out of its underside, 5 away as well.
        CHECK(rests(bsp, {0.0F, 65.0F, 0.0F}, {0.0F, 70.0F + rest, 0.0F}));
        // 3.2 reaches out of the underside, 2 away, and not out of the top, 8 away.
        CHECK(rests(bsp, {0.0F, 62.0F, 0.0F}, {0.0F, 10.0F + rest, 0.0F}));
    }
    SUBCASE("sideways before up or down, along x before z, and positive before negative") {
        // In the ledge, a twentieth of a unit behind its face.
        const auto beside = level::resting_position(bsp, {100.05F, 30.0F, 0.0F});
        REQUIRE(beside);
        CHECK(beside->x == doctest::Approx(99.95F));
        CHECK(beside->y == 10.0F + rest);
        CHECK(beside->z == 0.0F);

        LevelBsp cornered;
        // Solid where x and z are both under 0, over a floor at 10.
        const auto ground = floor_at(cornered, 10.0F);
        const auto behind_z = add_node(cornered, add_plane(cornered, {0.0F, 0.0F, 1.0F}, 0.0F), ground,
                                       ClipNode::solid);
        add_model(cornered, add_node(cornered, add_plane(cornered, {1.0F, 0.0F, 0.0F}, 0.0F), ground, behind_z));
        const auto along_x = level::resting_position(cornered, {-0.05F, 50.0F, -0.05F});
        REQUIRE(along_x);
        CHECK(along_x->x == doctest::Approx(0.05F));
        CHECK(along_x->z == -0.05F);
        const auto along_z = level::resting_position(cornered, {-0.3F, 50.0F, -0.05F});
        REQUIRE(along_z);
        CHECK(along_z->x == -0.3F);
        CHECK(along_z->z == doctest::Approx(0.05F));

        LevelBsp walled;
        // Solid between x = -1 and x = 1.
        const auto floor = floor_at(walled, 10.0F);
        const auto wall = add_node(walled, add_plane(walled, {1.0F, 0.0F, 0.0F}, -1.0F), ClipNode::solid, floor);
        add_model(walled, add_node(walled, add_plane(walled, {1.0F, 0.0F, 0.0F}, 1.0F), floor, wall));
        const auto forwards = level::resting_position(walled, {0.0F, 50.0F, 0.0F});
        REQUIRE(forwards);
        CHECK(forwards->x == doctest::Approx(1.6F));
    }
    SUBCASE("and one with no way out of it has no resting position") {
        LevelBsp rock;
        add_model(rock, ClipNode::solid);
        CHECK(level::resting_position(rock, {0.0F, 50.0F, 0.0F}) == std::nullopt);
    }
}

TEST_CASE("an object is set down in the collision hull of an object as wide as a person") {
    LevelBsp bsp;
    const auto for_what_moves = floor_at(bsp, 12.0F);
    const auto for_a_point = floor_at(bsp, 10.0F);
    const auto for_something_small = floor_at(bsp, 16.0F);
    add_model(bsp, for_what_moves);
    bsp.models[0].head_nodes = {for_a_point, for_what_moves, for_something_small, for_something_small};
    CHECK(rests(bsp, {0.0F, 50.0F, 0.0F}, {0.0F, 12.0F + rest, 0.0F}));
    CHECK(rests(bsp, {0.0F, 14.0F, 0.0F}, {0.0F, 12.0F + rest, 0.0F}));
}

TEST_CASE("an object is set down on every model of the level, where the file has the model") {
    LevelBsp bsp;
    add_model(bsp, floor_at(bsp, 10.0F));
    // A platform 5 thick whose underside is at its origin, and which ends at its origin's x.
    const auto underside = add_node(bsp, add_plane(bsp, {0.0F, 1.0F, 0.0F}, 0.0F), ClipNode::solid, ClipNode::empty);
    const auto top = add_node(bsp, add_plane(bsp, {0.0F, 1.0F, 0.0F}, 5.0F), ClipNode::empty, underside);
    add_model(bsp, add_node(bsp, add_plane(bsp, {1.0F, 0.0F, 0.0F}, 0.0F), ClipNode::empty, top),
              {200.0F, 100.0F, 0.0F}, -20.0F);

    CHECK(rests(bsp, {150.0F, 300.0F, 0.0F}, {150.0F, 105.0F + rest, 0.0F}));
    CHECK(rests(bsp, {250.0F, 300.0F, 0.0F}, {250.0F, 10.0F + rest, 0.0F}));

    SUBCASE("on the nearest under it, whichever of them the file has first") {
        std::swap(bsp.models[0], bsp.models[1]);
        CHECK(rests(bsp, {150.0F, 300.0F, 0.0F}, {150.0F, 105.0F + rest, 0.0F}));
        CHECK(rests(bsp, {250.0F, 300.0F, 0.0F}, {250.0F, 10.0F + rest, 0.0F}));
    }
    SUBCASE("under it, it is lifted no farther than against the model's underside") {
        CHECK(rests(bsp, {150.0F, 60.0F, 0.0F}, {150.0F, 10.0F + rest, 0.0F}));
    }
    SUBCASE("and stored in it, it is moved out of it") {
        CHECK(rests(bsp, {150.0F, 104.0F, 0.0F}, {150.0F, 105.0F + rest, 0.0F}));
        CHECK(rests(bsp, {150.0F, 100.5F, 0.0F}, {150.0F, 10.0F + rest, 0.0F}));
    }
    SUBCASE("or on one that has moved, where it is now") {
        std::vector<level::ModelPlacement> placements(2);
        placements[1].translation = {80.0F, 50.0F, 0.0F};
        const auto rested = [&](float x, float y) {
            return level::resting_position(bsp, {x, y, 0.0F}, placements).value_or(formats::Vec3{}).y;
        };
        CHECK(rested(250.0F, 300.0F) == doctest::Approx(155.0F + rest));
        CHECK(rested(150.0F, 120.0F) == doctest::Approx(10.0F + rest));
        CHECK(rested(290.0F, 300.0F) == doctest::Approx(10.0F + rest));
        CHECK(rested(250.0F, 154.0F) == doctest::Approx(155.0F + rest));
    }
    SUBCASE("a level's lowest model sets how far an object falls") {
        bsp.models[0].mins.y = 400.0F;
        bsp.models[1].mins.y = 0.0F;
        CHECK(level::resting_position(bsp, {250.0F, 300.0F, 0.0F}) == std::nullopt);
        bsp.models[1].mins.y = -80.0F;
        CHECK(rests(bsp, {250.0F, 300.0F, 0.0F}, {250.0F, 10.0F + rest, 0.0F}));
    }
}

TEST_CASE("there is no resting position where nothing is under an object, and none in an incomplete level") {
    LevelBsp open;
    add_model(open, ClipNode::empty);
    CHECK(level::resting_position(open, {0.0F, 50.0F, 0.0F}) == std::nullopt);
    CHECK(level::resting_position(LevelBsp{}, {0.0F, 50.0F, 0.0F}) == std::nullopt);

    SUBCASE("a node or plane index out of range ends the fall") {
        LevelBsp bsp;
        add_model(bsp, 7);
        CHECK(level::resting_position(bsp, {0.0F, 50.0F, 0.0F}) == std::nullopt);
        LevelBsp without_the_plane;
        add_model(without_the_plane, add_node(without_the_plane, 3, ClipNode::empty, ClipNode::solid));
        CHECK(level::resting_position(without_the_plane, {0.0F, 50.0F, 0.0F}) == std::nullopt);
    }
}
