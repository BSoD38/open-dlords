#pragma once

#include "engine/data/character_rules.h"

#include <cstddef>
#include <cstdint>
#include <span>

// The formulas of the Collector's Edition (docs/systems/character-growth.md, combat.md and spells.md).
namespace odl::rules::collectors {

// The total experience that a player needs to reach a level.
int experience_of_level(int level);
int level_of(int experience);
// Points to spend that a level grants, in addition to the experience itself.
int bonus_points_for_reaching(int level);

struct Origin {
    std::size_t race = 0;
    bool is_female = false;
};

// The point cost of raising an attribute by one from `value`.
int attribute_price(const data::CharacterRules& rules, Origin origin, data::Attribute attribute, int value);
// The point cost of the next skill level after `level`.
int skill_price(const data::CharacterRules& rules, std::span<const std::uint8_t> classes, std::size_t skill,
                int level, int intellect);

int max_hit_points(int vitality);
int parry(int dexterity, int agility);
int attack_interval_ms(int agility);
// The chance to hit, in percent. A roll from 0 to 99 hits when it is not above this value.
int chance_to_hit(int attack, int defence);

// The radius, count or duration of a spell. `surplus` is the skill level minus the spell level.
float scaled(float base, float step, int surplus, float multiplier);

} // namespace odl::rules::collectors
