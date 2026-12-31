#include "engine/simulation/lying_items.h"

#include "engine/model/world_transform.h"

#include <algorithm>
#include <utility>

namespace odl::simulation {

void LyingItems::place(std::span<const level::LyingItem> items) {
    for (const auto& item : items) {
        if (item.object == 0 || std::ranges::find(taken_, item.object) == taken_.end()) {
            items_.push_back({next_id_++, item});
        }
    }
    ++changes_;
}

void LyingItems::drop(const level::LyingItem& item, std::optional<float> seconds_left,
                      std::optional<data::ItemMake> make, bool flew, std::uint32_t held_by) {
    items_.push_back({next_id_++, item, seconds_left, std::move(make), flew, held_by});
    ++changes_;
}

void LyingItems::take_from_prop(std::uint32_t object) {
    std::erase_if(items_, [&](const Item& item) { return item.held_by == object && object != 0; });
    ++changes_;
}

void LyingItems::put_in_slot(std::int32_t slot, const level::LyingItem& item) {
    items_.push_back({.id = next_id_++, .lying = item, .slot = slot});
    ++changes_;
}

void LyingItems::take_from_slot(std::int32_t slot) {
    std::erase_if(items_, [&](const Item& item) { return item.slot == slot; });
    ++changes_;
}

const LyingItems::Item* LyingItems::find(std::uint32_t id) const {
    const auto found = std::ranges::find(items_, id, &Item::id);
    return found != items_.end() ? &*found : nullptr;
}

std::optional<LyingItems::Item> LyingItems::take(std::uint32_t id) {
    const auto found = std::ranges::find(items_, id, &Item::id);
    if (found == items_.end()) {
        return std::nullopt;
    }
    auto item = std::move(*found);
    items_.erase(found);
    if (item.lying.object != 0) {
        taken_.push_back(item.lying.object);
    }
    ++changes_;
    return item;
}

bool LyingItems::put(std::uint32_t object, const formats::Vec3& position, const data::SegmentState::Circle* circle) {
    const auto found =
        std::ranges::find_if(items_, [&](const Item& item) { return object != 0 && item.lying.object == object; });
    if (found == items_.end()) {
        return false;
    }
    auto& item = found->lying;
    if (circle != nullptr) {
        item.angles = {circle->tilt(), circle->angle, item.angles.z};
    }
    item.position = position;
    item.transform = model::put_at(item.transform, position, item.angles);
    return true;
}

// 1.5C `0053cda0`, Steam `00570170`.
void LyingItems::pass_time(float seconds, const std::optional<formats::Vec3>& member, const data::ItemTable& items) {
    constexpr float nearby = 2048.0F;
    constexpr float far_away = 18432.0F;
    const auto gone = std::erase_if(items_, [&](Item& item) {
        if (!item.seconds_left) {
            return false;
        }
        *item.seconds_left = std::max(*item.seconds_left - seconds, 0.0F);
        const float apart = member ? length(item.lying.position - *member) : far_away;
        const bool waits = apart <= nearby && !item.flew &&
                           !items.item(item.lying.item).has(data::ItemRecord::CannotBePickedUp);
        return apart >= far_away || (*item.seconds_left <= 0.0F && !waits);
    });
    changes_ += gone > 0 ? 1 : 0;
}

void LyingItems::put_into(data::LevelState& state) const {
    state.taken = taken_;
    for (const auto& [id, lying, seconds_left, make, flew, held_by, slot] : items_) {
        if (lying.object == 0 && !flew && !slot) {
            state.dropped.push_back({lying.item, lying.position, lying.angles, seconds_left,
                                     lying.emitter == level::blue_stars, make, held_by});
        }
    }
}

void LyingItems::resume(const data::LevelState& state, const data::ItemTable& items,
                        const data::ItemModelTable& models) {
    taken_ = state.taken;
    for (const auto& was : state.dropped) {
        if (auto made = level::lying(was.item, was.position, was.angles, items, models).item) {
            if (was.stars) {
                made->emitter = level::blue_stars;
            }
            drop(*made, was.seconds_left, was.make, false, was.held_by);
        }
    }
}

} // namespace odl::simulation
