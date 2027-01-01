#include "byte_builder.h"

#include "engine/level/floor.h"
#include "engine/level/props.h"
#include "engine/model/world_transform.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace odl;
using formats::LevelObjects;
using Kind = formats::LevelObjects::Kind;

namespace {

// A table of prop kinds numbered from 1, each with the model given for it, and with flags.
formats::RecordTable kinds_with_flags(std::initializer_list<std::pair<std::int16_t, std::uint32_t>> kinds) {
    ByteBuilder table;
    table.u32(static_cast<std::uint32_t>(kinds.size())).pad_to(formats::PropRecord::size);
    for (const auto& [model, flags] : kinds) {
        ByteBuilder record;
        record.fixed_text("prop", 22).i16(model).pad_to(0x20).u32(flags).pad_to(formats::PropRecord::size);
        table.append(record);
    }
    return formats::RecordTable::parse(table.bytes, formats::PropRecord::size);
}

formats::RecordTable kinds_with_models(std::initializer_list<std::int16_t> models) {
    ByteBuilder table;
    table.u32(static_cast<std::uint32_t>(models.size())).pad_to(formats::PropRecord::size);
    for (const auto model : models) {
        ByteBuilder record;
        record.fixed_text("prop", 22).i16(model).pad_to(formats::PropRecord::size);
        table.append(record);
    }
    return formats::RecordTable::parse(table.bytes, formats::PropRecord::size);
}

data::ModelTable models_with_scales(std::initializer_list<std::pair<const char*, float>> models) {
    data::ModelTable table;
    for (const auto& [file, scale] : models) {
        table.models.push_back({file, scale, {}, {}, {}, {}});
    }
    return table;
}

} // namespace

TEST_CASE("placed_props gives each prop of an object file the model of its kind, placed at that model's scale") {
    const auto kinds = kinds_with_models({2, 1});
    const auto models = models_with_scales({{"", 8.0F}, {"chair.grn", 3.0F}, {"table.grn", 5.0F}});
    LevelObjects objects;
    objects.objects = {
        {Kind::Prop, 1, {160, 32, -48}, {0, 256, 0}, {}},
        {Kind::Monster, 2, {1, 2, 3}, {}, {}},
        {Kind::Prop, 2, {16, 0, 0}, {10, 20, 30}, {0, 1, 1, 3}},
        {Kind::Item, 1, {4, 5, 6}, {}, {}},
        {Kind::Prop, 2, {0, 0, 0}, {}, {1, 0, 0, 0}},
    };

    const auto placed = level::placed_props(objects, kinds, models, formats::LevelBsp{});
    CHECK(placed.refused == 0);
    CHECK(placed.without_model == 0);
    REQUIRE(placed.props.size() == 3);
    CHECK(placed.props[0] == level::PlacedProp{1, 2, {160, 32, -48}, {0, 256, 0},
                                               model::world_transform({160, 32, -48}, {0, 256, 0}, 5.0F), false,
                                               std::nullopt, false, 1});
    CHECK(placed.props[1] == level::PlacedProp{2, 1, {16, 0, 0}, {10, 20, 30},
                                               model::world_transform({16, 0, 0}, {10, 20, 30}, 3.0F), false,
                                               std::nullopt, false, 3, true, true, true});
    CHECK(placed.props[2] ==
          level::PlacedProp{2, 1, {}, {}, model::world_transform({0, 0, 0}, {}, 3.0F), true, std::nullopt, true, 5});
}

TEST_CASE("placed_props hides a prop of a kind that starts switched off, whatever its record says") {
    using formats::PropRecord;
    const auto kinds =
        kinds_with_flags({{1, PropRecord::StartsOff}, {1, 0}, {1, PropRecord::StartsOff | PropRecord::Sized},
                          {1, PropRecord::StartsOff << 1 | PropRecord::StartsOff >> 1}});
    const auto models = models_with_scales({{"", 1.0F}, {"gate.grn", 1.0F}});
    LevelObjects objects;
    objects.objects = {
        {Kind::Prop, 1, {}, {}, {}}, {Kind::Prop, 2, {}, {}, {}},           {Kind::Prop, 3, {}, {}, {}},
        {Kind::Prop, 4, {}, {}, {}}, {Kind::Prop, 1, {}, {}, {1, 0, 0, 0}}, {Kind::Prop, 2, {}, {}, {1, 0, 0, 0}},
    };
    const auto placed = level::placed_props(objects, kinds, models, formats::LevelBsp{});
    REQUIRE(placed.props.size() == 6);
    const auto hidden = [&](std::size_t prop) { return placed.props[prop].hidden; };
    CHECK(hidden(0));
    CHECK_FALSE(hidden(1));
    CHECK(hidden(2));
    CHECK_FALSE(hidden(3));
    CHECK(hidden(4));
    CHECK(hidden(5));
    // The game stops the emitter of a prop only when the prop's record hides it.
    CHECK_FALSE(placed.props[0].emitter_stopped);
    CHECK(placed.props[4].emitter_stopped);
    CHECK(placed.props[5].emitter_stopped);
}

TEST_CASE("placed_props gives a prop the model that takes the place of its first once it is opened or broken") {
    ByteBuilder table;
    const std::initializer_list<std::pair<std::int16_t, std::int16_t>> first_and_second{
        {1, 2}, {1, 0}, {2, 1}, {1, 3}, {1, 4}, {1, -1}};
    table.u32(static_cast<std::uint32_t>(first_and_second.size())).pad_to(formats::PropRecord::size);
    for (const auto& [first, second] : first_and_second) {
        ByteBuilder record;
        record.fixed_text("prop", 22).i16(first).i16(second).pad_to(formats::PropRecord::size);
        table.append(record);
    }
    const auto kinds = formats::RecordTable::parse(table.bytes, formats::PropRecord::size);
    const auto models = models_with_scales({{"", 1.0F}, {"crate.grn", 2.0F}, {"crate breaking.grn", 7.0F}, {"", 1.0F}});
    LevelObjects objects;
    for (std::uint16_t kind = 1; kind <= 6; ++kind) {
        objects.objects.push_back({Kind::Prop, kind, {}, {}, {}});
    }
    const auto placed = level::placed_props(objects, kinds, models, formats::LevelBsp{});
    REQUIRE(placed.props.size() == 6);
    CHECK(placed.props[0].second_model == std::size_t{2});
    CHECK_FALSE(placed.props[1].second_model);
    CHECK(placed.props[2].second_model == std::size_t{1});
    // No second model: the model table has no file or no entry for it, or its number is negative.
    CHECK_FALSE(placed.props[3].second_model);
    CHECK_FALSE(placed.props[4].second_model);
    CHECK_FALSE(placed.props[5].second_model);
    // The second model has the same transform as the first.
    CHECK(placed.props[0].transform == model::world_transform({0, 0, 0}, {}, 2.0F));
    CHECK(placed.props[2].transform == model::world_transform({0, 0, 0}, {}, 7.0F));
}

namespace {

// A model of one mesh for each list of positions, none of them bound to a bone.
model::Drawable shape_of(std::initializer_list<std::vector<formats::Vec3>> meshes) {
    model::Drawable drawable;
    drawable.models.push_back({"table", {}});
    for (const auto& places : meshes) {
        model::Mesh mesh;
        mesh.name = "top";
        for (const auto& place : places) {
            mesh.vertices.push_back({place, {}, {}});
        }
        drawable.meshes.push_back(std::move(mesh));
    }
    return drawable;
}

model::Pose at_rest(const model::Drawable& drawable) {
    return drawable.initial_pose();
}

// Gives the model one bone, which the mesh is bound to.
void bind_to_bone(model::Drawable& drawable, std::size_t mesh) {
    drawable.models[0].bones = {{"bone", std::nullopt, {}, model::identity}};
    drawable.meshes[mesh].bones = {0};
}

} // namespace

TEST_CASE("bounding_sphere_of circumscribes the world-space bounding box of a model's vertices") {
    // Model-space Z is up: 32 wide, 64 deep and 96 high, from the model's origin.
    const auto drawable = shape_of({{{0, 0, 0}, {32, 0, 0}, {0, 64, 0}, {32, 64, 0}},
                                    {{0, 0, 96}, {32, 0, 96}, {0, 64, 96}, {32, 64, 96}}});
    const auto pose = at_rest(drawable);

    // Scaled by 2 at 160, 32, -48 in world space, whose Y is up: the box extends from there
    // 64 along X, 192 up and 128 back along Z. Level units are a sixteenth of the world's.
    const auto sphere = level::bounding_sphere_of(drawable, pose, model::world_transform({160, 32, -48}, {}, 2.0F));
    REQUIRE(sphere);
    CHECK(sphere->centre.x == doctest::Approx(12.0F));
    CHECK(sphere->centre.y == doctest::Approx(8.0F));
    CHECK(sphere->centre.z == doctest::Approx(-7.0F));
    CHECK(sphere->radius == doctest::Approx(2.0F * std::sqrt(14.0F)));

    SUBCASE("the box is axis-aligned in world space, not rotated with the model") {
        // A 45-degree rotation about the up axis: the box around it is 192 by 192 on the ground.
        const auto placement = model::world_transform({0, 0, 0}, {0, 128, 0}, 2.0F);
        const auto turned = level::bounding_sphere_of(drawable, pose, placement);
        REQUIRE(turned);
        CHECK(turned->radius == doctest::Approx(6.0F * std::sqrt(2.0F)));
        const auto centre = model::transform_point(placement, {16, 32, 48});
        CHECK(turned->centre.x == doctest::Approx(centre.x / 16.0F));
        CHECK(turned->centre.y == doctest::Approx(centre.z / 16.0F));
        CHECK(turned->centre.z == doctest::Approx(-centre.y / 16.0F));
    }
    SUBCASE("a mesh's bounds are computed from its skinned positions in the pose") {
        auto standing = drawable;
        bind_to_bone(standing, 1);
        auto moving = at_rest(standing);
        moving.skin_matrices.at(1) = model::world_transform({0, 0, 0}, {}, 3.0F);
        const auto stretched = level::bounding_sphere_of(standing, moving, model::identity);
        REQUIRE(stretched);
        // The top is now 96 wide and 192 deep, 288 up.
        CHECK(stretched->centre.x == doctest::Approx(3.0F));
        CHECK(stretched->centre.y == doctest::Approx(9.0F));
        CHECK(stretched->centre.z == doctest::Approx(-6.0F));

        auto skinned = shape_of({{{0, 0, 0}, {32, 0, 0}}});
        bind_to_bone(skinned, 0);
        skinned.meshes[0].rigid = false;
        skinned.meshes[0].weights_per_vertex = 1;
        skinned.meshes[0].bone_weights = {255, 255};
        skinned.meshes[0].bone_indices = {0, 0};
        auto raised = at_rest(skinned);
        // Maps X onto the up axis, twice as long.
        raised.skin_matrices.at(1) = {0, 0, 2, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const auto upright = level::bounding_sphere_of(skinned, raised, model::identity);
        REQUIRE(upright);
        CHECK(upright->centre == formats::Vec3{0.0F, 2.0F, -0.0F});
        CHECK(upright->radius == doctest::Approx(2.0F));
    }
}

TEST_CASE("bone_world_position gives the world-space position of a bone under a model's world transform") {
    auto drawable = shape_of({{{0, 0, 0}}});
    drawable.models.front().bones.push_back({"Flame", {}, {}, {}});
    auto pose = at_rest(drawable);
    pose.bones = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 8, 16, 24, 1}};

    // Scaled by 2 at 160, 32, -48 in world space: 16 along X, 48 up and 32 back along Z from there.
    const auto placement = model::world_transform({160, 32, -48}, {}, 2.0F);
    const auto place = level::bone_world_position(drawable, pose, placement, "Flame");
    REQUIRE(place);
    CHECK(place->x == doctest::Approx(176.0F));
    CHECK(place->y == doctest::Approx(80.0F));
    CHECK(place->z == doctest::Approx(-80.0F));
    CHECK(!level::bone_world_position(drawable, pose, placement, "flame"));
}

TEST_CASE("bounding_sphere_of excludes what is named NOCOLL_, and a model with nothing else has no sphere") {
    auto drawable = shape_of({{{0, 0, 0}, {16, 16, 16}}, {{4096, 0, 0}}, {{0, 0, -4096}}});
    drawable.meshes[1].name = "NOCOLL_glow";
    drawable.models.push_back({"NOCOLL_far", {}});
    drawable.meshes[2].model = 1;
    const auto pose = at_rest(drawable);

    const auto sphere = level::bounding_sphere_of(drawable, pose, model::identity);
    REQUIRE(sphere);
    CHECK(sphere->centre == formats::Vec3{0.5F, 0.5F, -0.5F});
    CHECK(sphere->radius == doctest::Approx(std::sqrt(3.0F) / 2.0F));

    // Only an upper-case `NOCOLL_` at the start of a name excludes a mesh.
    drawable.meshes[1].name = "glow_NOCOLL_";
    drawable.models[1].name = "nocoll_far";
    const auto wide = level::bounding_sphere_of(drawable, pose, model::identity);
    REQUIRE(wide);
    CHECK(wide->centre.x == doctest::Approx(128.0F));
    CHECK(wide->centre.y == doctest::Approx(-127.5F));

    drawable.meshes.erase(drawable.meshes.begin());
    drawable.meshes[0].name = "NOCOLL_glow";
    drawable.models[1].name = "NOCOLL_far";
    CHECK_FALSE(level::bounding_sphere_of(drawable, at_rest(drawable), model::identity));
    CHECK_FALSE(level::bounding_sphere_of(model::Drawable{}, model::Pose{}, model::identity));
}

TEST_CASE("the vertices a model's bounds are computed from are the skinned positions of its meshes in the pose") {
    auto drawable = shape_of({{{0, 0, 0}, {16, 16, 16}}, {{4096, 0, 0}}, {{1, 2, 3}}});
    drawable.meshes[1].name = "NOCOLL_glow";
    bind_to_bone(drawable, 2);
    auto pose = at_rest(drawable);
    pose.skin_matrices.at(1) = model::world_transform({0, 0, 0}, {}, 3.0F);

    const auto bounds_vertices = level::bounds_vertices(drawable, pose);
    CHECK(bounds_vertices == std::vector<formats::Vec3>{{0, 0, 0}, {16, 16, 16}, {3, 6, 9}});

    // The bounding sphere of the model is that of these.
    const auto placement = model::world_transform({160, 32, -48}, {0, 100, 0}, 2.0F);
    CHECK(level::bounding_sphere_of(bounds_vertices, placement) ==
          level::bounding_sphere_of(drawable, pose, placement));
    const std::vector<formats::Vec3> two{{0, 0, 0}, {32, 0, 0}};
    const auto sphere = level::bounding_sphere_of(two, model::identity);
    REQUIRE(sphere);
    CHECK(sphere->centre == formats::Vec3{1.0F, 0.0F, -0.0F});
    CHECK(sphere->radius == 1.0F);
    CHECK_FALSE(level::bounding_sphere_of(std::vector<formats::Vec3>{}, placement));
}

TEST_CASE("the triangles that creatures collide with are those of the meshes not named NOCOLL_, in the world") {
    auto drawable = shape_of({{{0, 0, 0}, {16, 0, 0}, {0, 16, 0}, {16, 16, 5}}, {{1, 1, 1}, {2, 2, 2}, {3, 3, 3}},
                              {{0, 0, 8}, {1, 0, 8}, {0, 1, 8}}});
    drawable.meshes[0].indices = {0, 1, 2, 1, 3, 2};
    drawable.meshes[1].indices = {0, 1, 2};
    drawable.meshes[1].name = "NOCOLL_glow";
    drawable.meshes[2].indices = {2, 1, 0};
    bind_to_bone(drawable, 2);
    auto pose = at_rest(drawable);
    pose.skin_matrices.at(1) = model::world_transform({0, 0, 0}, {}, 3.0F);

    const auto placement = model::world_transform({100, 200, 300}, {0, 256, 0}, 2.0F);
    std::vector<formats::Vec3> expected;
    for (const formats::Vec3 corner : {formats::Vec3{0, 0, 0}, {16, 0, 0}, {0, 16, 0}, {16, 0, 0}, {16, 16, 5},
                                       {0, 16, 0}, {0, 3, 24}, {3, 0, 24}, {0, 0, 24}}) {
        expected.push_back(level::world_position(placement, corner));
    }
    CHECK(level::solid_triangles(drawable, pose, placement) == expected);
}

TEST_CASE("the surface at a point is the highest that is no higher than asked, whichever way it faces") {
    // A slope that rises by 1 for 10 along x, a level floor over half of it, and a wall.
    const std::vector<formats::Vec3> triangles{{0, 0, 0},    {100, 10, 0}, {0, 0, 100},  {100, 10, 0},
                                               {0, 0, 100},  {100, 10, 100}, {0, 50, 0}, {50, 50, 100},
                                               {50, 50, 0},  {20, 0, 20},  {20, 90, 20}, {20, 0, 60}};
    CHECK(level::surface_at(triangles, 80, 30, 1000) == doctest::Approx(8.0F));
    CHECK(level::surface_at(triangles, 80, 90, 1000) == doctest::Approx(8.0F));
    CHECK(level::surface_at(triangles, 40, 20, 1000) == doctest::Approx(50.0F));
    CHECK(level::surface_at(triangles, 40, 20, 50) == doctest::Approx(50.0F));
    CHECK(level::surface_at(triangles, 40, 20, 49) == doctest::Approx(4.0F));
    CHECK(level::surface_at(triangles, 20, 30, 1000) == doctest::Approx(50.0F));
    CHECK(level::surface_at(triangles, 0, 0, 40) == doctest::Approx(0.0F));
    CHECK(!level::surface_at(triangles, 40, 20, 3));
    CHECK(!level::surface_at(triangles, 101, 50, 1000));
    CHECK(!level::surface_at(triangles, 50, -1, 1000));
    CHECK(!level::surface_at({}, 0, 0, 1000));
}

namespace {

using ClipNode = formats::LevelBsp::ClipNode;

std::int32_t add_node(formats::LevelBsp& bsp, formats::Vec3 normal, float distance, std::int32_t front,
                      std::int32_t back) {
    bsp.planes.push_back({normal, distance, 0});
    bsp.clip_nodes.push_back({static_cast<std::int32_t>(bsp.planes.size() - 1), {front, back}});
    return static_cast<std::int32_t>(bsp.clip_nodes.size() - 1);
}

void add_model(formats::LevelBsp& bsp, std::int32_t head) {
    formats::LevelBsp::Model model;
    model.mins = {-1000.0F, -100.0F, -1000.0F};
    model.maxs = {1000.0F, 1000.0F, 1000.0F};
    model.head_nodes = {ClipNode::empty, head, ClipNode::empty, ClipNode::empty};
    bsp.models.push_back(model);
}

// A level, in level units, whose collision hull for objects is open over a floor at a height of
// 10 and, from x = 100 on, solid up to a height of 60.
formats::LevelBsp level_with_a_floor_and_a_block() {
    formats::LevelBsp bsp;
    const auto floor = add_node(bsp, {0.0F, 1.0F, 0.0F}, 10.0F, ClipNode::empty, ClipNode::solid);
    const auto block = add_node(bsp, {0.0F, 1.0F, 0.0F}, 60.0F, ClipNode::empty, ClipNode::solid);
    add_model(bsp, add_node(bsp, {1.0F, 0.0F, 0.0F}, 100.0F, block, floor));
    return bsp;
}

} // namespace

TEST_CASE("the open space that a prop is set down from is that of the first model's collision hull for objects") {
    const auto bsp = level_with_a_floor_and_a_block();
    CHECK(level::in_open_space(bsp, {0.0F, 30.0F, 0.0F}));
    CHECK(level::in_open_space(bsp, {150.0F, 61.0F, 0.0F}));
    CHECK_FALSE(level::in_open_space(bsp, {0.0F, 9.0F, 0.0F}));
    CHECK_FALSE(level::in_open_space(bsp, {150.0F, 30.0F, 0.0F}));
    CHECK_FALSE(level::in_open_space(formats::LevelBsp{}, {0.0F, 30.0F, 0.0F}));

    SUBCASE("a point on a plane is behind it") {
        CHECK_FALSE(level::in_open_space(bsp, {0.0F, 10.0F, 0.0F}));
        CHECK(level::in_open_space(bsp, {0.0F, 10.001F, 0.0F}));
        // Behind the plane at x = 100 is the open side.
        CHECK(level::in_open_space(bsp, {100.0F, 30.0F, 0.0F}));
    }
    SUBCASE("the models that move do not count") {
        auto with_a_door = bsp;
        add_model(with_a_door, ClipNode::solid);
        CHECK(level::in_open_space(with_a_door, {0.0F, 30.0F, 0.0F}));
        formats::LevelBsp behind_a_door;
        add_model(behind_a_door, ClipNode::solid);
        add_model(behind_a_door, ClipNode::empty);
        CHECK_FALSE(level::in_open_space(behind_a_door, {0.0F, 30.0F, 0.0F}));
    }
    SUBCASE("a hull that the file leaves incomplete has no open space") {
        auto without_the_plane = bsp;
        without_the_plane.planes.clear();
        CHECK_FALSE(level::in_open_space(without_the_plane, {0.0F, 30.0F, 0.0F}));
        formats::LevelBsp past_the_end;
        add_model(past_the_end, 7);
        CHECK_FALSE(level::in_open_space(past_the_end, {0.0F, 30.0F, 0.0F}));
    }
}

TEST_CASE("placed_props sets a prop of a kind that is set down on the floor under it, in world units") {
    using formats::PropRecord;
    const auto kinds =
        kinds_with_flags({{1, PropRecord::Grounded}, {1, 0}, {1, PropRecord::Grounded | PropRecord::Sized}});
    const auto models = models_with_scales({{"", 1.0F}, {"crate.grn", 2.0F}});
    const auto bsp = level_with_a_floor_and_a_block();
    // The floor of the hull is 160 world units high, and an object rests half a unit over it.
    constexpr float rest = (10.0F + level::rest_before_a_plane) * level::world_units_per_level_unit;
    REQUIRE(rest == 160.5F);
    const formats::Vec3 angles{0, 256, 0};
    LevelObjects objects;
    objects.objects = {
        {Kind::Prop, 1, {32, 480, -48}, angles, {}},
        {Kind::Prop, 2, {32, 480, -48}, angles, {}},
        {Kind::Prop, 3, {-64, 161, 16}, {}, {1, 0, 0, 0}},
    };
    const auto placed = level::placed_props(objects, kinds, models, bsp);
    REQUIRE(placed.props.size() == 3);
    CHECK(placed.set_down == 2);
    const auto& crate = placed.props[0];
    CHECK(crate.position.x == 32.0F);
    CHECK(crate.position.y == doctest::Approx(rest));
    CHECK(crate.position.z == -48.0F);
    CHECK(crate.angles == angles);
    CHECK(crate.transform == model::world_transform(crate.position, angles, 2.0F));
    // A prop of a kind that is not set down stays where the file has it.
    CHECK(placed.props[1].position == formats::Vec3{32, 480, -48});
    CHECK(placed.props[1].transform == model::world_transform({32, 480, -48}, angles, 2.0F));
    // A prop that is not drawn is set down as well.
    CHECK(placed.props[2].position.x == -64.0F);
    CHECK(placed.props[2].position.y == doctest::Approx(rest));
    CHECK(placed.props[2].position.z == 16.0F);
    CHECK(placed.props[2].hidden);

    const auto placed_alone = [&](const formats::Vec3& position, std::array<std::uint8_t, 4> options = {}) {
        LevelObjects one;
        one.objects = {{Kind::Prop, 1, position, {}, options}};
        const auto made = level::placed_props(one, kinds, models, bsp);
        REQUIRE(made.props.size() == 1);
        CHECK(made.set_down == (made.props[0].position == position ? 0 : 1));
        CHECK(made.props[0].position.x == position.x);
        CHECK(made.props[0].position.z == position.z);
        return made.props[0].position.y;
    };
    SUBCASE("unless its record in the file keeps it in its place") {
        CHECK(placed_alone({32, 480, -48}, {0, 0, 0, level::prop_keeps_its_place}) == 480.0F);
        CHECK(placed_alone({32, 480, -48}, {0, 0, 0, 0x03}) == 480.0F);
        CHECK(placed_alone({32, 480, -48}, {0, 1, 1, 0x01}) == doctest::Approx(rest));
    }
    SUBCASE("or the file has it in the solid of the hull, where the game leaves it") {
        CHECK(placed_alone({32, 100, -48}) == 100.0F);
        CHECK(placed_alone({32, 160, -48}) == 160.0F);
        CHECK(placed_alone({2400, 480, 0}) == 480.0F);
        // Over the block it comes to rest on the block.
        CHECK(placed_alone({2400, 1600, 0}) == doctest::Approx(960.5F));
    }
    SUBCASE("it is lifted before it falls, so one stored lower than it rests is raised") {
        CHECK(placed_alone({32, 160.25F, -48}) == doctest::Approx(rest));
    }
    SUBCASE("in a level without a hull, or with nothing under the prop, it stays where the file has it") {
        LevelObjects one;
        one.objects = {{Kind::Prop, 1, {32, 480, -48}, {}, {}}};
        const auto without = level::placed_props(one, kinds, models, formats::LevelBsp{});
        CHECK(without.props[0].position == formats::Vec3{32, 480, -48});
        CHECK(without.set_down == 0);
        formats::LevelBsp open;
        add_model(open, ClipNode::empty);
        const auto over_nothing = level::placed_props(one, kinds, models, open);
        CHECK(over_nothing.props[0].position == formats::Vec3{32, 480, -48});
        CHECK(over_nothing.set_down == 0);
    }
}

TEST_CASE("a prop of a kind with a range of sound plays all the time from above it, hidden or not") {
    ByteBuilder table;
    table.u32(3).pad_to(formats::PropRecord::size);
    constexpr std::uint32_t sized = formats::PropRecord::Sized;
    for (const auto& [flags, range] : {std::pair{0U, 2048}, {sized, 8192}, {0U, 0}}) {
        ByteBuilder record;
        record.fixed_text("prop", 22).i16(1).pad_to(0x20).u32(flags).f32(100.0F).f32(768.0F);
        record.pad_to(0x34).i16(601).pad_to(0x38).i32(range).pad_to(formats::PropRecord::size);
        table.append(record);
    }
    const auto kinds = formats::RecordTable::parse(table.bytes, formats::PropRecord::size);
    LevelObjects objects;
    objects.objects = {{Kind::Prop, 3, {}, {}, {}},
                       {Kind::Prop, 1, {1, 2, 3}, {}, {1, 0, 0, 0}},
                       {Kind::Prop, 2, {4, 5, 6}, {}, {}}};
    const auto placed =
        level::placed_props(objects, kinds, models_with_scales({{"", 1.0F}, {"torch.grn", 1.0F}}), formats::LevelBsp{});
    CHECK(placed.sounds ==
          std::vector<level::PropSound>{{601, 2048, {1, 2, 3}, 512, 2}, {601, 8192, {4, 5, 6}, 768, 3}});
}

TEST_CASE("placed_props skips the props the game cannot make or has nothing to draw for") {
    const auto kinds = kinds_with_models({1, 0, -1, 2, 3});
    const auto models = models_with_scales({{"", 8.0F}, {"chair.grn", 3.0F}, {"", 4.0F}});
    LevelObjects objects;
    for (const std::uint16_t number : std::initializer_list<std::uint16_t>{0, 1, 2, 3, 4, 5, 6}) {
        objects.objects.push_back({Kind::Prop, number, {}, {}, {}});
    }

    const auto placed = level::placed_props(objects, kinds, models, formats::LevelBsp{});
    REQUIRE(placed.props.size() == 1);
    CHECK(placed.props[0].kind == 1);
    // Kinds 0 and 6 are not in the table; kinds 4 and 5 name a model without a file and one past the table.
    CHECK(placed.refused == 4);
    CHECK(placed.without_model == 2);
}
