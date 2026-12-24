#include "byte_builder.h"

#include "engine/level/props.h"
#include "engine/model/placement.h"

#include <doctest/doctest.h>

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

    const auto placed = level::placed_props(objects, kinds, models);
    CHECK(placed.refused == 0);
    CHECK(placed.without_model == 0);
    REQUIRE(placed.props.size() == 3);
    CHECK(placed.props[0] == level::PlacedProp{1, 2, {160, 32, -48}, {0, 256, 0},
                                               model::placement({160, 32, -48}, {0, 256, 0}, 5.0F), false});
    CHECK(placed.props[1] == level::PlacedProp{2, 1, {16, 0, 0}, {10, 20, 30},
                                               model::placement({16, 0, 0}, {10, 20, 30}, 3.0F), false});
    CHECK(placed.props[2] == level::PlacedProp{2, 1, {}, {}, model::placement({0, 0, 0}, {}, 3.0F), true});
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
    const auto placed = level::placed_props(objects, kinds, models);
    REQUIRE(placed.props.size() == 6);
    const auto hidden = [&](std::size_t prop) { return placed.props[prop].hidden; };
    CHECK(hidden(0));
    CHECK_FALSE(hidden(1));
    CHECK(hidden(2));
    CHECK_FALSE(hidden(3));
    CHECK(hidden(4));
    CHECK(hidden(5));
}

namespace {

// A model of one mesh for each list of places, none of them following a bone.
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

model::Posture at_rest(const model::Drawable& drawable) {
    return drawable.first_posture();
}

// Gives the model one bone, which the mesh follows.
void follow_a_bone(model::Drawable& drawable, std::size_t mesh) {
    drawable.models[0].bones = {{"bone", std::nullopt, {}, model::identity}};
    drawable.meshes[mesh].bones = {0};
}

} // namespace

TEST_CASE("ball_of puts a ball around the box of a model's vertices where the model stands") {
    // The file's Z is upright: 32 wide, 64 deep and 96 high, from the place the model stands at.
    const auto drawable = shape_of({{{0, 0, 0}, {32, 0, 0}, {0, 64, 0}, {32, 64, 0}},
                                    {{0, 0, 96}, {32, 0, 96}, {0, 64, 96}, {32, 64, 96}}});
    const auto posture = at_rest(drawable);

    // Twice the size at 160, 32, -48 of the world, whose Y is upright: the box goes from there
    // 64 along X, 192 up and 128 back along Z. Level units are a sixteenth of the world's.
    const auto ball = level::ball_of(drawable, posture, model::placement({160, 32, -48}, {}, 2.0F));
    REQUIRE(ball);
    CHECK(ball->centre.x == doctest::Approx(12.0F));
    CHECK(ball->centre.y == doctest::Approx(8.0F));
    CHECK(ball->centre.z == doctest::Approx(-7.0F));
    CHECK(ball->radius == doctest::Approx(2.0F * std::sqrt(14.0F)));

    SUBCASE("the box is taken along the axes of the world, not turned with the model") {
        // An eighth of a turn about the upright: the box around it is 192 by 192 on the ground.
        const auto placement = model::placement({0, 0, 0}, {0, 128, 0}, 2.0F);
        const auto turned = level::ball_of(drawable, posture, placement);
        REQUIRE(turned);
        CHECK(turned->radius == doctest::Approx(6.0F * std::sqrt(2.0F)));
        const auto middle = model::moved(placement, {16, 32, 48});
        CHECK(turned->centre.x == doctest::Approx(middle.x / 16.0F));
        CHECK(turned->centre.y == doctest::Approx(middle.z / 16.0F));
        CHECK(turned->centre.z == doctest::Approx(-middle.y / 16.0F));
    }
    SUBCASE("a mesh is measured where the posture has it") {
        auto standing = drawable;
        follow_a_bone(standing, 1);
        auto moving = at_rest(standing);
        moving.skin_matrices.at(1) = model::placement({0, 0, 0}, {}, 3.0F);
        const auto stretched = level::ball_of(standing, moving, model::identity);
        REQUIRE(stretched);
        // The top is now 96 wide and 192 deep, 288 up.
        CHECK(stretched->centre.x == doctest::Approx(3.0F));
        CHECK(stretched->centre.y == doctest::Approx(9.0F));
        CHECK(stretched->centre.z == doctest::Approx(-6.0F));

        auto skinned = shape_of({{{0, 0, 0}, {32, 0, 0}}});
        follow_a_bone(skinned, 0);
        skinned.meshes[0].rigid = false;
        skinned.meshes[0].weights_per_vertex = 1;
        skinned.meshes[0].bone_weights = {255, 255};
        skinned.meshes[0].bone_indices = {0, 0};
        auto raised = at_rest(skinned);
        // Stands what lies along X upright, twice as long.
        raised.skin_matrices.at(1) = {0, 0, 2, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const auto upright = level::ball_of(skinned, raised, model::identity);
        REQUIRE(upright);
        CHECK(upright->centre == formats::Vec3{0.0F, 2.0F, -0.0F});
        CHECK(upright->radius == doctest::Approx(2.0F));
    }
}

TEST_CASE("bone_in_the_world gives where a model's placement puts a bone, along the axes of the world") {
    auto drawable = shape_of({{{0, 0, 0}}});
    drawable.models.front().bones.push_back({"Flame", {}, {}, {}});
    auto posture = at_rest(drawable);
    posture.bones = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 8, 16, 24, 1}};

    // Twice the size at 160, 32, -48 of the world: 16 along X, 48 up and 32 back along Z from there.
    const auto placement = model::placement({160, 32, -48}, {}, 2.0F);
    const auto place = level::bone_in_the_world(drawable, posture, placement, "Flame");
    REQUIRE(place);
    CHECK(place->x == doctest::Approx(176.0F));
    CHECK(place->y == doctest::Approx(80.0F));
    CHECK(place->z == doctest::Approx(-80.0F));
    CHECK(!level::bone_in_the_world(drawable, posture, placement, "flame"));
}

TEST_CASE("ball_of leaves out what is named NOCOLL_, and a model with nothing else has no ball") {
    auto drawable = shape_of({{{0, 0, 0}, {16, 16, 16}}, {{4096, 0, 0}}, {{0, 0, -4096}}});
    drawable.meshes[1].name = "NOCOLL_glow";
    drawable.models.push_back({"NOCOLL_far", {}});
    drawable.meshes[2].model = 1;
    const auto posture = at_rest(drawable);

    const auto ball = level::ball_of(drawable, posture, model::identity);
    REQUIRE(ball);
    CHECK(ball->centre == formats::Vec3{0.5F, 0.5F, -0.5F});
    CHECK(ball->radius == doctest::Approx(std::sqrt(3.0F) / 2.0F));

    // Only the start of the name counts, in capitals.
    drawable.meshes[1].name = "glow_NOCOLL_";
    drawable.models[1].name = "nocoll_far";
    const auto wide = level::ball_of(drawable, posture, model::identity);
    REQUIRE(wide);
    CHECK(wide->centre.x == doctest::Approx(128.0F));
    CHECK(wide->centre.y == doctest::Approx(-127.5F));

    drawable.meshes.erase(drawable.meshes.begin());
    drawable.meshes[0].name = "NOCOLL_glow";
    drawable.models[1].name = "NOCOLL_far";
    CHECK_FALSE(level::ball_of(drawable, at_rest(drawable), model::identity));
    CHECK_FALSE(level::ball_of(model::Drawable{}, model::Posture{}, model::identity));
}

TEST_CASE("the vertices a model is measured by are those of its meshes where the posture has them") {
    auto drawable = shape_of({{{0, 0, 0}, {16, 16, 16}}, {{4096, 0, 0}}, {{1, 2, 3}}});
    drawable.meshes[1].name = "NOCOLL_glow";
    follow_a_bone(drawable, 2);
    auto posture = at_rest(drawable);
    posture.skin_matrices.at(1) = model::placement({0, 0, 0}, {}, 3.0F);

    const auto measured = level::measured_vertices(drawable, posture);
    CHECK(measured == std::vector<formats::Vec3>{{0, 0, 0}, {16, 16, 16}, {3, 6, 9}});

    // The ball of the model is the ball of these.
    const auto placement = model::placement({160, 32, -48}, {0, 100, 0}, 2.0F);
    CHECK(level::ball_of(measured, placement) == level::ball_of(drawable, posture, placement));
    const std::vector<formats::Vec3> two{{0, 0, 0}, {32, 0, 0}};
    const auto ball = level::ball_of(two, model::identity);
    REQUIRE(ball);
    CHECK(ball->centre == formats::Vec3{1.0F, 0.0F, -0.0F});
    CHECK(ball->radius == 1.0F);
    CHECK_FALSE(level::ball_of(std::vector<formats::Vec3>{}, placement));
}

TEST_CASE("placed_props leaves out the props the game cannot make or has nothing to draw for") {
    const auto kinds = kinds_with_models({1, 0, -1, 2, 3});
    const auto models = models_with_scales({{"", 8.0F}, {"chair.grn", 3.0F}, {"", 4.0F}});
    LevelObjects objects;
    for (const std::uint16_t number : std::initializer_list<std::uint16_t>{0, 1, 2, 3, 4, 5, 6}) {
        objects.objects.push_back({Kind::Prop, number, {}, {}, {}});
    }

    const auto placed = level::placed_props(objects, kinds, models);
    REQUIRE(placed.props.size() == 1);
    CHECK(placed.props[0].kind == 1);
    // Kinds 0 and 6 are not in the table; kinds 4 and 5 name a model without a file and one past the table.
    CHECK(placed.refused == 4);
    CHECK(placed.without_model == 2);
}
