#pragma once

#include "engine/data/item_make.h"
#include "engine/data/item_table.h"

#include <cstdint>
#include <optional>
#include <random>

// How well an item is made, and what is left of it (docs/systems/treasure.md).
namespace odl::rules {

// How an item is made that somebody finds: `level` is that of the lock or the trap on what held it, or
// `level_of_remains`. Nothing for one whose record leaves nothing to roll (Steam `0045e020`).
std::optional<data::ItemMake> rolled_make(const data::ItemRecord& item, int level, std::minstd_rand& random);
// For what a creature of a level leaves (Steam `00571230` and `004c9300`).
int level_of_remains(int level_of_the_creature, std::minstd_rand& random);
// Likewise for an item that a new member is given (Steam `0052cf40`).
std::optional<data::ItemMake> make_in_a_kit(const data::ItemRecord& item);
// By how much an item counts in a fight of the Steam release, 1 at the least.
int grade_of(const data::ItemRecord& item, const std::optional<data::ItemMake>& make);

// The points of its durability that an item has left, `condition` being nothing for one that has them all.
std::int32_t condition_of(const data::ItemRecord& item, const std::optional<std::int32_t>& condition);
bool can_wear(const data::ItemRecord& item);
// 100 for one that cannot wear.
float percent_left(const data::ItemRecord& item, const std::optional<std::int32_t>& condition);
// What such a condition leaves of the rating of armour or of a shield (Steam `0041e920`).
int worn_rating(int rating, float percent_left);

} // namespace odl::rules
