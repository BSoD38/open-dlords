#include "byte_builder.h"
#include "inhabitants.h"

#include "engine/level/creatures.h"
#include "engine/level/items.h"
#include "engine/model/world_transform.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/scenery.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;
using formats::Terrain;
using formats::TerrainObject;

namespace {

struct KindOf {
    std::int16_t model = 0;
    std::uint32_t flags = 0;
    float radius = 0;
    float height = 0;
    std::int16_t emitter = 0;
    std::int16_t sound = 0;
    std::int32_t sound_range = 0;
};

// A table of prop kinds numbered from 1.
formats::RecordTable kinds_of(const std::vector<KindOf>& kinds) {
    ByteBuilder table;
    table.u32(static_cast<std::uint32_t>(kinds.size())).pad_to(formats::PropRecord::size);
    for (const auto& kind : kinds) {
        ByteBuilder record;
        record.fixed_text("prop", 22).i16(kind.model).pad_to(0x20).u32(kind.flags).f32(kind.radius).f32(kind.height);
        record.pad_to(0x34).i16(kind.sound).pad_to(0x38).i32(kind.sound_range).i16(kind.emitter);
        table.append(record.pad_to(formats::PropRecord::size));
    }
    return formats::RecordTable::parse(table.bytes, formats::PropRecord::size);
}

data::ModelTable models_of(std::initializer_list<std::pair<const char*, float>> models) {
    data::ModelTable table;
    for (const auto& [file, scale] : models) {
        table.models.push_back({file, scale, {}, {}, {}, {}});
    }
    return table;
}

// The tolerance for a length of a few world units, computed this far from the overworld's corner.
constexpr double fine = 0.02;

// Ground that rises 10 world units a cell along x and 100 a cell along z.
formats::TerrainGrid sloping_ground() {
    formats::TerrainGrid grid;
    for (std::size_t z = 0; z < Terrain::points_per_side; ++z) {
        for (std::size_t x = 0; x < Terrain::points_per_side; ++x) {
            grid.points.push_back({static_cast<float>(x) * 10.0F + static_cast<float>(z) * 100.0F, 0.0F, 0});
        }
    }
    return grid;
}

// Shades by point, and `elsewhere` for every other point.
terrain::ShadeAt shades(std::map<std::pair<std::int32_t, std::int32_t>, std::uint8_t> known,
                        std::optional<std::uint8_t> elsewhere) {
    return [known = std::move(known), elsewhere](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
        const auto found = known.find({x, z});
        return found == known.end() ? elsewhere : std::optional(found->second);
    };
}

// The second block of the second row.
constexpr std::size_t block = 17;
constexpr float corner = Terrain::block_size;

TerrainObject prop(std::int16_t kind, formats::Vec3 from_the_corner, formats::Vec3 angles = {}, float scale = 1.0F) {
    return {TerrainObject::Kind::Prop, kind,
            {corner + from_the_corner.x, from_the_corner.y, corner + from_the_corner.z}, angles, scale, false};
}

formats::TerrainPlacement placed(std::int32_t kind, formats::Vec3 from_the_corner, formats::Vec3 angles = {},
                                 std::uint16_t flags = formats::TerrainPlacement::Present) {
    formats::TerrainPlacement placement;
    placement.number = kind;
    placement.flags = flags;
    placement.position = {corner + from_the_corner.x, from_the_corner.y, corner + from_the_corner.z};
    placement.angles = angles;
    return placement;
}

} // namespace

TEST_CASE("an object is lit by the shade of the grid point under it, weighted with the eight points around it") {
    const auto around_5_5 = shades({{{4, 4}, 10}, {{5, 4}, 20}, {{6, 4}, 30}, {{4, 5}, 40}, {{5, 5}, 200},
                                    {{6, 5}, 60}, {{4, 6}, 70}, {{5, 6}, 80}, {{6, 6}, 90}},
                                   0);
    // Half the point's own shade, plus a sixteenth of each of the eight around it: 100 + 400 / 16.
    CHECK(terrain::shade_under(around_5_5, 5.0F * 1024.0F, 5.0F * 1024.0F) == 125);

    SUBCASE("the point is the corner of lowest x and z of the cell the position is in") {
        CHECK(terrain::shade_under(around_5_5, 5.99F * 1024.0F, 5.5F * 1024.0F) == 125);
        // Around (6, 5): 8 x 60, and 20 + 30 + 200 + 80 + 90.
        CHECK(terrain::shade_under(around_5_5, 6.0F * 1024.0F, 5.99F * 1024.0F) == 56);
    }
    SUBCASE("the sum is truncated to an integer") {
        CHECK(terrain::shade_under(shades({{{2, 2}, 1}, {{3, 3}, 7}}, 0), 2500.0F, 2500.0F) == 0);
        CHECK(terrain::shade_under(shades({{{2, 2}, 1}, {{3, 3}, 8}}, 0), 2500.0F, 2500.0F) == 1);
        CHECK(terrain::shade_under(shades({}, 255), 2500.0F, 2500.0F) == 255);
    }
    SUBCASE("a point that cannot be had counts as the one in the centre") {
        CHECK(terrain::shade_under(shades({{{2, 2}, 100}}, std::nullopt), 2500.0F, 2500.0F) == 100);
        CHECK(terrain::shade_under(shades({{{2, 2}, 100}, {{1, 2}, 20}}, std::nullopt), 2500.0F, 2500.0F) == 95);
        CHECK(terrain::shade_under(shades({}, std::nullopt), 2500.0F, 2500.0F) == 0);
    }
    SUBCASE("a position outside the overworld is clamped to its nearest cell") {
        CHECK(terrain::shade_under(shades({{{0, 3}, 160}}, 0), -5000.0F, 3.5F * 1024.0F) == 80);
        CHECK(terrain::shade_under(shades({{{2047, 2047}, 160}}, 0), 5.0e6F, 5.0e6F) == 80);
        CHECK(terrain::shade_under(shades({{{2047, 0}, 160}}, 0), 2047.5F * 1024.0F, -1.0F) == 80);
    }
    SUBCASE("the smooth shade is the same at a point, and goes from one to the next in between") {
        const auto smooth = [&](float x, float z) {
            return terrain::smooth_shade_under(around_5_5, x * 1024.0F, z * 1024.0F);
        };
        const auto at = [&](float x, float z) {
            return static_cast<float>(terrain::shade_under(around_5_5, x * 1024.0F, z * 1024.0F));
        };
        CHECK(smooth(5.0F, 5.0F) == 125);
        CHECK(smooth(6.0F, 5.0F) == 56);
        CHECK(smooth(5.25F, 5.0F) == std::lround(125.0F * 0.75F + 56.0F * 0.25F));
        CHECK(smooth(5.0F, 5.25F) == std::lround(125.0F * 0.75F + at(5, 6) * 0.25F));
        CHECK(smooth(5.5F, 5.5F) == std::lround((125.0F + 56.0F + at(5, 6) + at(6, 6)) / 4.0F));
    }
}

TEST_CASE("the scenery of a block is its props, each of its kind's model at the scale of the model and of its own") {
    const auto kinds = kinds_of({{1}, {2}});
    const auto models = models_of({{"", 8.0F}, {"rock.grn", 2.0F}, {"tree.grn", 3.0F}});
    // A stick along model-space x, and a cube.
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const std::vector<formats::Vec3> cube{{-1, -1, -1}, {1, 1, 1}};
    const terrain::SceneryTables tables{kinds, models, [&](std::size_t model) { return model == 1 ? &stick : &cube; }};
    const auto grid = sloping_ground();
    const auto everywhere_40 = shades({}, 40);

    const std::vector<TerrainObject> objects{
        prop(2, {1536, -50, 2560}, {}, 1.5F),
        {TerrainObject::Kind::Sprite, 1, {corner + 10, 0, corner + 10}, {}, 1.0F, false},
        prop(1, {4096, 700, 8192}),
        prop(1, {4096, 700, 8192}, {0, 256, 0}, 4.0F),
    };
    const auto scenery = terrain::scenery_of(objects, block, grid, tables, everywhere_40);
    CHECK(scenery.refused == 0);
    CHECK(scenery.without_model == 0);
    REQUIRE(scenery.props.size() == 3);

    const auto& tree = scenery.props[0];
    CHECK(tree.kind == 2);
    CHECK(tree.model == 2);
    CHECK(tree.position == formats::Vec3{corner + 1536, -50, corner + 2560});
    CHECK(tree.transform == model::world_transform(tree.position, {}, 4.5F));
    // The bounding sphere circumscribes the bounding box of the measured vertices in world space.
    CHECK(tree.centre.x - tree.position.x == doctest::Approx(0.0).epsilon(fine));
    CHECK(tree.centre.y - tree.position.y == doctest::Approx(0.0).epsilon(fine));
    CHECK(tree.centre.z - tree.position.z == doctest::Approx(0.0).epsilon(fine));
    CHECK(tree.radius == doctest::Approx(4.5 * std::sqrt(3.0)).epsilon(fine));
    CHECK(tree.shade == 40);

    const auto& rock = scenery.props[1];
    CHECK(rock.kind == 1);
    CHECK(rock.model == 1);
    CHECK(rock.centre.x - rock.position.x == doctest::Approx(2.0).epsilon(fine));
    CHECK(rock.centre.y == doctest::Approx(700.0));
    CHECK(rock.centre.z - rock.position.z == doctest::Approx(0.0).epsilon(fine));
    CHECK(rock.radius == doctest::Approx(2.0).epsilon(fine));

    // A 90-degree rotation about the world's up axis lays the stick along z.
    const auto& turned = scenery.props[2];
    CHECK(turned.transform == model::world_transform(turned.position, {0, 256, 0}, 8.0F));
    CHECK(turned.centre.x - turned.position.x == doctest::Approx(0.0).epsilon(fine));
    CHECK(std::abs(turned.centre.z - turned.position.z) == doctest::Approx(8.0).epsilon(fine));
    CHECK(turned.radius == doctest::Approx(8.0).epsilon(fine));

    SUBCASE("a prop at height 0 is set on the ground, and any other keeps its height") {
        const auto on_the_ground =
            terrain::scenery_of(std::vector{prop(1, {1536, 0, 2560}), prop(1, {1536, 0.5F, 2560})}, block, grid, tables,
                                everywhere_40);
        REQUIRE(on_the_ground.props.size() == 2);
        CHECK(on_the_ground.props[0].position == formats::Vec3{corner + 1536, 265, corner + 2560});
        CHECK(on_the_ground.props[0].transform ==
              model::world_transform({corner + 1536, 265, corner + 2560}, {}, 2.0F));
        CHECK(on_the_ground.props[0].centre.y == doctest::Approx(265.0F));
        CHECK(on_the_ground.props[1].position.y == 0.5F);
    }
    SUBCASE("the shade is the one under the centre of the prop's bounding sphere") {
        // The rock is placed in cell (131, 136), and its bounding sphere's centre two units along x in the next.
        const auto under_the_sphere =
            terrain::scenery_of(std::vector{prop(1, {4095, 700, 8192})}, block, grid, tables,
                                shades({{{128 + 3, 128 + 8}, 40}, {{128 + 4, 128 + 8}, 200}}, 40));
        REQUIRE(under_the_sphere.props.size() == 1);
        CHECK(under_the_sphere.props[0].shade == 120);
    }
    SUBCASE("props of kinds and models that the game does not have are refused") {
        const auto few = kinds_of({{1}, {9}, {0}});
        const auto with_a_gap = models_of({{"", 1.0F}, {"rock.grn", 1.0F}, {"", 1.0F}});
        const auto refusing = terrain::scenery_of(
            std::vector{prop(0, {}), prop(-3, {}), prop(4, {}), prop(2, {}), prop(1, {100, 0, 100})}, block, grid,
            {few, with_a_gap, tables.bounds_vertices}, everywhere_40);
        CHECK(refusing.refused == 4);
        CHECK(refusing.without_model == 0);
        CHECK(refusing.props.size() == 1);

        const auto empty_file = kinds_of({{2}});
        CHECK(terrain::scenery_of(std::vector{prop(1, {})}, block, grid,
                                  {empty_file, with_a_gap, tables.bounds_vertices},
                                  everywhere_40)
              .refused == 1);
    }
    SUBCASE("props without a model, or of a model that cannot be had, are skipped") {
        const auto some = kinds_of({{0}, {-1}, {1}, {2}});
        std::vector<std::size_t> asked;
        const terrain::SceneryTables missing{some, models, [&](std::size_t model) -> const std::vector<formats::Vec3>* {
                                                 asked.push_back(model);
                                                 return model == 2 ? &cube : nullptr;
                                             }};
        const auto left = terrain::scenery_of(std::vector{prop(1, {}), prop(2, {}), prop(3, {}), prop(4, {})}, block,
                                              grid, missing, everywhere_40);
        CHECK(left.refused == 0);
        CHECK(left.without_model == 3);
        REQUIRE(left.props.size() == 1);
        CHECK(left.props[0].model == 2);
        CHECK(asked == std::vector<std::size_t>{1, 2});
    }
    SUBCASE("a model with no vertices to measure has the bounding sphere of its kind at its position") {
        const std::vector<formats::Vec3> nothing;
        const auto sized = kinds_of({{1, formats::PropRecord::Sized, 300.0F, 900.0F}, {1, 0, 300.0F, 900.0F}});
        const auto unmeasured =
            terrain::scenery_of(std::vector{prop(1, {100, 20, 100}), prop(2, {100, 20, 100})}, block, grid,
                                {sized, models, [&](std::size_t) { return &nothing; }}, everywhere_40);
        REQUIRE(unmeasured.props.size() == 2);
        CHECK(unmeasured.props[0].centre == unmeasured.props[0].position);
        CHECK(unmeasured.props[0].radius == 300.0F);
        CHECK(unmeasured.props[1].radius == 512.0F);
    }
    SUBCASE("each prop that sounds has a number of its own, that of its object for one placed by hand") {
        const auto sounding = kinds_of({{.model = 1, .sound = 601, .sound_range = 2048}});
        const terrain::SceneryTables loud{sounding, models, tables.bounds_vertices};
        const std::vector<TerrainObject> two{prop(1, {100, 20, 100}), prop(1, {900, 20, 100})};
        const auto made = terrain::scenery_of(two, block, grid, loud, everywhere_40);
        REQUIRE(made.sounds.size() == 2);
        CHECK(made.sounds[1] ==
              level::PropSound{601, 2048, {corner + 900, 20, corner + 100}, 512, made.sounds[1].object});
        const auto beside = terrain::scenery_of(two, block + 1, grid, loud, everywhere_40);
        std::set<std::uint32_t> numbers;
        for (const auto& scenery_of_a_block : {made, beside}) {
            for (const auto& sound : scenery_of_a_block.sounds) {
                numbers.insert(sound.object);
            }
        }
        CHECK(numbers.size() == 4);
        auto by_hand = placed(1, {100, 20, 100});
        by_hand.id = 7;
        const auto campfire = terrain::placed_scenery_of(std::vector{by_hand}, block, grid, loud, everywhere_40);
        REQUIRE(campfire.sounds.size() == 1);
        CHECK(campfire.sounds[0].object == 7);
    }
    SUBCASE("a prop of a kind that starts switched off is not made, and its model not asked for") {
        const auto some = kinds_of({{1, formats::PropRecord::StartsOff}, {2}, {7, formats::PropRecord::StartsOff},
                                    {0, formats::PropRecord::StartsOff}});
        std::vector<std::size_t> asked;
        const terrain::SceneryTables noting{some, models, [&](std::size_t model) {
                                                asked.push_back(model);
                                                return &cube;
                                            }};
        const auto made = terrain::scenery_of(
            std::vector{prop(1, {}), prop(2, {}), prop(1, {100, 0, 100}), prop(3, {}), prop(4, {})}, block, grid,
            noting, everywhere_40);
        CHECK(made.switched_off == 2);
        CHECK(made.refused == 1);
        CHECK(made.without_model == 1);
        REQUIRE(made.props.size() == 1);
        CHECK(made.props[0].kind == 2);
        CHECK(asked == std::vector<std::size_t>{2});
        CHECK(scenery.switched_off == 0);
    }
    SUBCASE("a prop of a kind that is lit by its model has the model's light factors, and no other has any") {
        auto lit = models;
        lit.models[1].light = {1.5F, 0.0F, 0.25F};
        lit.models[2].light = {0.75F, 0.5F, 1.0F};
        const std::vector<std::uint16_t> by_their_models{2};
        const auto made = terrain::scenery_of(std::vector{prop(1, {}), prop(2, {})}, block, grid,
                                              {kinds, lit, tables.bounds_vertices, by_their_models}, everywhere_40);
        REQUIRE(made.props.size() == 2);
        CHECK_FALSE(made.props[0].factors.has_value());
        CHECK(made.props[1].factors == data::LightFactors{0.75F, 0.5F, 1.0F});
        CHECK_FALSE(tree.factors.has_value());

        const std::vector<std::uint16_t> both{1, 2};
        const auto all = terrain::scenery_of(std::vector{prop(1, {}), prop(2, {})}, block, grid,
                                             {kinds, lit, tables.bounds_vertices, both}, everywhere_40);
        REQUIRE(all.props.size() == 2);
        CHECK(all.props[0].factors == data::LightFactors{1.5F, 0.0F, 0.25F});
        CHECK(all.props[1].factors == data::LightFactors{0.75F, 0.5F, 1.0F});
    }
}

TEST_CASE("a prop of the overworld has the height of the ground under the centre of its bounding sphere") {
    const auto kinds = kinds_of({{1}});
    const auto models = models_of({{"", 1.0F}, {"rock.grn", 2.0F}});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const terrain::SceneryTables tables{kinds, models, [&](std::size_t) { return &stick; }};
    const auto grid = sloping_ground();

    // Four cells along x and eight along z, and the centre two units further along x.
    const auto scenery =
        terrain::scenery_of(std::vector{prop(1, {4096, 700, 8192})}, block, grid, tables, shades({}, 40));
    REQUIRE(scenery.props.size() == 1);
    CHECK(scenery.props[0].ground == doctest::Approx(840.0 + 20.0 / 1024.0));

    SUBCASE("of its block's edge, where the centre is over the next block") {
        const auto at_the_edge = terrain::scenery_of(std::vector{prop(1, {Terrain::block_size - 1.0F, 700, 8192})},
                                                     block, grid, tables, shades({}, 40));
        REQUIRE(at_the_edge.props.size() == 1);
        CHECK(at_the_edge.props[0].centre.x > corner + Terrain::block_size);
        CHECK(at_the_edge.props[0].ground == doctest::Approx(1280.0 + 800.0));
    }
    SUBCASE("what is placed by hand has it too") {
        const auto by_hand = terrain::placed_scenery_of(std::vector{placed(1, {4096, 700, 8192})}, block, grid, tables,
                                                        shades({}, 40));
        REQUIRE(by_hand.props.size() == 1);
        CHECK(by_hand.props[0].ground == doctest::Approx(840.0 + 20.0 / 1024.0));
    }
}

TEST_CASE("a prop of a kind that has no specular highlight where there is terrain is marked so") {
    const auto kinds = kinds_of({{1}, {1}, {1}});
    const auto models = models_of({{"", 1.0F}, {"rock.grn", 1.0F}});
    const std::vector<formats::Vec3> cube{{-1, -1, -1}, {1, 1, 1}};
    const std::vector<std::uint16_t> without_highlight{1, 3};
    const terrain::SceneryTables tables{kinds, models, [&](std::size_t) { return &cube; }, {}, without_highlight};
    const auto scenery = terrain::scenery_of(std::vector{prop(1, {}), prop(2, {}), prop(3, {})}, block,
                                             sloping_ground(), tables, shades({}, 40));
    REQUIRE(scenery.props.size() == 3);
    CHECK(scenery.props[0].without_highlight);
    CHECK_FALSE(scenery.props[1].without_highlight);
    CHECK(scenery.props[2].without_highlight);
    CHECK_FALSE(scenery.props[0].factors.has_value());
}

TEST_CASE("a prop of the overworld carries the lights and the emitter of its kind, in world units") {
    constexpr std::uint32_t sized = formats::PropRecord::Sized;
    const auto kinds =
        kinds_of({{1, sized, 0.0F, 64.0F}, {2}, {1, formats::PropRecord::StartsOff, 0.0F, 0.0F, 2}, {2}});
    const auto models = models_of({{"", 1.0F}, {"lamp.grn", 2.0F}, {"torch.grn", 4.0F}});
    const std::vector<formats::Vec3> cube{{-1, -1, -1}, {1, 1, 1}};
    data::PropLightTable carried;
    carried.lights = {{{1, "", 0, 1, {0, 96, 0}, 2, 0, 0}, false, {255, 51, 0}, 4096},
                      {{1, "", 0, 1, {0, 96, 0}, 2, 0, 0}, false, {255, 180, 80}, 1024, true},
                      {{2, "Wick", 1, 0, {0, -32, 0}, 0, 0, 0}, false, {0, 255, 102}, 640},
                      {{3, "", 0, 1, {}, 0, 160, 32}, false, {255, 255, 255}, 320},
                      {{4, "Flame", 1, 0, {}, 0, 0, 0}, false, {255, 255, 255}, 320}};
    carried.emitter_anchors = {{3, "", 0, 1, {0, 40, 0}}};
    carried.emitter_setups = {{7, 1.0F, {{20}}}, {9, 2.5F, {{21, 22}}}};
    std::vector<std::pair<std::size_t, std::string>> asked;
    terrain::SceneryTables tables{kinds, models, [&](std::size_t) { return &cube; }};
    tables.lights = &carried;
    // The wick of the torch is three model units along the model's z, which is the world's up.
    tables.bone_position = [&](std::size_t model, std::string_view bone) {
        asked.emplace_back(model, bone);
        return model == 2 && bone == "Wick" ? std::optional(formats::Vec3{0, 0, 3}) : std::nullopt;
    };
    const auto grid = sloping_ground();

    const auto scenery = terrain::scenery_of(
        std::vector{prop(1, {1536, 0, 2560}), prop(2, {4096, 700, 8192}, {}, 2.0F)}, block, grid, tables,
        shades({}, 40));
    REQUIRE(scenery.props.size() == 2);
    REQUIRE(scenery.lights.size() == 2);
    // Over the prop where it stands on the ground, by 96 and twice the height of its kind.
    CHECK(scenery.lights[0] ==
          terrain::ObjectLight{{corner + 1536, 265.0F + 96.0F + 128.0F, corner + 2560}, 4096.0F, {1.0F, 0.2F, 0.0F}});
    // The bone is where the prop's transform puts it, at the scale of the model and of the prop.
    CHECK(scenery.lights[1].position.x == doctest::Approx(corner + 4096.0));
    CHECK(scenery.lights[1].position.y == doctest::Approx(700.0 + 3.0 * 8.0 - 32.0));
    CHECK(scenery.lights[1].position.z == doctest::Approx(corner + 8192.0));
    CHECK(scenery.lights[1].range == 640.0F);
    CHECK(scenery.lights[1].colour == level::Colour{0.0F, 1.0F, 0.4F});
    CHECK_FALSE(scenery.lights[1].special);
    CHECK(asked == std::vector<std::pair<std::size_t, std::string>>{{2, "Wick"}});
    CHECK(scenery.emitters.empty());

    SUBCASE("a light at a bone that the model does not have is not made") {
        const auto without =
            terrain::scenery_of(std::vector{prop(4, {100, 0, 100})}, block, grid, tables, shades({}, 40));
        CHECK(without.props.size() == 1);
        CHECK(without.lights.empty());
    }
    SUBCASE("a prop that starts switched off carries its lights and its emitter all the same") {
        // A quarter turn about the up axis: ahead is along x, and aside against z.
        const auto off = terrain::scenery_of(std::vector{prop(3, {1000, 50, 2000}, {0, 256, 0})}, block, grid, tables,
                                             shades({}, 40));
        CHECK(off.props.empty());
        CHECK(off.switched_off == 1);
        REQUIRE(off.lights.size() == 1);
        CHECK(off.lights[0].position.x == doctest::Approx(corner + 1160.0));
        REQUIRE(off.emitters.size() == 1);
        CHECK(off.emitters[0].position.x == doctest::Approx(corner + 1000.0));
        CHECK(off.emitters[0].position.y == doctest::Approx(90.0));
        CHECK(off.emitters[0].position.z == doctest::Approx(corner + 2000.0));
        CHECK(off.emitters[0].setup == carried.emitter_setups[1]);
        CHECK(off.lights[0].position.y == doctest::Approx(50.0));
        CHECK(off.lights[0].position.z == doctest::Approx(corner + 1968.0));
        CHECK(off.lights[0].range == 320.0F);
    }
    SUBCASE("what is placed by hand carries them as well") {
        const auto by_hand = terrain::placed_scenery_of(
            std::vector{placed(1, {1536, 0, 2560}), placed(2, {-5, 0, 100}), placed(2, {4096, 700, 8192})}, block, grid,
            tables, shades({}, 40));
        REQUIRE(by_hand.props.size() == 2);
        REQUIRE(by_hand.lights.size() == 2);
        CHECK(by_hand.lights[0] == scenery.lights[0]);
        // At the scale of the model alone.
        CHECK(by_hand.lights[1].position.y == doctest::Approx(700.0 + 3.0 * 4.0 - 32.0));
    }
    SUBCASE("without a table of lights no prop carries any") {
        tables.lights = nullptr;
        const auto none =
            terrain::scenery_of(std::vector{prop(1, {1536, 0, 2560})}, block, grid, tables, shades({}, 40));
        CHECK(none.props.size() == 1);
        CHECK(none.lights.empty());
    }
    SUBCASE("a refused prop and one without a model carry none") {
        const auto few = kinds_of({{0}, {9}});
        const terrain::SceneryTables refusing{few, models, [&](std::size_t) { return &cube; }, {}, {}, &carried,
                                              tables.bone_position};
        carried.lights = {{{1, "", 0, 1, {}, 0, 0, 0}, false, {255, 255, 255}, 320},
                          {{2, "", 0, 1, {}, 0, 0, 0}, false, {255, 255, 255}, 320}};
        const auto none =
            terrain::scenery_of(std::vector{prop(1, {}), prop(2, {})}, block, grid, refusing, shades({}, 40));
        CHECK(none.without_model == 1);
        CHECK(none.refused == 1);
        CHECK(none.lights.empty());
    }
}

TEST_CASE("the placed props of a block are those of the overworld's list positioned in it, made as its scenery is") {
    using formats::TerrainPlacement;
    const auto kinds = kinds_of({{1}, {2}, {2, formats::PropRecord::StartsOff}});
    auto models = models_of({{"", 8.0F}, {"gate.grn", 2.0F}, {"house.grn", 3.0F}});
    models.models[2].light = {1.5F, 0.0F, 0.25F};
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const std::vector<formats::Vec3> cube{{-1, -1, -1}, {1, 1, 1}};
    const std::vector<std::uint16_t> by_their_models{2};
    const terrain::SceneryTables tables{kinds, models, [&](std::size_t model) { return model == 1 ? &stick : &cube; },
                                        by_their_models};
    const auto grid = sloping_ground();
    const auto everywhere_40 = shades({}, 40);
    constexpr float side = Terrain::block_size;

    auto an_item = placed(1, {600, 700, 600});
    an_item.kind = TerrainPlacement::Kind::Item;
    auto a_monster = placed(1, {700, 700, 700});
    a_monster.kind = TerrainPlacement::Kind::Monster;
    const std::vector<TerrainPlacement> placements{
        placed(2, {1536, -50, 2560}, {32, 200, -16}),
        an_item,
        a_monster,
        placed(1, {0, 700, 0}),
        placed(1, {side, 700, 100}),
        placed(1, {100, 700, side}),
        placed(1, {-1, 700, 100}),
        placed(1, {100, 700, -1}),
        placed(1, {200, 700, 200}, {}, 0),
        placed(1, {300, 700, 300}, {}, TerrainPlacement::Present | TerrainPlacement::Gone),
        placed(1, {400, 700, 400}, {}, TerrainPlacement::Gone),
        placed(1, {500, 700, 500}, {}, TerrainPlacement::Present | 0x2E),
    };
    const auto made = terrain::placed_scenery_of(placements, block, grid, tables, everywhere_40);
    CHECK(made.refused == 0);
    CHECK(made.without_model == 0);
    CHECK(made.switched_off == 0);
    REQUIRE(made.props.size() == 3);

    // All three of its angles rotate it, and nothing but its model scales it.
    const auto& house = made.props[0];
    CHECK(house.kind == 2);
    CHECK(house.model == 2);
    CHECK(house.position == formats::Vec3{corner + 1536, -50, corner + 2560});
    CHECK(house.transform == model::world_transform(house.position, {32, 200, -16}, 3.0F));
    CHECK(house.transform != model::world_transform(house.position, {0, 200, 0}, 3.0F));
    CHECK(house.radius == doctest::Approx(3.0 * std::sqrt(3.0)).epsilon(fine));
    CHECK(house.shade == 40);
    CHECK(house.factors == data::LightFactors{1.5F, 0.0F, 0.25F});

    const auto& at_the_corner = made.props[1];
    CHECK(at_the_corner.position == formats::Vec3{corner, 700, corner});
    CHECK(at_the_corner.radius == doctest::Approx(2.0).epsilon(fine));
    CHECK_FALSE(at_the_corner.factors.has_value());
    CHECK(made.props[2].position == formats::Vec3{corner + 500, 700, corner + 500});

    SUBCASE("a block has what is placed from its corner on, up to the next block's") {
        const auto only = [&](std::size_t of_block) {
            const auto there = terrain::placed_scenery_of(placements, of_block, grid, tables, everywhere_40);
            REQUIRE(there.props.size() == 1);
            return there.props[0].position;
        };
        CHECK(only(block + 1) == formats::Vec3{corner + side, 700, corner + 100});
        CHECK(only(block + Terrain::blocks_per_side) == formats::Vec3{corner + 100, 700, corner + side});
        CHECK(only(block - 1) == formats::Vec3{corner - 1, 700, corner + 100});
        CHECK(only(block - Terrain::blocks_per_side) == formats::Vec3{corner + 100, 700, corner - 1});
        CHECK(terrain::placed_scenery_of(placements, 0, grid, tables, everywhere_40).props.empty());
    }
    SUBCASE("one at height 0 is set on the ground of its block") {
        const auto on_the_ground = terrain::placed_scenery_of(
            std::vector{placed(1, {1536, 0, 2560}, {0, 256, 0})}, block, grid, tables, everywhere_40);
        REQUIRE(on_the_ground.props.size() == 1);
        CHECK(on_the_ground.props[0].position == formats::Vec3{corner + 1536, 265, corner + 2560});
        CHECK(on_the_ground.props[0].transform ==
              model::world_transform({corner + 1536, 265, corner + 2560}, {0, 256, 0}, 2.0F));
    }
    SUBCASE("those the game refuses, leaves without a model or makes switched off are counted") {
        std::vector<std::size_t> asked;
        const terrain::SceneryTables missing{kinds, models,
                                             [&](std::size_t model) -> const std::vector<formats::Vec3>* {
                                                 asked.push_back(model);
                                                 return model == 2 ? &cube : nullptr;
                                             }};
        const auto counted = terrain::placed_scenery_of(
            std::vector{placed(0, {}), placed(-3, {}), placed(4, {}), placed(70000, {}), placed(3, {}), placed(1, {}),
                        placed(2, {})},
            block, grid, missing, everywhere_40);
        CHECK(counted.refused == 4);
        CHECK(counted.switched_off == 1);
        CHECK(counted.without_model == 1);
        REQUIRE(counted.props.size() == 1);
        CHECK(counted.props[0].kind == 2);
        CHECK_FALSE(counted.props[0].factors.has_value());
        CHECK(asked == std::vector<std::size_t>{1, 2});
    }
    SUBCASE("the shade is the one under the centre of the prop's bounding sphere") {
        const auto under_the_sphere =
            terrain::placed_scenery_of(std::vector{placed(1, {4095, 700, 8192})}, block, grid, tables,
                                       shades({{{128 + 3, 128 + 8}, 40}, {{128 + 4, 128 + 8}, 200}}, 40));
        REQUIRE(under_the_sphere.props.size() == 1);
        CHECK(under_the_sphere.props[0].shade == 120);
    }
}

namespace {

formats::TerrainPlacement placed_monster(std::int32_t kind, formats::Vec3 from_the_corner, formats::Vec3 angles = {},
                                         std::int32_t spawn_flags = 0,
                                         std::uint16_t flags = formats::TerrainPlacement::Present) {
    auto placement = placed(kind, from_the_corner, angles, flags);
    placement.kind = formats::TerrainPlacement::Kind::Monster;
    placement.spawn_flags = spawn_flags;
    return placement;
}

formats::TerrainPlacement placed_item(std::int32_t number, formats::Vec3 from_the_corner, formats::Vec3 angles = {},
                                      std::int32_t id = 1,
                                      std::uint16_t flags = formats::TerrainPlacement::Present) {
    auto placement = placed(number, from_the_corner, angles, flags);
    placement.kind = formats::TerrainPlacement::Kind::Item;
    placement.id = id;
    return placement;
}

} // namespace

TEST_CASE("the monsters placed on a block are put on its ground, each as its kind's body type and facing as it is "
          "placed") {
    using formats::MonsterRecord;
    using formats::TerrainPlacement;
    const auto monsters = monsters_of({{1}, {2, MonsterRecord::Hidden}, {2, MonsterRecord::HidesInTheGround},
                                       {2, 0, 300}, {2, 0, -300}});
    const auto bodies = bodies_of({1.0F, 2.0F, 3.0F});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const std::vector<formats::Vec3> cube{{-1, -1, -1}, {1, 1, 1}};
    std::vector<std::size_t> asked;
    const terrain::MonsterTables tables{monsters, bodies, [&](std::size_t body_type) {
                                            asked.push_back(body_type);
                                            return body_type == 1 ? &stick : &cube;
                                        }};
    const auto grid = sloping_ground();
    const auto everywhere_40 = shades({}, 40);
    constexpr float side = Terrain::block_size;

    auto an_item = placed(1, {600, 700, 600});
    an_item.kind = TerrainPlacement::Kind::Item;
    const std::vector<TerrainPlacement> placements{
        placed_monster(1, {1536, 700, 2560}, {32, 200, -16}),
        an_item,
        placed(1, {700, 700, 700}),
        placed_monster(4, {1536, 700, 2560}, {}, level::KeepsPosition),
        placed_monster(1, {side, 700, 1024}),
        placed_monster(1, {100, 700, -1}),
        placed_monster(1, {200, 700, 200}, {}, 0, 0),
        placed_monster(1, {300, 700, 300}, {}, 0, TerrainPlacement::Present | TerrainPlacement::Gone),
        placed_monster(1, {512, -9000, 512}, {}, 0x01 | 0x04, TerrainPlacement::Present | 0x2E),
    };
    const auto made = terrain::placed_monsters_of(placements, block, grid, tables, everywhere_40);
    CHECK(made.refused == 0);
    CHECK(made.without_model == 0);
    CHECK(made.unseen == 0);
    REQUIRE(made.monsters.size() == 3);

    // The ground under it is 1.5 cells along x and 2.5 along z; only its heading rotates it.
    const auto& first = made.monsters[0];
    CHECK(first.kind == 1);
    CHECK(first.model == 1);
    CHECK(first.position == formats::Vec3{corner + 1536, 265, corner + 2560});
    CHECK(first.transform == model::world_transform(first.position, {0, 200, 0}, 2.0F));
    CHECK(first.radius == doctest::Approx(2.0).epsilon(fine));
    CHECK(first.shade == 40);
    CHECK_FALSE(first.factors.has_value());

    const auto& kept = made.monsters[1];
    CHECK(kept.kind == 4);
    CHECK(kept.model == 2);
    CHECK(kept.position == formats::Vec3{corner + 1536, 700, corner + 2560});
    CHECK(kept.radius == doctest::Approx(3.0 * std::sqrt(3.0)).epsilon(fine));
    CHECK(made.monsters[2].position == formats::Vec3{corner + 512, 55, corner + 512});
    CHECK(asked == std::vector<std::size_t>{1, 2, 1});

    SUBCASE("a block has what is placed from its corner on, up to the next block's") {
        const auto there = terrain::placed_monsters_of(placements, block + 1, grid, tables, everywhere_40);
        REQUIRE(there.monsters.size() == 1);
        CHECK(there.monsters[0].position.x == corner + side);
        // On the ground of the block that is asked for, by its position relative to that block's corner.
        CHECK(there.monsters[0].position.y == 100.0F);
        const auto before = terrain::placed_monsters_of(placements, block - Terrain::blocks_per_side, grid, tables,
                                                        everywhere_40);
        REQUIRE(before.monsters.size() == 1);
        CHECK(before.monsters[0].position.z == corner - 1);
        CHECK(terrain::placed_monsters_of(placements, 0, grid, tables, everywhere_40).monsters.empty());
    }
    SUBCASE("one of a kind that is not seen is made and not drawn, but one that hides in the ground may come out") {
        asked.clear();
        const auto hidden = terrain::placed_monsters_of(
            std::vector{placed_monster(2, {100, 0, 100}), placed_monster(3, {100, 0, 100}, {}, level::Hides),
                        placed_monster(3, {100, 0, 100}), placed_monster(1, {100, 0, 100}, {}, level::Hides)},
            block, grid, tables, everywhere_40);
        CHECK(hidden.unseen == 1);
        REQUIRE(hidden.monsters.size() == 3);
        CHECK(hidden.monsters[0].kind == 3);
        CHECK(hidden.monsters[1].kind == 3);
        CHECK(hidden.monsters[2].kind == 1);
        CHECK(asked == std::vector<std::size_t>{2, 2, 1});
    }
    SUBCASE("those the game's table lacks are refused, and those whose bodies cannot be had skipped") {
        const terrain::MonsterTables missing{monsters, bodies,
                                             [&](std::size_t body_type) { return body_type == 2 ? &cube : nullptr; }};
        const auto counted = terrain::placed_monsters_of(
            std::vector{placed_monster(0, {}), placed_monster(-3, {}), placed_monster(6, {}),
                        placed_monster(70000, {}), placed_monster(65537, {}), placed_monster(1, {}),
                        placed_monster(4, {})},
            block, grid, missing, everywhere_40);
        CHECK(counted.refused == 5);
        CHECK(counted.without_model == 1);
        CHECK(counted.unseen == 0);
        REQUIRE(counted.monsters.size() == 1);
        CHECK(counted.monsters[0].kind == 4);
    }
    SUBCASE("a body with no vertices to measure has a bounding sphere of its kind's radius at its position, or none") {
        const std::vector<formats::Vec3> nothing;
        const terrain::MonsterTables unmeasured{monsters, bodies, [&](std::size_t) { return &nothing; }};
        const auto spheres = terrain::placed_monsters_of(
            std::vector{placed_monster(4, {100, 0, 100}), placed_monster(1, {100, 0, 100}),
                        placed_monster(5, {100, 0, 100})},
            block, grid, unmeasured, everywhere_40);
        REQUIRE(spheres.monsters.size() == 3);
        CHECK(spheres.monsters[0].centre == spheres.monsters[0].position);
        CHECK(spheres.monsters[0].radius == 300.0F);
        CHECK(spheres.monsters[1].radius == 0.0F);
        CHECK(spheres.monsters[2].radius == 0.0F);
    }
    SUBCASE("the shade is the one under the centre of the monster's bounding sphere") {
        const auto under_the_sphere =
            terrain::placed_monsters_of(std::vector{placed_monster(1, {4095, 700, 8192})}, block, grid, tables,
                                        shades({{{128 + 3, 128 + 8}, 40}, {{128 + 4, 128 + 8}, 200}}, 40));
        REQUIRE(under_the_sphere.monsters.size() == 1);
        CHECK(under_the_sphere.monsters[0].shade == 120);
    }
}

TEST_CASE("the monsters placed on the overworld are numbered in the order of its list, mirrored and dressed") {
    using data::ItemRecord;
    using formats::TerrainPlacement;
    const auto shown_item = [](ItemRecord::Category category, std::uint16_t kind, std::uint16_t world_model,
                               std::uint32_t more = 0) {
        ItemRecord item;
        item.category = category;
        item.kind = kind;
        item.world_model = world_model;
        item.flags = ItemRecord::ShownOnCharacter | more;
        return item;
    };
    data::ItemTable items;
    items.items = {shown_item(ItemRecord::Weapon, 0, 1), shown_item(ItemRecord::Armour, 5, 3),
                   shown_item(ItemRecord::Armour, 6, 2, ItemRecord::WornInPlaceOfHair)};
    const auto models = item_models_of({{"", 0.0F}, {"sword.gr2", 3.0F}, {"wig.gr2", 1.0F}, {"helm.gr2", 5.0F}});
    data::AttachmentTable attachments;
    for (std::size_t socket = 0; socket <= level::Helm; ++socket) {
        attachments.sockets.push_back("Socket" + std::to_string(socket));
    }
    const data::BodyTextureTable textures;
    const level::GearTables gear{items, models, attachments, textures};

    const auto monsters = monsters_of({{1, 0, 0, 0, {{1, 100, 1}, {7, 100, 2}, {8, 100, 3}}}});
    const auto bodies = bodies_of({1.0F, 2.0F});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    std::vector<std::pair<std::size_t, std::string>> bones_asked;
    std::vector<std::pair<std::size_t, std::optional<std::size_t>>> pieces_asked;
    std::optional<std::size_t> missing_model;
    const terrain::MonsterTables tables{
        monsters,
        bodies,
        [&](std::size_t) { return &stick; },
        &gear,
        [&](std::size_t body_type, std::string_view bone) -> std::optional<std::size_t> {
            bones_asked.emplace_back(body_type, bone);
            return bone == "Socket0" ? std::optional<std::size_t>(4) : std::nullopt;
        },
        [&](std::size_t model, std::optional<std::size_t> worn_by) {
            pieces_asked.emplace_back(model, worn_by);
            return model != missing_model;
        }};
    const auto grid = sloping_ground();
    const auto everywhere_40 = shades({}, 40);

    auto an_item = placed(1, {600, 700, 600});
    an_item.kind = TerrainPlacement::Kind::Item;
    // Numbers 8 to 12: one of another block, one of this, two that the game does not make, one of this.
    const std::vector<TerrainPlacement> placements{
        placed_monster(1, {Terrain::block_size, 700, 1024}),
        an_item,
        placed_monster(1, {1536, 700, 2560}, {0, 200, 0}),
        placed_monster(1, {200, 700, 200}, {}, 0, 0),
        placed(1, {700, 700, 700}),
        placed_monster(1, {300, 700, 300}, {}, 0, TerrainPlacement::Present | TerrainPlacement::Gone),
        placed_monster(1, {512, 700, 512}),
    };
    const auto made = terrain::placed_monsters_of(placements, block, grid, tables, everywhere_40);
    REQUIRE(made.monsters.size() == 2);
    // The monster with the odd number is mirrored: its first axis is negated.
    CHECK(made.monsters[0].transform ==
          model::mirrored(model::world_transform(made.monsters[0].position, {0, 200, 0}, 2.0F)));
    CHECK(made.monsters[1].transform == model::world_transform(made.monsters[1].position, {}, 2.0F));
    CHECK(made.monsters[0].radius == doctest::Approx(2.0).epsilon(fine));
    CHECK(made.numbers == std::vector<std::uint32_t>{9, 12});

    // The sword at its bone, as large as its own scale makes it on a body of another; the wig on the
    // body's own skeleton; and nothing of the helm, whose bone the body lacks.
    CHECK(made.pieces == std::vector<terrain::WornPiece>{{0, 1, std::size_t{4}, 1.5F},
                                                         {0, 2, std::nullopt, 1.0F},
                                                         {1, 1, std::size_t{4}, 1.5F},
                                                         {1, 2, std::nullopt, 1.0F}});
    CHECK(made.pieces_skipped == 2);
    CHECK(bones_asked == std::vector<std::pair<std::size_t, std::string>>{
                             {1, "Socket0"}, {1, "Socket10"}, {1, "Socket0"}, {1, "Socket10"}});
    CHECK(pieces_asked == std::vector<std::pair<std::size_t, std::optional<std::size_t>>>{
                              {1, std::nullopt}, {2, std::size_t{1}}, {1, std::nullopt}, {2, std::size_t{1}}});

    SUBCASE("a monster of another block is numbered by its position in the list as well") {
        const auto there = terrain::placed_monsters_of(placements, block + 1, grid, tables, everywhere_40);
        REQUIRE(there.monsters.size() == 1);
        CHECK(there.monsters[0].transform == model::world_transform(there.monsters[0].position, {}, 2.0F));
        CHECK(there.pieces.size() == 2);
    }
    SUBCASE("as creatures they are the same, each with the block it is placed on") {
        const auto creatures = terrain::placed_creatures_of(
            placements, monsters, bodies, &gear, [&](float x, float z) {
                const auto along = [](float place) { return std::fmod(place, Terrain::block_size); };
                return terrain::height_at(grid, along(x), along(z));
            });
        REQUIRE(creatures.size() == 3);
        CHECK(creatures[0].block == block + 1);
        CHECK(creatures[0].creature.number == 8);
        for (const std::size_t i : {0U, 1U}) {
            const auto& [on, creature] = creatures[i + 1];
            CHECK(on == block);
            CHECK(creature.number == made.numbers[i]);
            CHECK(creature.body_type == made.monsters[i].model);
            CHECK(creature.position == made.monsters[i].position);
            CHECK(creature.transform == made.monsters[i].transform);
        }
        CHECK(creatures[1].creature.mirrored);
        CHECK(creatures[1].creature.gear.size() == 3);
        // A monster that the table lacks, or that is off the overworld, is not placed either.
        CHECK(terrain::placed_creatures_of(std::vector{placed_monster(9, {1, 0, 1}), placed_monster(0, {1, 0, 1}),
                                                       placed_monster(1, {-5.0e6F, 0, 1})},
                                           monsters, bodies, nullptr, [](float, float) { return 0.0F; })
                  .empty());
    }
    SUBCASE("a piece whose model cannot be had is skipped") {
        missing_model = 1;
        const auto without_swords = terrain::placed_monsters_of(placements, block, grid, tables, everywhere_40);
        CHECK(without_swords.pieces ==
              std::vector<terrain::WornPiece>{{0, 2, std::nullopt, 1.0F}, {1, 2, std::nullopt, 1.0F}});
        CHECK(without_swords.pieces_skipped == 4);
        missing_model = 2;
        CHECK(terrain::placed_monsters_of(placements, block, grid, tables, everywhere_40).pieces.size() == 2);
    }
    SUBCASE("those whose bodies take texture swaps are listed with them, where such bodies can be had") {
        data::BodyTextureTable with_variants;
        with_variants.variant_folder = "textures/";
        data::BodyTextureTable::Variants ogre;
        ogre.body_type = 25;
        ogre.slots[data::BodyTextureTable::Head] = {"ogrehead", {"ogreheadhair"}};
        with_variants.variants = {ogre};
        auto with_hair = items;
        with_hair.items[2].body_variant = 1;
        const level::GearTables dressing{with_hair, models, attachments, with_variants};
        auto many_bodies = bodies;
        many_bodies.body_types.resize(26, bodies.body_types[1]);
        const auto kinds = monsters_of({{25, 0, 0, 0, {{8, 100, 3}}}, {1, 0, 0, 0, {{8, 100, 3}}}});
        std::vector<std::pair<std::size_t, std::vector<data::TextureSwap>>> asked;
        bool to_be_had = true;
        const auto tables_with = [&](bool asks) {
            return terrain::MonsterTables{
                kinds,
                many_bodies,
                [&](std::size_t) { return &stick; },
                &dressing,
                [](std::size_t, std::string_view) { return std::optional<std::size_t>(); },
                [](std::size_t, std::optional<std::size_t>) { return true; },
                asks ? [&](std::size_t body_type, const std::vector<data::TextureSwap>& swaps) {
                    asked.emplace_back(body_type, swaps);
                    return to_be_had;
                } : std::function<bool(std::size_t, const std::vector<data::TextureSwap>&)>()};
        };
        const std::vector<TerrainPlacement> ogres{placed_monster(1, {1536, 700, 2560}),
                                                  placed_monster(2, {512, 700, 512}),
                                                  placed_monster(1, {600, 700, 600})};
        const std::vector<data::TextureSwap> hair{{"ogrehead", "textures/", "ogreheadhair"}};

        const auto dressed = terrain::placed_monsters_of(ogres, block, grid, tables_with(true), everywhere_40);
        REQUIRE(dressed.monsters.size() == 3);
        CHECK(dressed.dressed == std::vector<terrain::DressedMonster>{{0, hair}, {2, hair}});
        CHECK(asked == std::vector<std::pair<std::size_t, std::vector<data::TextureSwap>>>{{25, hair}, {25, hair}});
        CHECK(dressed.pieces.size() == 3);

        to_be_had = false;
        const auto as_they_are = terrain::placed_monsters_of(ogres, block, grid, tables_with(true), everywhere_40);
        CHECK(as_they_are.monsters == dressed.monsters);
        CHECK(as_they_are.dressed.empty());
        CHECK(terrain::placed_monsters_of(ogres, block, grid, tables_with(false), everywhere_40).dressed.empty());
        CHECK(asked.size() == 4);
    }
    SUBCASE("without the tables of the gear they are bare and as their body types are") {
        const terrain::MonsterTables bare{monsters, bodies, [&](std::size_t) { return &stick; }};
        const auto undressed = terrain::placed_monsters_of(placements, block, grid, bare, everywhere_40);
        REQUIRE(undressed.monsters.size() == 2);
        CHECK(undressed.monsters[0].transform ==
              model::world_transform(undressed.monsters[0].position, {0, 200, 0}, 2.0F));
        CHECK(undressed.pieces.empty());
        CHECK(undressed.pieces_skipped == 0);
    }
}

TEST_CASE("the items placed on a block are positioned as the overworld's list has them, each as its item's model") {
    using formats::TerrainPlacement;
    const auto items = items_of({1, 0, 9, 2, 3});
    const auto models = item_models_of({{"", 0.0F}, {"cup.gr2", 5.0F}, {"key.gr2", 2.0F}, {"", 0.0F}});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const std::vector<formats::Vec3> cube{{-1, -1, -1}, {1, 1, 1}};
    const terrain::ItemTables tables{items, models, [&](std::size_t model) { return model == 1 ? &stick : &cube; }};
    const auto grid = sloping_ground();
    const auto everywhere_40 = shades({}, 40);
    constexpr float side = Terrain::block_size;

    const std::vector<TerrainPlacement> placements{
        placed_item(1, {1536, -50, 2560}, {32, 200, -16}),
        placed(1, {600, 700, 600}),
        placed_monster(1, {700, 700, 700}),
        placed_item(4, {100, 700, 100}),
        placed_item(1, {side, 700, 100}),
        placed_item(1, {-1, 700, 100}),
        placed_item(1, {200, 700, 200}, {}, 1, 0),
        placed_item(1, {300, 700, 300}, {}, 1, TerrainPlacement::Present | TerrainPlacement::Gone),
    };
    const auto made = terrain::placed_items_of(placements, block, grid, tables, everywhere_40);
    CHECK(made.refused == 0);
    CHECK(made.without_model == 0);
    REQUIRE(made.items.size() == 2);

    // At its own height, rotated by all three of its angles, at the scale of its model.
    const auto& cup = made.items[0];
    CHECK(cup.kind == 1);
    CHECK(cup.model == 1);
    CHECK(cup.position == formats::Vec3{corner + 1536, -50, corner + 2560});
    CHECK(cup.transform == model::world_transform(cup.position, {32, 200, -16}, 5.0F));
    CHECK(cup.radius == doctest::Approx(5.0).epsilon(fine));
    CHECK(cup.shade == 40);
    CHECK_FALSE(cup.factors.has_value());
    CHECK(made.items[1].kind == 4);
    CHECK(made.items[1].model == 2);
    CHECK(made.items[1].radius == doctest::Approx(2.0 * std::sqrt(3.0)).epsilon(fine));

    SUBCASE("those of all blocks are the same ones, each with the number that the scene logic has for it") {
        auto numbered = placements;
        for (std::size_t i = 0; i < numbered.size(); ++i) {
            numbered[i].id = static_cast<std::int32_t>(i) + 1;
        }
        const auto placed = terrain::placed_items_of(numbered, items, models, [](float, float) { return 0.0F; });
        const auto drawn = terrain::placed_items_of(numbered, block, grid, tables, everywhere_40);
        REQUIRE(placed.size() == 4);
        REQUIRE(drawn.items.size() == 2);
        CHECK(placed[0].object == 1);
        CHECK(placed[0].position == cup.position);
        CHECK(placed[0].transform == cup.transform);
        CHECK(placed[1].object == 4);
        CHECK(drawn.items[0].object == 1);
        CHECK(drawn.items[1].object == 4);
    }
    SUBCASE("a block has the items from its corner on, up to the next block's") {
        const auto there = terrain::placed_items_of(placements, block + 1, grid, tables, everywhere_40);
        REQUIRE(there.items.size() == 1);
        CHECK(there.items[0].position == formats::Vec3{corner + side, 700, corner + 100});
        const auto before = terrain::placed_items_of(placements, block - 1, grid, tables, everywhere_40);
        REQUIRE(before.items.size() == 1);
        CHECK(before.items[0].position.x == corner - 1);
    }
    SUBCASE("one stored at the height 0 is placed 128 world units above the ground of its block") {
        const auto cover_view = terrain::placed_items_of(
            std::vector{placed_item(1, {1536, 0, 2560}, {0, 256, 0})}, block, grid, tables, everywhere_40);
        REQUIRE(cover_view.items.size() == 1);
        CHECK(cover_view.items[0].position == formats::Vec3{corner + 1536, 393, corner + 2560});
        CHECK(cover_view.items[0].transform ==
              model::world_transform({corner + 1536, 393, corner + 2560}, {0, 256, 0}, 5.0F));
    }
    SUBCASE("but for the two of the list that the game makes with no flags") {
        data::ItemTable many;
        many.items.assign(0x395, items.item(1));
        const terrain::ItemTables of_many{many, models, [&](std::size_t) { return &stick; }};
        const auto heights = [&](std::int32_t number, std::int32_t id) {
            const auto placed = terrain::placed_items_of(std::vector{placed_item(number, {1536, 0, 2560}, {}, id)},
                                                         block, grid, of_many, everywhere_40);
            REQUIRE(placed.items.size() == 1);
            return placed.items[0].position.y;
        };
        CHECK(heights(0xD4, 0x158) == 0.0F);
        CHECK(heights(0x395, 700) == 0.0F);
        CHECK(heights(0xD4, 700) == 393.0F);
        CHECK(heights(0x395, 0x158) == 393.0F);
        CHECK(heights(0xD5, 0x158) == 393.0F);
        CHECK(heights(0x395, 701) == 393.0F);
    }
    SUBCASE("those the game's tables lack are refused, and those with nothing to draw skipped") {
        std::vector<std::size_t> asked;
        const terrain::ItemTables missing{items, models, [&](std::size_t model) -> const std::vector<formats::Vec3>* {
                                              asked.push_back(model);
                                              return model == 2 ? &cube : nullptr;
                                          }};
        const auto counted = terrain::placed_items_of(
            std::vector{placed_item(0, {}), placed_item(-3, {}), placed_item(6, {}), placed_item(70000, {}),
                        placed_item(3, {}), placed_item(2, {}), placed_item(5, {}), placed_item(1, {}),
                        placed_item(4, {})},
            block, grid, missing, everywhere_40);
        CHECK(counted.refused == 5);
        CHECK(counted.without_model == 3);
        REQUIRE(counted.items.size() == 1);
        CHECK(counted.items[0].kind == 4);
        CHECK(asked == std::vector<std::size_t>{1, 2});
    }
    SUBCASE("a model with no vertices to measure has a bounding sphere of 128 world units at the item's position") {
        const std::vector<formats::Vec3> nothing;
        const terrain::ItemTables unmeasured{items, models, [&](std::size_t) { return &nothing; }};
        const auto sphere = terrain::placed_items_of(std::vector{placed_item(1, {100, 700, 100})}, block, grid,
                                                     unmeasured, everywhere_40);
        REQUIRE(sphere.items.size() == 1);
        CHECK(sphere.items[0].centre == sphere.items[0].position);
        CHECK(sphere.items[0].radius == 128.0F);
    }
    SUBCASE("the shade is the one under the centre of the item's bounding sphere") {
        const auto under_the_sphere =
            terrain::placed_items_of(std::vector{placed_item(1, {4095, 700, 8192})}, block, grid, tables,
                                     shades({{{128 + 3, 128 + 8}, 40}, {{128 + 4, 128 + 8}, 200}}, 40));
        REQUIRE(under_the_sphere.items.size() == 1);
        CHECK(under_the_sphere.items[0].shade == 120);
    }
}

TEST_CASE("the large bush of kind 17 has a bounding sphere of twice the larger of its kind's radius and height") {
    std::vector<KindOf> seventeen(17, KindOf{1});
    seventeen[16] = {1, formats::PropRecord::Sized, 100.0F, 300.0F};
    seventeen[15] = {1, formats::PropRecord::Sized, 100.0F, 300.0F};
    const auto models = models_of({{"", 1.0F}, {"bush.grn", 2.0F}});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const auto bounds_vertices = [&](std::size_t) { return &stick; };
    const auto grid = sloping_ground();
    const auto no_shade = shades({}, 0);

    const auto bushes = terrain::scenery_of(std::vector{prop(17, {100, 50, 100}, {}, 3.0F), prop(16, {100, 50, 100})},
                                            block, grid, {kinds_of(seventeen), models, bounds_vertices}, no_shade);
    REQUIRE(bushes.props.size() == 2);
    CHECK(bushes.props[0].radius == 600.0F);
    // Its centre is still the one computed from the vertices.
    CHECK(bushes.props[0].centre.x - bushes.props[0].position.x == doctest::Approx(6.0).epsilon(fine));
    CHECK(bushes.props[1].radius == doctest::Approx(2.0).epsilon(fine));

    seventeen[16] = {1, formats::PropRecord::Sized, 700.0F, 300.0F};
    CHECK(terrain::scenery_of(std::vector{prop(17, {100, 50, 100})}, block, grid,
                              {kinds_of(seventeen), models, bounds_vertices}, no_shade)
              .props.at(0)
              .radius == 1400.0F);
    seventeen[16] = {1, 0, 700.0F, 300.0F};
    CHECK(terrain::scenery_of(std::vector{prop(17, {100, 50, 100})}, block, grid,
                              {kinds_of(seventeen), models, bounds_vertices}, no_shade)
              .props.at(0)
              .radius == 1024.0F);

    seventeen[16] = {1, formats::PropRecord::Sized, 100.0F, 300.0F};
    const auto placed_bushes =
        terrain::placed_scenery_of(std::vector{placed(17, {100, 50, 100}), placed(16, {100, 50, 100})}, block, grid,
                                   {kinds_of(seventeen), models, bounds_vertices}, no_shade);
    REQUIRE(placed_bushes.props.size() == 2);
    CHECK(placed_bushes.props[0].radius == 600.0F);
    CHECK(placed_bushes.props[1].radius == doctest::Approx(2.0).epsilon(fine));
}

TEST_CASE("the Steam release widens a tree by nine tenths of its scale and halves the props of one place") {
    const auto kinds = kinds_of(std::vector<KindOf>(18, KindOf{1}));
    const auto models = models_of({{"", 1.0F}, {"tree.grn", 2.0F}});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const terrain::SceneryTables tables{kinds, models, [&](std::size_t) { return &stick; }};
    const auto grid = sloping_ground();
    const auto no_shade = shades({}, 0);

    // Kinds 16 and 18 are trees, and 17 is not.
    const std::vector objects{prop(16, {100, 50, 100}, {}, 2.0F), prop(17, {100, 50, 100}, {}, 2.0F),
                              prop(18, {100, 50, 100}, {}, 1.0F)};
    const auto steam = terrain::scenery_of(objects, block, grid, tables, no_shade, terrain::steam_rules);
    REQUIRE(steam.props.size() == 3);
    CHECK(steam.props[0].widening == doctest::Approx(1.8));
    CHECK(steam.props[1].widening == 1.0F);
    CHECK(steam.props[2].widening == 1.0F);
    for (const auto& made : terrain::scenery_of(objects, block, grid, tables, no_shade).props) {
        CHECK(made.widening == 1.0F);
    }

    constexpr std::size_t block_of_the_place = 182;
    const formats::Vec3 inside{844800, 50, 1548288};
    const formats::Vec3 outside{844801, 50, 1548288};
    const std::vector there{TerrainObject{TerrainObject::Kind::Prop, 16, inside, {}, 3.0F, false},
                            TerrainObject{TerrainObject::Kind::Prop, 16, outside, {}, 3.0F, false}};
    const auto halved = terrain::scenery_of(there, block_of_the_place, grid, tables, no_shade, terrain::steam_rules);
    REQUIRE(halved.props.size() == 2);
    CHECK(halved.props[0].transform == model::world_transform(inside, {}, 1.0F));
    CHECK(halved.props[0].widening == 1.0F);
    CHECK(halved.props[1].transform == model::world_transform(outside, {}, 6.0F));
    CHECK(halved.props[1].widening == doctest::Approx(2.7));
    CHECK(terrain::scenery_of(there, block_of_the_place, grid, tables, no_shade).props.at(0).transform ==
          model::world_transform(inside, {}, 6.0F));
}

TEST_CASE("a prop fades out over the 6144 world units before its fade end, 2048 short of the view distance") {
    const auto draw_distance = terrain::prop_draw_distance(71680.0F);
    CHECK(draw_distance.fade_start == 63488.0F);
    CHECK(draw_distance.fade_end == 69632.0F);
    CHECK(terrain::prop_draw_distance(106496.0F).fade_end == 104448.0F);
}

namespace {

TerrainObject sprite(std::int16_t kind, formats::Vec3 from_the_corner, float scale = 1.0F) {
    return {TerrainObject::Kind::Sprite, kind,
            {corner + from_the_corner.x, from_the_corner.y, corner + from_the_corner.z}, {}, scale, false};
}

// Kind 1 is 100 wide with an image twice as high as wide, kind 2 is 40 wide with a square
// image, and the image of kind 3 cannot be had.
const std::vector<data::SpriteKind> sprite_kinds{
    {"", 0.0F, 0.0F}, {"grass.al8", 100.0F, 0.5F}, {"flower.al8", 40.0F, 1.0F}, {"gone.al8", 10.0F, 0.0F}};

terrain::CoverTables cover_tables() {
    return {sprite_kinds, [](std::size_t kind) -> std::optional<std::uint32_t> {
                if (kind == 1) {
                    return 2;
                }
                return kind == 2 ? std::optional<std::uint32_t>(1) : std::nullopt;
            }};
}

} // namespace

TEST_CASE("the ground cover of a block is its sprites, as wide as their kind at their scale and as high as their "
          "texture's aspect ratio makes them") {
    const auto grid = sloping_ground();
    const auto everywhere_40 = shades({}, 40);
    const std::vector<TerrainObject> objects{
        sprite(1, {1536, 0, 2560}, 1.5F),
        prop(1, {100, 0, 100}),
        sprite(2, {5000, 700, 6000}),
        sprite(2, {5000, 0, 6000}, 0.5F),
    };
    const auto cover =
        terrain::cover_of(objects, block, grid, cover_tables(), everywhere_40, terrain::collectors_rules);
    CHECK(cover.refused == 0);
    CHECK(cover.without_texture == 0);
    REQUIRE(cover.sprites.size() == 3);

    const auto& grass = cover.sprites[0];
    CHECK(grass.kind == 1);
    CHECK(grass.width == 150.0F);
    CHECK(grass.height == 300.0F);
    // The ground is 15 + 250 high there, and the sprite's centre is half its height above it.
    CHECK(grass.position.x == corner + 1536.0F);
    CHECK(grass.position.z == corner + 2560.0F);
    CHECK(grass.position.y == doctest::Approx(265.0 + 150.0).epsilon(1e-5));
    CHECK(grass.shade == 40);
    CHECK(!grass.mirrored);

    SUBCASE("a sprite with a height of its own keeps it") {
        const auto& raised = cover.sprites[1];
        CHECK(raised.kind == 2);
        CHECK(raised.width == 40.0F);
        CHECK(raised.height == 40.0F);
        CHECK(raised.position == formats::Vec3{corner + 5000.0F, 700.0F, corner + 6000.0F});
    }
    SUBCASE("and one without is placed on the ground, however small") {
        const auto& small = cover.sprites[2];
        CHECK(small.width == 20.0F);
        CHECK(small.height == 20.0F);
        const double ground = 5000.0 / 1024.0 * 10.0 + 6000.0 / 1024.0 * 100.0;
        CHECK(small.position.y == doctest::Approx(ground + 10.0).epsilon(1e-5));
    }
    SUBCASE("it is in the shade of the ground under it") {
        // The first sprite is placed between these four points, 128 cells from the overworld's corner.
        const auto shaded = shades({{{129, 130}, 200}, {{130, 130}, 200}, {{129, 131}, 200}, {{130, 131}, 200}}, 40);
        const auto in_shade =
            terrain::cover_of(objects, block, grid, cover_tables(), shaded, terrain::collectors_rules);
        REQUIRE(in_shade.sprites.size() == 3);
        CHECK(in_shade.sprites[0].shade == terrain::shade_under(shaded, corner + 1536.0F, corner + 2560.0F));
        CHECK(in_shade.sprites[0].shade > 40);
        CHECK(in_shade.sprites[1].shade == 40);
    }
}

TEST_CASE("a sprite of a kind the game does not have is refused, and one whose image cannot be had is skipped") {
    const auto grid = sloping_ground();
    const std::vector<TerrainObject> objects{
        sprite(-1, {100, 0, 100}),
        sprite(4, {200, 0, 200}),
        sprite(3, {300, 0, 300}),
        sprite(3, {400, 0, 400}),
        sprite(2, {500, 0, 500}),
    };
    const auto cover =
        terrain::cover_of(objects, block, grid, cover_tables(), shades({}, 255), terrain::collectors_rules);
    CHECK(cover.refused == 2);
    CHECK(cover.without_texture == 2);
    REQUIRE(cover.sprites.size() == 1);
    CHECK(cover.sprites[0].kind == 2);
    // The refused sprites take no slot in the cell, so this one is not mirrored.
    CHECK(!cover.sprites[0].mirrored);
}

TEST_CASE("every second sprite of one of the game's cover cells is mirrored, in the order of the file") {
    const auto grid = sloping_ground();
    const float square = terrain::Cover::cell_size;
    const std::vector<TerrainObject> objects{
        sprite(1, {10, 0, 10}),
        sprite(2, {square - 1, 0, square - 1}),
        sprite(1, {square, 0, 10}),
        sprite(1, {20, 0, 20}),
        sprite(1, {10, 0, square}),
        sprite(1, {square + 10, 0, 20}),
        sprite(1, {30, 0, 30}),
        sprite(1, {40, 0, square + 40}),
    };
    const auto cover =
        terrain::cover_of(objects, block, grid, cover_tables(), shades({}, 255), terrain::collectors_rules);
    REQUIRE(cover.sprites.size() == objects.size());
    const std::vector<bool> expected{false, true, false, false, false, true, true, true};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CAPTURE(i);
        CHECK(cover.sprites[i].mirrored == expected[i]);
    }
}

TEST_CASE("a cover cell holds as many sprites as the release lets it, and the game refuses the rest") {
    const auto grid = sloping_ground();
    std::vector<TerrainObject> objects;
    for (int i = 0; i < 120; ++i) {
        objects.push_back(sprite(1, {static_cast<float>(i * 30), 0, 50}));
    }
    // One in the cell beside it, which is not full.
    objects.push_back(sprite(2, {terrain::Cover::cell_size + 50, 0, 50}));

    const auto in_the_edition =
        terrain::cover_of(objects, block, grid, cover_tables(), shades({}, 255), terrain::collectors_rules);
    CHECK(terrain::collectors_rules.cover_per_cell == 49);
    CHECK(in_the_edition.sprites.size() == 50);
    CHECK(in_the_edition.refused == 71);
    CHECK(in_the_edition.sprites[48].position.x == corner + 48.0F * 30.0F);
    CHECK(in_the_edition.sprites[49].kind == 2);

    const auto on_steam =
        terrain::cover_of(objects, block, grid, cover_tables(), shades({}, 255), terrain::steam_rules);
    CHECK(terrain::steam_rules.cover_per_cell == 100);
    CHECK(on_steam.sprites.size() == 101);
    CHECK(on_steam.refused == 20);
}

TEST_CASE("cover_phase_lead advances by one for every 12 world units along x and z together, modulo a turn of 1024") {
    using terrain::cover_phase_lead;
    CHECK(cover_phase_lead({0, 0, 0}) == 0.0F);
    CHECK(cover_phase_lead({11.9F, 500, 0}) == 0.0F);
    CHECK(cover_phase_lead({12, 0, 0}) == 1.0F);
    CHECK(cover_phase_lead({6, 0, 6}) == 1.0F);
    CHECK(cover_phase_lead({100, 0, 140}) == 20.0F);
    CHECK(cover_phase_lead({12.0F * 1023.0F, 0, 0}) == 1023.0F);
    CHECK(cover_phase_lead({12.0F * 1024.0F, 0, 0}) == 0.0F);
    CHECK(cover_phase_lead({12.0F * 1024.0F, 0, 12.0F * 1030.0F}) == 6.0F);
    // The centre of the overworld: 174,762 steps.
    CHECK(cover_phase_lead({1048576.0F, 0, 1048576.0F}) == 682.0F);
}

TEST_CASE("the ground cover's fade starts at 0.66 of the view distance and ends at 0.85 of it") {
    const auto draw_distance = terrain::cover_draw_distance(1000.0F);
    CHECK(draw_distance.fade_start == doctest::Approx(660.0));
    CHECK(draw_distance.fade_end == doctest::Approx(850.0));

    using terrain::cover_opacity;
    const terrain::CoverDrawDistance even{1000.0F, 1510.0F};
    CHECK(cover_opacity(even, 0.0F) == 255);
    CHECK(cover_opacity(even, 1000.0F) == 255);
    // Every two units of distance lower the opacity by 1 of 255. A partial step does not count.
    CHECK(cover_opacity(even, 1001.9F) == 255);
    CHECK(cover_opacity(even, 1002.1F) == 254);
    CHECK(cover_opacity(even, 1255.0F) == 128);
    CHECK(cover_opacity(even, 1507.9F) == 2);
    CHECK(cover_opacity(even, 1509.9F) == 1);
    CHECK(cover_opacity(even, 1510.0F) == 0);
    CHECK(cover_opacity(even, 1512.0F) == 0);
    CHECK(cover_opacity(even, 1.0e9F) == 0);
    // With a view distance of zero every sprite is fully faded, wherever it is.
    CHECK(cover_opacity(terrain::cover_draw_distance(0.0F), 5.0F) == 0);
}

TEST_CASE("the wind in the ground cover sways it by the release's amplitude, an eighth more or less with the gust") {
    using terrain::cover_sway_at;
    CHECK(terrain::cover_wind.gust == 95.75);
    CHECK(terrain::cover_wind.calm == 1.25);
    CHECK(terrain::cover_wind.quickening == 0.35);
    CHECK(terrain::collectors_rules.cover_sway == 256.0F);
    CHECK(terrain::steam_rules.cover_sway == 128.0F);

    CHECK(cover_sway_at(terrain::collectors_rules, 0.0) == terrain::CoverSway{256.0F, 0.0F});
    CHECK(cover_sway_at(terrain::steam_rules, 0.0) == terrain::CoverSway{128.0F, 0.0F});
    // A quarter of the gust's turn, and three.
    const double quarter = 256.0 / terrain::cover_wind.gust;
    CHECK(cover_sway_at(terrain::collectors_rules, quarter).amplitude == doctest::Approx(288.0));
    CHECK(cover_sway_at(terrain::collectors_rules, 3.0 * quarter).amplitude == doctest::Approx(224.0));
    CHECK(cover_sway_at(terrain::steam_rules, quarter).amplitude == doctest::Approx(144.0));
    for (const double seconds : {0.4, 3.0, 17.5}) {
        CAPTURE(seconds);
        const auto wind = model::wind_at(terrain::cover_wind, seconds);
        const auto sway = cover_sway_at(terrain::steam_rules, seconds);
        CHECK(sway.phase == wind.phase);
        CHECK(sway.amplitude == doctest::Approx(128.0 * (1.0 + 0.125 * double{wind.gust})));
    }
}
