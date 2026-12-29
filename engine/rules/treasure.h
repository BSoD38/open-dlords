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

// What the records of D6TREAS.DAT yield, and what a creature leaves behind (docs/systems/treasure.md).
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

// Nothing for a record that the table does not have. `lucky` is whether the member has the heraldry that finds
// the better of two.
Treasure rolled_treasure(std::size_t record, const TreasureTables& tables, bool lucky, std::minstd_rand& random);
bool finds_better_treasure(const data::Character& member);

// The record of a prop that breaks (1.5C `0042a6f0`, Steam `00436490`).
std::size_t treasure_of_a_broken_prop(std::size_t kind, std::size_t segment, std::minstd_rand& random);

// What a creature had.
struct Belongings {
    // The first of its record: what is of the second nobody ever gets.
    std::int16_t treasure = 0;
    std::size_t body = 0;
    std::span<const std::uint16_t> worn{};
    // Of what it wears, what is attached to a bone of its body.
    std::span<const std::uint16_t> attached{};
};
// Where that goes when it dies.
struct Remains {
    std::vector<std::uint16_t> beside;
    // The Steam release leaves most of it on the body, for a member to take from there.
    std::vector<std::uint16_t> on_the_body;
};
// 1.5C `0053dd80`, Steam `00571230`.
Remains remains_of(const Belongings& had, const TreasureTables& tables, bool steam_release,
                   std::minstd_rand& random);
// What lies there once the body is gone, which in the Steam release has left it before (1.5C `0053e050`).
std::vector<std::uint16_t> left_by_a_body(const Belongings& had, const data::ItemTable& items, bool steam_release);

// How long something that a creature leaves lies there, in seconds. Nothing for what stays (1.5C `0053cc90`,
// Steam `00570060`).
std::optional<float> seconds_to_lie(const data::ItemRecord& item);

// A flag of a segment that picking an item up sets. `segment` and `object` say where it was placed: see
// `formats::SceneObjectId`.
// shortcut: trigger 2 switches random encounters on, add it with those.
struct PickupFlag {
    std::int32_t segment = 0;
    std::int32_t flag = 0;

    bool operator==(const PickupFlag&) const = default;
};
std::optional<PickupFlag> flag_of_a_pickup(const data::ItemRecord& item, std::int32_t segment, std::uint32_t object);

// How many of an item a member gets who picks it up, or how much gold (1.5C `0044be20`, Steam `0045ed20`).
// shortcut: one that has charges comes as one item; give it those once something uses them up.
std::int32_t amount_picked_up(const data::ItemRecord& item, const data::Character& member, bool steam_release,
                              std::minstd_rand& random);

} // namespace odl::rules
