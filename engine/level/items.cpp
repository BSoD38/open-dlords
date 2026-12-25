#include "engine/level/items.h"

#include "engine/model/world_transform.h"

namespace odl::level {

Lying lying(std::int32_t item, const formats::Vec3& position, const formats::Vec3& angles,
            const data::ItemTable& items, const data::ItemModelTable& models) {
    if (item <= 0 || static_cast<std::size_t>(item) > items.count()) {
        return {std::nullopt, Lying::Refused::NoSuchItem};
    }
    const auto number = static_cast<std::uint16_t>(item);
    const std::size_t model = items.item(number).world_model;
    if (model >= models.models.size()) {
        return {std::nullopt, Lying::Refused::NoSuchItem};
    }
    const auto* entry = models.find(model);
    if (entry == nullptr) {
        return {std::nullopt, Lying::Refused::NothingToDraw};
    }
    return {LyingItem{number, model, position, angles, model::world_transform(position, angles, entry->scale)}, {}};
}

formats::Vec3 set_down_in_a_level(const formats::Vec3& position, std::uint32_t flags,
                                  const RestingPosition& resting_position) {
    constexpr float rest_over_the_landing = 1.0F;
    if ((flags & SetDown) == 0) {
        return position;
    }
    auto rest = resting_position(position);
    if (!rest) {
        return position;
    }
    rest->y += rest_over_the_landing;
    return rest->y <= position.y || (flags & MayRise) != 0 ? *rest : position;
}

PlacedItems placed_items(const formats::LevelObjects& objects, const data::ItemTable& items,
                         const data::ItemModelTable& models, const formats::LevelBsp& bsp) {
    const auto resting_position = resting_position_in(bsp);
    PlacedItems placed;
    for (const auto& object : objects.objects) {
        if (object.kind != formats::LevelObjects::Kind::Item) {
            continue;
        }
        const auto made = lying(object.number,
                                set_down_in_a_level(object.position, object.options[0], resting_position),
                                object.angles, items, models);
        if (made.item) {
            placed.items.push_back(*made.item);
        } else if (made.refused == Lying::Refused::NothingToDraw) {
            ++placed.without_model;
        } else {
            ++placed.refused;
        }
    }
    return placed;
}

} // namespace odl::level
