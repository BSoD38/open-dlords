#include "engine/level/items.h"

#include "engine/model/world_transform.h"

#include <algorithm>
#include <array>

namespace odl::level {

namespace {

// The emitter that the game gives an item when it puts it in the world, chosen by the item's model or id (1.5C
// `0050e1b0`, Steam `00531a40`): stars over small, important items such as keys, rings and gems, and smoke over one
// crystal.
std::optional<data::PropEmitterSetup> emitter_of(std::uint16_t item, std::size_t model) {
    constexpr std::array<std::size_t, 13> with_blue_stars{12, 17, 21, 22, 23, 26, 54, 55, 64, 134, 137, 139, 141};
    constexpr data::PropEmitterSetup other_stars{blue_stars.kind, 1.0F, {{120}}};
    if (std::ranges::binary_search(with_blue_stars, model) || item == 546 || item == 566) {
        return item == 262 ? std::nullopt : std::optional(blue_stars);
    }
    if (model == 146) {
        return smoke_of_an_item;
    }
    return model == 348 ? std::optional(other_stars) : std::nullopt;
}

} // namespace

std::optional<CarriedEmitter> carried_emitter(const GroundItem& item) {
    if (!item.emitter) {
        return std::nullopt;
    }
    return CarriedEmitter{item.position + formats::Vec3{0.0F, item_emitter_height, 0.0F}, *item.emitter};
}

GroundItemResult ground_item(std::int32_t item, const formats::Vec3& position, const formats::Vec3& angles,
                             const data::ItemTable& items, const data::ItemModelTable& models) {
    if (item <= 0 || static_cast<std::size_t>(item) > items.count()) {
        return {std::nullopt, GroundItemResult::Refused::NoSuchItem};
    }
    const auto number = static_cast<std::uint16_t>(item);
    const std::size_t model = items.item(number).world_model;
    if (model >= models.models.size()) {
        return {std::nullopt, GroundItemResult::Refused::NoSuchItem};
    }
    const auto* entry = models.find(model);
    if (entry == nullptr) {
        return {std::nullopt, GroundItemResult::Refused::NothingToDraw};
    }
    return {GroundItem{number, model, position, angles, model::world_transform(position, angles, entry->scale),
                       emitter_of(number, model)},
            {}};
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
                         const data::ItemModelTable& models) {
    PlacedItems placed;
    std::uint32_t object_number = 0;
    for (const auto& object : objects.objects) {
        ++object_number;
        if (object.kind != formats::LevelObjects::Kind::Item) {
            continue;
        }
        const auto made = ground_item(object.number, object.position, object.angles, items, models);
        if (made.item) {
            placed.items.push_back(*made.item);
            placed.items.back().object = object_number;
            if (auto& emitter = placed.items.back().emitter; !emitter && (object.options[0] & item_smokes) != 0) {
                emitter = smoke_of_an_item;
            }
        } else if (made.refused == GroundItemResult::Refused::NothingToDraw) {
            ++placed.without_model;
        } else {
            ++placed.refused;
        }
    }
    return placed;
}

} // namespace odl::level
