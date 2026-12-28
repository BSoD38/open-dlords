#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"

#include <cstdint>
#include <random>

// A blow, from the roll to the harm that it does (docs/systems/combat.md).
namespace odl::rules {

// What one side brings to a blow. The two releases read different numbers of it.
struct Fighter {
    bool member = false;
    int level = 1;
    // The Collector's Edition: its strike, what a strike at it is set against first, and what it
    // adds to the harm that it does, in percent.
    int strike = 0;
    int parry = 0;
    int more_harm = 0;
    int armour = 0;
    // The Steam release. For a creature `agility` is the parry of its record, and `skill` is the one
    // with what it strikes with.
    int strength = 0;
    int dexterity = 0;
    int agility = 0;
    int skill = 0;
};

struct Weapon {
    formats::Dice harm;
    int accuracy = 0;
    // The Steam release alone, 1 at the least.
    int quality = 1;
};

struct Blow {
    enum class End : std::uint8_t { Missed, Parried, Dodged, Stopped, Hit };

    End end = End::Hit;
    // The hit points that it takes off.
    int harm = 0;

    bool operator==(const Blow&) const = default;
};

// The rules of one release.
// shortcut: the normal difficulty, and no skill, status, heraldry, shield or worn thing counts; add each
// with what gives it to a fighter.
class Fights {
public:
    explicit Fights(bool steam_release) : steam_release_(steam_release) {}

    // As it is made. The Steam release rolls its attributes, and makes it tougher by the difficulty.
    Fighter creature(const formats::MonsterRecord& kind, std::minstd_rand& random) const;
    Fighter member(const data::Character& character) const;
    // What a creature strikes with.
    Weapon weapon(const data::ItemRecord& item) const;
    // Of a creature, from those that its record rolled.
    std::int32_t hit_points(const formats::MonsterRecord& kind, std::int32_t rolled, std::minstd_rand& random) const;
    // The seconds that a creature waits after a blow.
    float wait_after_a_blow(const formats::MonsterRecord& kind, std::minstd_rand& random) const;

    Blow blow(const Fighter& attacker, const Weapon& weapon, const Fighter& target, std::minstd_rand& random) const;

private:
    bool steam_release_;
};

// How long one reels that lost so many hit points (1.5C `0041b760`).
float seconds_of_reeling(std::int32_t lost);

} // namespace odl::rules
