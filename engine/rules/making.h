#pragma once

#include "engine/data/character.h"
#include "engine/data/character_rules.h"
#include "engine/data/item_table.h"

#include <cstdint>
#include <random>
#include <string>

namespace odl::rules {

// The player's choices for a new character.
struct Choice {
    std::string name;
    std::uint8_t race = 0;
    bool is_female = false;
    // 1 to 4: Fighter, Mage, Adept, Rogue.
    std::uint8_t first_class = 1;
    // Index of one of the first five heraldries.
    std::uint8_t heraldry = 0;

    bool operator==(const Choice&) const = default;
};

// Creates a player as either release does, with no points spent. The player gets the common kit and the class kit, and
// equips what can be worn (1.5C `004d7f10` and `0050a0c0`, Steam `004f3db0` and `0052d040`). The Steam version also
// fills the quick slots from the kits. Throws std::out_of_range for a race that does not exist.
data::Character new_character(const data::CharacterRules& rules, const data::ItemTable& items, bool steam_version,
                              const Choice& choice, std::minstd_rand& random);

} // namespace odl::rules
