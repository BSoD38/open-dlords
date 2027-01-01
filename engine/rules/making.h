#pragma once

#include "engine/data/character.h"
#include "engine/data/character_rules.h"
#include "engine/data/item_table.h"
#include "engine/data/look.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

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
    data::Look look{};
    bool is_right_handed = false;
    // The points that the player has left. Without them Steam rolls them, and the Collector's Edition gives 10,000.
    std::optional<std::int32_t> points{};
    // How many times the player has raised each attribute, and in the Collector's Edition the level of each skill that
    // it has bought.
    std::array<std::uint8_t, data::attribute_count> put_in{};
    std::map<std::uint8_t, std::int32_t> skills{};

    bool operator==(const Choice&) const = default;
};

// How many hair styles this race and sex is offered (1.5C `004da510`, Steam `004f6620`). A race with 0 has no hair
// colours to choose from either.
std::uint8_t hair_styles_of(std::uint8_t race, bool is_female);
// What a new character of this race and sex looks like until the player picks something else (1.5C `004d7f10`, Steam
// `004f3db0`).
data::Look first_look(std::uint8_t race, bool is_female);

// The heraldries that a character can choose from, in increasing order, without those it has (1.5C `004d8840`, Steam
// `004f4a10`). Rank 0 is the offer for a new character, 1 and 2 are the offers of the quests.
std::vector<std::uint8_t> offered_heraldries(const data::Character& character, int rank);

// The points that a new character of the Steam version gets for its attributes (`004f6620`): two rolls of 3 to 6, plus
// a third such roll one time in twenty.
std::int32_t rolled_attribute_points(std::minstd_rand& random);

// Creates a player as either release does, with no points spent but those that `choice` has spent. The player gets the
// common kit and the class kit, and equips what can be worn (1.5C `004d7f10` and `0050a0c0`, Steam `004f3db0` and
// `0052d040`). The Steam version also fills the quick slots from the kits. Throws std::out_of_range for a race that
// does not exist.
data::Character new_character(const data::CharacterRules& rules, const data::ItemTable& items, bool steam_version,
                              const Choice& choice, std::minstd_rand& random);
// The same without the class kit, which the Collector's Edition gives once the character starts to play.
data::Character unfinished_character(const data::CharacterRules& rules, const data::ItemTable& items,
                                     bool steam_version, const Choice& choice, std::minstd_rand& random);

} // namespace odl::rules
