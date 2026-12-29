#pragma once

#include "engine/data/item_make.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/segment_state.h"
#include "engine/formats/vec3.h"
#include "engine/level/items.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace odl::simulation {

// The items that lie in a level or on the overworld: docs/systems/treasure.md.
class LyingItems {
public:
    struct Item {
        // Its own, for as long as it lies there.
        std::uint32_t id = 0;
        level::LyingItem lying;
        // Nothing for one that stays.
        std::optional<float> seconds_left{};
        // Nothing for one that is made as its record says.
        std::optional<data::ItemMake> make{};
    };

    // Those that the level or the overworld has from the start, but for what somebody has taken.
    void place(std::span<const level::LyingItem> items);
    void drop(const level::LyingItem& item, std::optional<float> seconds_left,
              std::optional<data::ItemMake> make = std::nullopt);
    std::optional<Item> take(std::uint32_t id);
    // Has those go whose time is over. `member` is where the party is.
    void pass_time(float seconds, const std::optional<formats::Vec3>& member, const data::ItemTable& items);

    std::span<const Item> all() const { return items_; }
    const Item* find(std::uint32_t id) const;
    // Another number whenever one has come or gone.
    std::uint32_t changes() const { return changes_; }

    // What a saved game has of them. It has to be told before they are placed.
    void put_into(data::LevelState& state) const;
    void resume(const data::LevelState& state, const data::ItemTable& items, const data::ItemModelTable& models);

private:
    std::vector<Item> items_;
    std::vector<std::uint32_t> taken_;
    std::uint32_t next_id_ = 1;
    std::uint32_t changes_ = 0;
};

} // namespace odl::simulation
