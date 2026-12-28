#pragma once

#include "engine/data/character_rules.h"

#include <cstddef>
#include <cstdint>
#include <span>

// How the Steam release works its numbers out (docs/systems/character-growth.md and spells.md).
namespace odl::rules::steam {

inline constexpr int skill_points_per_level = 3;
inline constexpr int attribute_points_per_level = 3;

// The total that a member has earned when it reaches a level.
int experience_of_level(int level);
// The same as the game's own screens show it, which is more than it asks for.
int shown_experience_of_level(int level);
int level_of(int experience);

// The first class and the second, 0 for none.
struct Classes {
    std::uint8_t first = 0;
    std::uint8_t second = 0;
};

int most_hit_points(Classes classes, int level, int vitality);
int most_mana(Classes classes, int level, int intellect);

// The practice that the next level of a skill takes, of which a skill point is 100.
int skill_price(const data::CharacterRules& rules, Classes classes, std::size_t skill, int level, int intellect);

// `cost` is the item's and `spell_level` the spell's.
int mana_cost(int cost, int caster_level, int spell_level);

} // namespace odl::rules::steam
