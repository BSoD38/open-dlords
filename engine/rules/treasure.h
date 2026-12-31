#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

// Treasure rolls from the records of D6TREAS.DAT, and the loot of creatures (docs/systems/treasure.md).
namespace odl::rules {

struct TreasureTables {
    // D6TREAS.DAT and D6TRLIST.DAT.
    const formats::RecordTable& treasures;
    const formats::RecordTable& lists;
    const data::ItemTable& items;
};

struct Treasure {
    std::vector<std::uint16_t> items;
    std::int32_t experience = 0;
};

// Rolls a record. The result is empty for a record that the table does not have. `lucky` is whether the player has the
// heraldry that keeps the better of two rolls.
Treasure rolled_treasure(std::size_t record, const TreasureTables& tables, bool lucky, std::minstd_rand& random);
bool finds_better_treasure(const data::Character& character);

// The treasure record of a prop that breaks (1.5C `0042a6f0`, Steam `00436490`).
std::size_t treasure_of_a_broken_prop(std::size_t kind, std::size_t segment, std::minstd_rand& random);

struct LootSource {
    // The first treasure record of the creature's record. Items from the second one are never dropped.
    std::int16_t treasure = 0;
    std::size_t body_type = 0;
    std::span<const std::uint16_t> worn{};
    // The worn items that are attached to a bone of its body.
    std::span<const std::uint16_t> attached{};
    // What it carries besides: the gold of its thefts. It takes room in the pack, and falls as the treasure does.
    std::span<const std::uint16_t> carried{};
};
// Where the items go when the creature dies.
struct LootDrop {
    std::vector<std::uint16_t> dropped;
    // The Steam release leaves most items on the corpse, for a player to loot.
    std::vector<std::uint16_t> on_corpse;
    // Steam release only: what is dropped of the treasure, the only finds there that are not identified.
    std::vector<std::uint16_t> unidentified;
};
// 1.5C `0053dd80`, Steam `00571230`.
LootDrop roll_loot(const LootSource& had, const TreasureTables& tables, bool steam_version, std::minstd_rand& random);
// The items that drop once the corpse disappears (1.5C `0053e050`). The Steam release has dropped them all before
// that.
std::vector<std::uint16_t> loot_left_on_corpse(const LootSource& had, const data::ItemTable& items, bool steam_version);

// How long a corpse with no loot stays, in seconds (1.5C `0041ba50`, Steam `00427eb0`).
// shortcut: five body types should disappear as soon as they have fallen; handle them once corpses fade out.
constexpr float corpse_duration(bool steam_version) { return steam_version ? 15.0F : 5.0F; }

// How long an item that a creature drops stays on the ground, in seconds. Nothing for an item that never disappears
// (1.5C `0053cc90`, Steam `00570060`).
std::optional<float> seconds_to_lie(const data::ItemRecord& item);

// A segment state flag that picking an item up sets. `segment` and `object` say where the item was placed: see
// `formats::SceneObjectId`.
struct PickupFlag {
    std::int32_t segment = 0;
    std::int32_t flag = 0;

    bool operator==(const PickupFlag&) const = default;
};
std::optional<PickupFlag> flag_of_a_pickup(const data::ItemRecord& item, std::int32_t segment, std::uint32_t object);
// Whether picking the item up turns on the random encounters of the segment that the player is in.
bool turns_encounters_on(const data::ItemRecord& item);

// How many of an item, or how much gold, a player gets by picking it up (1.5C `0044be20`, Steam `0045ed20`).

std::int32_t amount_picked_up(const data::ItemRecord& item, const data::Character& character, bool steam_version,
                              std::minstd_rand& random);
// What Alchemy adds to that for a reagent, each time that it is picked up.
std::int32_t added_by_alchemy(const data::ItemRecord& item, const data::Character& character, bool steam_version,
                              std::minstd_rand& random);

} // namespace odl::rules
