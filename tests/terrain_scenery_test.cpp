#include "byte_builder.h"

#include "engine/model/placement.h"
#include "engine/terrain/scenery.h"

#include <doctest/doctest.h>

#include <cmath>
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
}

TEST_CASE("a prop fades over the 6144 world units before it is gone, 2048 short of the view's end") {
    const auto reach = terrain::prop_reach(71680.0F);
    CHECK(reach.fades_from == 63488.0F);
    CHECK(reach.gone_at == 69632.0F);
    CHECK(terrain::prop_reach(106496.0F).gone_at == 104448.0F);
}
