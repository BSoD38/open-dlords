#pragma once

#include "engine/data/item_make.h"
#include "engine/data/item_table.h"

#include <cstdint>
#include <optional>
#include <random>

// The quality, grade and condition of items (docs/systems/treasure.md).
namespace odl::rules {

// Rolls the quality of a found item. `level` is that of the lock or trap on its container, or `level_of_remains`.
// `difficulty` is `CombatRules::difficulty`. Empty when the item's record has a fixed quality (Steam `0045e020`).
std::optional<data::ItemMake> rolled_make(const data::ItemRecord& item, int level, float difficulty,
                                          std::minstd_rand& random);
// The `level` for rolling the items that a dead creature leaves (Steam `00571230` and `004c9300`).
int level_of_remains(int level_of_the_creature, std::minstd_rand& random);
// The quality of an item in a new member's starting kit, which is not random. Empty when the item's record has a
// fixed quality (Steam `0052cf40`).
std::optional<data::ItemMake> make_in_a_kit(const data::ItemRecord& item);
// The item's grade for combat in the Steam release, at least 1.
int grade_of(const data::ItemRecord& item, const std::optional<data::ItemMake>& make);

// The durability points that an item has left. An empty `condition` means all of them.
std::int32_t condition_of(const data::ItemRecord& item, const std::optional<std::int32_t>& condition);
bool can_wear(const data::ItemRecord& item);
// The condition in percent of the item's durability. 100 for an item that cannot wear.
float percent_left(const data::ItemRecord& item, const std::optional<std::int32_t>& condition);
// The rating of armour or a shield, reduced by its condition (Steam `0041e920`).
int worn_rating(int rating, float percent_left);

} // namespace odl::rules
