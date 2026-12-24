#include "byte_builder.h"

#include "engine/model/placement.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/scenery.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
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
};

// A table of prop kinds numbered from 1.
formats::RecordTable kinds_of(const std::vector<KindOf>& kinds) {
    ByteBuilder table;
    table.u32(static_cast<std::uint32_t>(kinds.size())).pad_to(formats::PropRecord::size);
    for (const auto& kind : kinds) {
        ByteBuilder record;
        record.fixed_text("prop", 22).i16(kind.model).pad_to(0x20).u32(kind.flags).f32(kind.radius).f32(kind.height);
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

// How near a length of a few world units is told, measured this far from the overworld's corner.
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

TEST_CASE("a thing is lit by the shade of the grid's point under it, weighed with the eight points round it") {
    const auto around_5_5 = shades({{{4, 4}, 10}, {{5, 4}, 20}, {{6, 4}, 30}, {{4, 5}, 40}, {{5, 5}, 200},
                                    {{6, 5}, 60}, {{4, 6}, 70}, {{5, 6}, 80}, {{6, 6}, 90}},
                                   0);
    // Half its own, and a sixteenth of each of the eight: 100 + 400 / 16.
    CHECK(terrain::shade_under(around_5_5, 5.0F * 1024.0F, 5.0F * 1024.0F) == 125);

    SUBCASE("the point is the corner of lowest x and z of the cell the place is in") {
        CHECK(terrain::shade_under(around_5_5, 5.99F * 1024.0F, 5.5F * 1024.0F) == 125);
        // Round (6, 5): 8 x 60, and 20 + 30 + 200 + 80 + 90.
        CHECK(terrain::shade_under(around_5_5, 6.0F * 1024.0F, 5.99F * 1024.0F) == 56);
    }
    SUBCASE("the sum is cut to a whole number") {
        CHECK(terrain::shade_under(shades({{{2, 2}, 1}, {{3, 3}, 7}}, 0), 2500.0F, 2500.0F) == 0);
        CHECK(terrain::shade_under(shades({{{2, 2}, 1}, {{3, 3}, 8}}, 0), 2500.0F, 2500.0F) == 1);
        CHECK(terrain::shade_under(shades({}, 255), 2500.0F, 2500.0F) == 255);
    }
    SUBCASE("a point that cannot be had counts as the one in the middle") {
        CHECK(terrain::shade_under(shades({{{2, 2}, 100}}, std::nullopt), 2500.0F, 2500.0F) == 100);
        CHECK(terrain::shade_under(shades({{{2, 2}, 100}, {{1, 2}, 20}}, std::nullopt), 2500.0F, 2500.0F) == 95);
        CHECK(terrain::shade_under(shades({}, std::nullopt), 2500.0F, 2500.0F) == 0);
    }
    SUBCASE("a place outside the overworld is taken to its nearest cell") {
        CHECK(terrain::shade_under(shades({{{0, 3}, 160}}, 0), -5000.0F, 3.5F * 1024.0F) == 80);
        CHECK(terrain::shade_under(shades({{{2047, 2047}, 160}}, 0), 5.0e6F, 5.0e6F) == 80);
        CHECK(terrain::shade_under(shades({{{2047, 0}, 160}}, 0), 2047.5F * 1024.0F, -1.0F) == 80);
    }
}

TEST_CASE("the scenery of a block is its props, each of its kind's model at the scale of the model and of its own") {
    const auto kinds = kinds_of({{1}, {2}});
    const auto models = models_of({{"", 8.0F}, {"rock.grn", 2.0F}, {"tree.grn", 3.0F}});
    // A stick along the file's x, and a cube.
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
    CHECK(tree.placement == model::placement(tree.position, {}, 4.5F));
    // The ball goes round the box of the measured vertices where the prop stands.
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

    // A quarter turn about the world's upright lays the stick along z.
    const auto& turned = scenery.props[2];
    CHECK(turned.placement == model::placement(turned.position, {0, 256, 0}, 8.0F));
    CHECK(turned.centre.x - turned.position.x == doctest::Approx(0.0).epsilon(fine));
    CHECK(std::abs(turned.centre.z - turned.position.z) == doctest::Approx(8.0).epsilon(fine));
    CHECK(turned.radius == doctest::Approx(8.0).epsilon(fine));

    SUBCASE("a prop at height 0 is set on the ground, and any other keeps its height") {
        const auto on_the_ground =
            terrain::scenery_of(std::vector{prop(1, {1536, 0, 2560}), prop(1, {1536, 0.5F, 2560})}, block, grid, tables,
                                everywhere_40);
        REQUIRE(on_the_ground.props.size() == 2);
        CHECK(on_the_ground.props[0].position == formats::Vec3{corner + 1536, 265, corner + 2560});
        CHECK(on_the_ground.props[0].placement == model::placement({corner + 1536, 265, corner + 2560}, {}, 2.0F));
        CHECK(on_the_ground.props[0].centre.y == doctest::Approx(265.0F));
        CHECK(on_the_ground.props[1].position.y == 0.5F);
    }
    SUBCASE("the shade is the one under the middle of the prop's ball") {
        // The rock stands in cell (131, 136), and its ball's middle two units along x in the next.
        const auto under_the_ball =
            terrain::scenery_of(std::vector{prop(1, {4095, 700, 8192})}, block, grid, tables,
                                shades({{{128 + 3, 128 + 8}, 40}, {{128 + 4, 128 + 8}, 200}}, 40));
        REQUIRE(under_the_ball.props.size() == 1);
        CHECK(under_the_ball.props[0].shade == 120);
    }
    SUBCASE("props of kinds and models that the game does not have are refused") {
        const auto few = kinds_of({{1}, {9}, {0}});
        const auto with_a_gap = models_of({{"", 1.0F}, {"rock.grn", 1.0F}, {"", 1.0F}});
        const auto refusing = terrain::scenery_of(
            std::vector{prop(0, {}), prop(-3, {}), prop(4, {}), prop(2, {}), prop(1, {100, 0, 100})}, block, grid,
            {few, with_a_gap, tables.measured}, everywhere_40);
        CHECK(refusing.refused == 4);
        CHECK(refusing.without_model == 0);
        CHECK(refusing.props.size() == 1);

        const auto empty_file = kinds_of({{2}});
        CHECK(terrain::scenery_of(std::vector{prop(1, {})}, block, grid, {empty_file, with_a_gap, tables.measured},
                                  everywhere_40)
                  .refused == 1);
    }
    SUBCASE("props without a model, or of a model that cannot be had, are left out") {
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
    SUBCASE("a model with nothing to measure has the ball of its kind where it stands") {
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
                                              {kinds, lit, tables.measured, by_their_models}, everywhere_40);
        REQUIRE(made.props.size() == 2);
        CHECK_FALSE(made.props[0].factors.has_value());
        CHECK(made.props[1].factors == data::LightFactors{0.75F, 0.5F, 1.0F});
        CHECK_FALSE(tree.factors.has_value());

        const std::vector<std::uint16_t> both{1, 2};
        const auto all = terrain::scenery_of(std::vector{prop(1, {}), prop(2, {})}, block, grid,
                                             {kinds, lit, tables.measured, both}, everywhere_40);
        REQUIRE(all.props.size() == 2);
        CHECK(all.props[0].factors == data::LightFactors{1.5F, 0.0F, 0.25F});
        CHECK(all.props[1].factors == data::LightFactors{0.75F, 0.5F, 1.0F});
    }
}

TEST_CASE("the placed props of a block are those of the overworld's list that stand in it, made as its scenery is") {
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

    // All three of its angles turn it, and nothing but its model scales it.
    const auto& house = made.props[0];
    CHECK(house.kind == 2);
    CHECK(house.model == 2);
    CHECK(house.position == formats::Vec3{corner + 1536, -50, corner + 2560});
    CHECK(house.placement == model::placement(house.position, {32, 200, -16}, 3.0F));
    CHECK(house.placement != model::placement(house.position, {0, 200, 0}, 3.0F));
    CHECK(house.radius == doctest::Approx(3.0 * std::sqrt(3.0)).epsilon(fine));
    CHECK(house.shade == 40);
    CHECK(house.factors == data::LightFactors{1.5F, 0.0F, 0.25F});

    const auto& at_the_corner = made.props[1];
    CHECK(at_the_corner.position == formats::Vec3{corner, 700, corner});
    CHECK(at_the_corner.radius == doctest::Approx(2.0).epsilon(fine));
    CHECK_FALSE(at_the_corner.factors.has_value());
    CHECK(made.props[2].position == formats::Vec3{corner + 500, 700, corner + 500});

    SUBCASE("a block has what stands from its corner on, up to the next block's") {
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
        CHECK(on_the_ground.props[0].placement ==
              model::placement({corner + 1536, 265, corner + 2560}, {0, 256, 0}, 2.0F));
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
    SUBCASE("the shade is the one under the middle of the prop's ball") {
        const auto under_the_ball =
            terrain::placed_scenery_of(std::vector{placed(1, {4095, 700, 8192})}, block, grid, tables,
                                       shades({{{128 + 3, 128 + 8}, 40}, {{128 + 4, 128 + 8}, 200}}, 40));
        REQUIRE(under_the_ball.props.size() == 1);
        CHECK(under_the_ball.props[0].shade == 120);
    }
}

TEST_CASE("the large bush of kind 17 has a ball twice as wide as the larger of its kind's radius and height") {
    std::vector<KindOf> seventeen(17, KindOf{1});
    seventeen[16] = {1, formats::PropRecord::Sized, 100.0F, 300.0F};
    seventeen[15] = {1, formats::PropRecord::Sized, 100.0F, 300.0F};
    const auto models = models_of({{"", 1.0F}, {"bush.grn", 2.0F}});
    const std::vector<formats::Vec3> stick{{0, 0, 0}, {2, 0, 0}};
    const auto measured = [&](std::size_t) { return &stick; };
    const auto grid = sloping_ground();
    const auto no_shade = shades({}, 0);

    const auto bushes = terrain::scenery_of(std::vector{prop(17, {100, 50, 100}, {}, 3.0F), prop(16, {100, 50, 100})},
                                            block, grid, {kinds_of(seventeen), models, measured}, no_shade);
    REQUIRE(bushes.props.size() == 2);
    CHECK(bushes.props[0].radius == 600.0F);
    // Its middle is still the measured one.
    CHECK(bushes.props[0].centre.x - bushes.props[0].position.x == doctest::Approx(6.0).epsilon(fine));
    CHECK(bushes.props[1].radius == doctest::Approx(2.0).epsilon(fine));

    seventeen[16] = {1, formats::PropRecord::Sized, 700.0F, 300.0F};
    CHECK(terrain::scenery_of(std::vector{prop(17, {100, 50, 100})}, block, grid,
                              {kinds_of(seventeen), models, measured}, no_shade)
              .props.at(0)
              .radius == 1400.0F);
    seventeen[16] = {1, 0, 700.0F, 300.0F};
    CHECK(terrain::scenery_of(std::vector{prop(17, {100, 50, 100})}, block, grid,
                              {kinds_of(seventeen), models, measured}, no_shade)
              .props.at(0)
              .radius == 1024.0F);

    seventeen[16] = {1, formats::PropRecord::Sized, 100.0F, 300.0F};
    const auto placed_bushes =
        terrain::placed_scenery_of(std::vector{placed(17, {100, 50, 100}), placed(16, {100, 50, 100})}, block, grid,
                                   {kinds_of(seventeen), models, measured}, no_shade);
    REQUIRE(placed_bushes.props.size() == 2);
    CHECK(placed_bushes.props[0].radius == 600.0F);
    CHECK(placed_bushes.props[1].radius == doctest::Approx(2.0).epsilon(fine));
}

TEST_CASE("a prop fades over the 6144 world units before it is gone, 2048 short of the view's end") {
    const auto reach = terrain::prop_reach(71680.0F);
    CHECK(reach.fades_from == 63488.0F);
    CHECK(reach.gone_at == 69632.0F);
    CHECK(terrain::prop_reach(106496.0F).gone_at == 104448.0F);
}

namespace {

TerrainObject sprite(std::int16_t kind, formats::Vec3 from_the_corner, float scale = 1.0F) {
    return {TerrainObject::Kind::Sprite, kind,
            {corner + from_the_corner.x, from_the_corner.y, corner + from_the_corner.z}, {}, scale, false};
}

// Kind 1 is 100 wide with a picture twice as high as wide, kind 2 is 40 wide with a square
// picture, and the picture of kind 3 cannot be had.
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
          "picture makes them") {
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
    CHECK(cover.without_picture == 0);
    REQUIRE(cover.sprites.size() == 3);

    const auto& grass = cover.sprites[0];
    CHECK(grass.kind == 1);
    CHECK(grass.width == 150.0F);
    CHECK(grass.height == 300.0F);
    // The ground is 15 + 250 high there, and the sprite's middle is half its height above it.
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
    SUBCASE("and one without stands on the ground, however small") {
        const auto& small = cover.sprites[2];
        CHECK(small.width == 20.0F);
        CHECK(small.height == 20.0F);
        const double ground = 5000.0 / 1024.0 * 10.0 + 6000.0 / 1024.0 * 100.0;
        CHECK(small.position.y == doctest::Approx(ground + 10.0).epsilon(1e-5));
    }
    SUBCASE("it is in the shade of the ground under it") {
        // The first sprite stands between these four points, 128 cells from the overworld's corner.
        const auto shaded = shades({{{129, 130}, 200}, {{130, 130}, 200}, {{129, 131}, 200}, {{130, 131}, 200}}, 40);
        const auto in_shade =
            terrain::cover_of(objects, block, grid, cover_tables(), shaded, terrain::collectors_rules);
        REQUIRE(in_shade.sprites.size() == 3);
        CHECK(in_shade.sprites[0].shade == terrain::shade_under(shaded, corner + 1536.0F, corner + 2560.0F));
        CHECK(in_shade.sprites[0].shade > 40);
        CHECK(in_shade.sprites[1].shade == 40);
    }
}

TEST_CASE("a sprite of a kind the game does not have is refused, and one whose picture cannot be had is left out") {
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
    CHECK(cover.without_picture == 2);
    REQUIRE(cover.sprites.size() == 1);
    CHECK(cover.sprites[0].kind == 2);
    // None of the others took a place in its square before it.
    CHECK(!cover.sprites[0].mirrored);
}

TEST_CASE("every second sprite of a square of the game's is mirrored, in the order of the file") {
    const auto grid = sloping_ground();
    const float square = terrain::Cover::square;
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

TEST_CASE("a square holds as many sprites as the release lets it, and the game refuses the rest") {
    const auto grid = sloping_ground();
    std::vector<TerrainObject> objects;
    for (int i = 0; i < 120; ++i) {
        objects.push_back(sprite(1, {static_cast<float>(i * 30), 0, 50}));
    }
    // One in the square beside it, which is not full.
    objects.push_back(sprite(2, {terrain::Cover::square + 50, 0, 50}));

    const auto in_the_edition =
        terrain::cover_of(objects, block, grid, cover_tables(), shades({}, 255), terrain::collectors_rules);
    CHECK(terrain::collectors_rules.cover_in_a_square == 49);
    CHECK(in_the_edition.sprites.size() == 50);
    CHECK(in_the_edition.refused == 71);
    CHECK(in_the_edition.sprites[48].position.x == corner + 48.0F * 30.0F);
    CHECK(in_the_edition.sprites[49].kind == 2);

    const auto on_steam =
        terrain::cover_of(objects, block, grid, cover_tables(), shades({}, 255), terrain::steam_rules);
    CHECK(terrain::steam_rules.cover_in_a_square == 100);
    CHECK(on_steam.sprites.size() == 101);
    CHECK(on_steam.refused == 20);
}

TEST_CASE("cover_lead goes on by one for every 12 world units along x and z together, round a turn of 1024") {
    using terrain::cover_lead;
    CHECK(cover_lead({0, 0, 0}) == 0.0F);
    CHECK(cover_lead({11.9F, 500, 0}) == 0.0F);
    CHECK(cover_lead({12, 0, 0}) == 1.0F);
    CHECK(cover_lead({6, 0, 6}) == 1.0F);
    CHECK(cover_lead({100, 0, 140}) == 20.0F);
    CHECK(cover_lead({12.0F * 1023.0F, 0, 0}) == 1023.0F);
    CHECK(cover_lead({12.0F * 1024.0F, 0, 0}) == 0.0F);
    CHECK(cover_lead({12.0F * 1024.0F, 0, 12.0F * 1030.0F}) == 6.0F);
    // The middle of the overworld: 174,762 steps.
    CHECK(cover_lead({1048576.0F, 0, 1048576.0F}) == 682.0F);
}

TEST_CASE("the ground cover fades from 0.66 of the view's distance and is gone at 0.85 of it") {
    const auto reach = terrain::cover_reach(1000.0F);
    CHECK(reach.fades_from == doctest::Approx(660.0));
    CHECK(reach.gone_at == doctest::Approx(850.0));

    using terrain::cover_opacity;
    const terrain::CoverReach even{1000.0F, 1510.0F};
    CHECK(cover_opacity(even, 0.0F) == 255);
    CHECK(cover_opacity(even, 1000.0F) == 255);
    // Each two units take 1 of 255, and what is less than a whole step is not taken.
    CHECK(cover_opacity(even, 1001.9F) == 255);
    CHECK(cover_opacity(even, 1002.1F) == 254);
    CHECK(cover_opacity(even, 1255.0F) == 128);
    CHECK(cover_opacity(even, 1507.9F) == 2);
    CHECK(cover_opacity(even, 1509.9F) == 1);
    CHECK(cover_opacity(even, 1510.0F) == 0);
    CHECK(cover_opacity(even, 1512.0F) == 0);
    CHECK(cover_opacity(even, 1.0e9F) == 0);
    // A view without a distance has its sprites gone wherever they are.
    CHECK(cover_opacity(terrain::cover_reach(0.0F), 5.0F) == 0);
}

TEST_CASE("the wind in the ground cover sways it by the release's reach, an eighth more or less with the gust") {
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
    CHECK(cover_sway_at(terrain::collectors_rules, quarter).reach == doctest::Approx(288.0));
    CHECK(cover_sway_at(terrain::collectors_rules, 3.0 * quarter).reach == doctest::Approx(224.0));
    CHECK(cover_sway_at(terrain::steam_rules, quarter).reach == doctest::Approx(144.0));
    for (const double seconds : {0.4, 3.0, 17.5}) {
        CAPTURE(seconds);
        const auto wind = model::wind_at(terrain::cover_wind, seconds);
        const auto sway = cover_sway_at(terrain::steam_rules, seconds);
        CHECK(sway.phase == wind.phase);
        CHECK(sway.reach == doctest::Approx(128.0 * (1.0 + 0.125 * double{wind.gust})));
    }
}
