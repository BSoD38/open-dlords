#pragma once

#include "engine/data/character_rules.h"

#include <cstddef>
#include <cstdint>
#include <span>

// The formulas of the Steam release (docs/systems/character-growth.md and spells.md).
namespace odl::rules::steam {

inline constexpr int skill_points_per_level = 3;
inline constexpr int attribute_points_per_level = 3;

// The total experience that a member needs to reach a level.
int experience_of_level(int level);
// The same total as the game's screens show it, which is higher than what is actually required.
int shown_experience_of_level(int level);
int level_of(int experience);

// The first class and the second, 0 for none.
struct Classes {
    std::uint8_t first = 0;
    std::uint8_t second = 0;
};

int max_hit_points(Classes classes, int level, int vitality);
int max_mana(Classes classes, int level, int intellect);

// The experience needed for the next level of a skill. One skill point is worth 100 skill experience.
int skill_price(const data::CharacterRules& rules, Classes classes, std::size_t skill, int level, int intellect);

// `cost` is the mana cost of the item, `spell_level` the level of the spell.
int mana_cost(int cost, int caster_level, int spell_level);

} // namespace odl::rules::steam
