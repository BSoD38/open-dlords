#pragma once

#include "engine/data/character.h"
#include "engine/data/character_rules.h"

#include <cstdint>
#include <random>
#include <string>

namespace odl::rules {

// What a player chooses of a new member.
struct Choice {
    std::string name;
    std::uint8_t race = 0;
    bool woman = false;
    // 1 to 4: Fighter, Mage, Adept, Rogue.
    std::uint8_t first_class = 1;
    // One of the first five.
    std::uint8_t heraldry = 0;
};

// A member as either release makes it, with nothing spent and nothing carried (1.5C `004d7f10`,
// Steam `004f3db0`). Throws std::out_of_range for a race that there is not.
data::Character new_character(const data::CharacterRules& rules, bool steam_release, const Choice& choice,
                              std::minstd_rand& random);

} // namespace odl::rules
