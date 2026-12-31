#pragma once

#include "engine/data/character.h"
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
class GroundItems {
public:
    struct Item {
        // Unique id of the item while it lies there.
        std::uint32_t id = 0;
        level::GroundItem ground_item;
        // Empty for an item that never disappears.
        std::optional<float> seconds_left{};
        // Empty for an item that is made as its record says.
        std::optional<data::ItemMake> make{};
        // It was shot or thrown, and lies where the world stopped it. It is not saved.
        bool flew = false;
        // See `data::LevelState::Dropped`.
        std::uint32_t held_by = 0;
        // See `data::SegmentState::PlacedItem`, which it is saved as.
        std::optional<std::int32_t> slot{};
        // The item as its owner carried it: one that comes from the pack, or an unidentified find of the Steam version.
        // Empty for any other, whose amount is drawn once the player picks it up.
        std::optional<data::Character::Carried> carried{};
    };

    // Adds the items that the level or overworld has from the start, except those already taken.
    void place(std::span<const level::GroundItem> items);
    // Gives the item its `id`.
    void drop(Item item);
    std::optional<Item> take(std::uint32_t id);
    // Removes the items that the prop holds.
    void take_from_prop(std::uint32_t object);
    void put_in_slot(std::int32_t slot, const level::GroundItem& item);
    void take_from_slot(std::int32_t slot);
    // Moves an item that the level or the overworld has from the start, by its object number, and turns it if it goes
    // round in a circle. False when no such item lies there.
    bool put(std::uint32_t object, const formats::Vec3& position, const data::SegmentState::Circle* circle);
    // Removes the items that disappear. `player` is the position of the player.
    void pass_time(float seconds, const std::optional<formats::Vec3>& player, const data::ItemTable& items);

    std::span<const Item> all() const { return items_; }
    const Item* find(std::uint32_t id) const;
    // Changes whenever an item is added or removed.
    std::uint32_t changes() const { return changes_; }

    // Saving and restoring. Call `resume` before `place`.
    void put_into(data::LevelState& state) const;
    void resume(const data::LevelState& state, const data::ItemTable& items, const data::ItemModelTable& models);

private:
    std::vector<Item> items_;
    std::vector<std::uint32_t> taken_;
    std::uint32_t next_id_ = 1;
    std::uint32_t changes_ = 0;
};

} // namespace odl::simulation
