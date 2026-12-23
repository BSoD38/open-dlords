#include "odl/level/props.h"

#include "odl/model/placement.h"

namespace odl::level {

PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models) {
    PlacedProps placed;
    for (const auto& object : objects.objects) {
        if (object.kind != formats::LevelObjects::Kind::Prop) {
            continue;
        }
        if (object.number == 0 || object.number > kinds.count()) {
            ++placed.refused;
            continue;
        }
        const auto kind = formats::PropRecord::parse(kinds.record(object.number));
        if (kind.model <= 0) {
            ++placed.without_model;
            continue;
        }
        const auto number = static_cast<std::size_t>(kind.model);
        if (number >= models.models.size() || models.models[number].file.empty()) {
            ++placed.refused;
            continue;
        }
        placed.props.push_back({object.number, number,
                                model::placement(object.position, object.angles, models.models[number].scale),
                                object.options[0] != 0});
    }
    return placed;
}

} // namespace odl::level
