#pragma once

#include "engine/data/item_make.h"
#include "engine/data/item_table.h"

#include <array>
#include <cstdint>
#include <optional>
#include <random>

// The quality, grade and condition of items (docs/systems/treasure.md).
namespace odl::rules {

// What a rolled bonus adds to, after the six attributes: the values of `data::ItemMake::Bonus::kind`.
enum BonusKind : int {
    armour_bonus = 7,
    dodge_bonus = 8,
    strike_bonus = 9,
    critical_bonus = 10,
    delay_bonus = 11,
    damage_bonus = 12,
    power_bonus = 13,
    influence_bonus = 14,
};
// The kinds that add to a resistance, by `data::DamageType`.
inline constexpr std::array<int, 6> resistance_bonuses{15, 16, 19, 18, 17, 20};
inline int bonus_of(const std::optional<data::ItemMake>& make, int kind) { return make ? make->bonus(kind) : 0; }

// Rolls the quality of a found item. `level` is that of the lock or trap on its container, or `loot_level`.
// `difficulty` is `CombatRules::difficulty`. Empty when the item's record has a fixed quality (Steam `0045e020`).
std::optional<data::ItemMake> rolled_make(const data::ItemRecord& item, int level, float difficulty,
                                          std::minstd_rand& random);
// The `level` for rolling the items that a dead creature leaves (Steam `00571230` and `004c9300`).
int loot_level(int level_of_the_creature, std::minstd_rand& random);
// The quality of an item in a new character's starting kit, which is not random. Empty when the item's record has a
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
