#pragma once

#include "odl/data/model_table.h"
#include "odl/formats/data_tables.h"
#include "odl/formats/level_objects.h"
#include "odl/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace odl::level {

// A level's walls are measured in level units, what stands in it in the world's.
inline constexpr float world_units_per_level_unit = 16.0F;

// A prop of a level's object file as the game makes it.
struct PlacedProp {
    // Its record of D6PROP.DAT and the number of its model in the model table.
    std::uint16_t kind = 0;
    std::size_t model = 0;
    // From the axes of the model's file to where the prop stands, in the world's units from the
    // level's origin: see `model::placement`.
    model::Matrix placement = model::identity;
    // The game makes such a prop and does not draw it.
    bool hidden = false;

    bool operator==(const PlacedProp&) const = default;
};

struct PlacedProps {
    std::vector<PlacedProp> props;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props whose kind has no model, which the game makes with nothing to draw.
    std::size_t without_model = 0;
};

PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models);

} // namespace odl::level
