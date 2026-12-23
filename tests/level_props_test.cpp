#include "byte_builder.h"

#include "odl/level/props.h"
#include "odl/model/placement.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>
#include <utility>

using namespace odl;
using formats::LevelObjects;
using Kind = formats::LevelObjects::Kind;

namespace {

// A table of prop kinds numbered from 1, each with the model given for it.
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
        table.models.push_back({file, scale, {}, {}, {}});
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
    CHECK(placed.props[0] == level::PlacedProp{1, 2, model::placement({160, 32, -48}, {0, 256, 0}, 5.0F), false});
    CHECK(placed.props[1] == level::PlacedProp{2, 1, model::placement({16, 0, 0}, {10, 20, 30}, 3.0F), false});
    CHECK(placed.props[2] == level::PlacedProp{2, 1, model::placement({0, 0, 0}, {}, 3.0F), true});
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
