#pragma once

#include "engine/data/character_rules.h"

#include <cstddef>
#include <cstdint>
#include <span>

// How the Collector's Edition works its numbers out (docs/systems/character-growth.md,
// combat.md and spells.md).
namespace odl::rules::collectors {

// The total that a member has earned when it reaches a level.
int experience_of_level(int level);
int level_of(int experience);
// Points to spend, on top of those that the experience itself is.
int bonus_points_for_reaching(int level);

struct Origin {
    std::size_t race = 0;
    bool woman = false;
};

// The points that the next one of an attribute costs, from the value that it has now.
int attribute_price(const data::CharacterRules& rules, Origin origin, data::Attribute attribute, int value);
// The points that the next level of a skill costs, from the one that it has now.
int skill_price(const data::CharacterRules& rules, std::span<const std::uint8_t> classes, std::size_t skill,
                int level, int intellect);

int most_hit_points(int vitality);
int parry(int dexterity, int agility);
int blow_interval_ms(int agility);
// In percent, against a number from 0 to 99 that is not above it.
int chance_to_hit(int attack, int defence);

// A radius, a count or a duration of a spell. `surplus` is the skill less the level of the spell.
float grown(float base, float step, int surplus, float multiplier);

} // namespace odl::rules::collectors
