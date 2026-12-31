#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"

#include <cstddef>
#include <cstdint>
#include <random>

// What a player character wears, holds and uses (docs/systems/inventory.md).
namespace odl::rules {

// The weapon in the player's main hand: the worn ranged one while `Character::ranged_in_hand` is set, else the first
// worn melee weapon. Null when it fights with its fists.
const data::Character::Carried* carried_in_hand(const data::Character& character, const data::ItemTable& items);
const data::ItemRecord* weapon_in_hand(const data::Character& character, const data::ItemTable& items);
// The second worn melee weapon, which is in the other hand. Null when the player wears one or none.
const data::Character::Carried* carried_in_second_hand(const data::Character& character, const data::ItemTable& items);
// The melee weapon in the main hand, also while the ranged one is in use. Null when the player wears none.
const data::ItemRecord* melee_weapon_of(const data::Character& character, const data::ItemTable& items);
bool holds_ranged_weapon(const data::Character& character, const data::ItemTable& items);
// The item that flies when the player attacks with the bow or the weapon to throw in its hand: the arrow that the bow
// names, or the weapon itself. 0 when it holds neither, or a bow that names no arrow. Nothing is used up (1.5C
// `0042bb00`, Steam `00437850`).
std::uint16_t missile_in_hand(const data::Character& character, const data::ItemTable& items);
// Which of a body type's seven weapon stances the player uses (1.5C `004825a0`, Steam `00498fb0`): that of its first
// worn melee weapon, or the two-dagger stance when a second one is visible. A ranged weapon in hand does not change it.
// With no melee weapon it is 6 for a player that knows Kung Fu, the skill `kung_fu` of the release
// (`CombatRules::skills`), and 0 for any other.
std::uint8_t weapon_stance(const data::Character& character, const data::ItemTable& items, int kung_fu);
// The player's level in a skill, 0 without it.
int skill_of(const data::Character& character, int skill);
// A heraldry counts only while its owner is alive (1.5C `004eb3e0`, Steam `004fddc0`).
bool has_heraldry(const data::Character& character, int number);
inline constexpr int the_acrobat = 3;
// An attribute with the bonuses of the worn items (Steam `004fae80`).
int attribute_in_use(const data::Character& character, data::Attribute attribute);

// How a player puts on, takes off, swaps and uses items, by the rules of one release. `place` is an index into
// `Character::carried`. A change to what the player wears can change the order of `carried`.
class Inventory {
public:
    enum class Hand : std::uint8_t { Main, Second };

    // `items` has to outlive this object.
    Inventory(bool steam_version, const data::ItemTable& items) : steam_version_(steam_version), items_(&items) {}

    // Whether the player can put on an item that it does not wear yet (Steam `004f9a00` and `004f9ba0`). Only the
    // Steam release lets the player choose the second hand.
    // shortcut: refuses ammunition, which the Steam release has a place for; add it once something is found to
    // read that place, as a bow shoots the arrow that it names.
    bool can_put_on(const data::Character& character, std::size_t place, Hand hand = Hand::Main) const;
    // Puts on one item of a stack, and takes off what it replaces (1.5C `004df810` and `004df580`, Steam `00509800`
    // and `00509580`). Does nothing unless `can_put_on`.
    void put_on(data::Character& character, std::size_t place, Hand hand = Hand::Main) const;
    void take_off(data::Character& character, std::size_t place) const;
    // Swaps the melee weapon in hand for the worn ranged weapon, or back (1.5C `00419060`, Steam `00453d80`).
    void swap_weapons(data::Character& character) const;

    // Whether using the item does something, and its cooldown is over.
    // `SpellBook` has the items with a spell.
    bool can_use(const data::Character& character, std::size_t place) const;
    // Uses one of the item, and returns how long the player is busy with it, in seconds (1.5C `00424070`, Steam
    // `00435460`). A crystal is not used up; that of the Collector's Edition takes charges and fills every other
    // crystal (`0042aab0`). Requires `can_use`.
    float use(data::Character& character, std::size_t place, std::minstd_rand& random) const;

private:
    const data::ItemRecord* item_at(const data::Character& character, std::size_t place) const;
    void put_on_weapon(data::Character& character, std::size_t place, Hand hand) const;
    void fill_other_crystals(data::Character& character, std::size_t place) const;
    bool takes_a_charge(const data::ItemRecord& item) const;
    void limit_health_and_mana(data::Character& character) const;

    bool steam_version_;
    const data::ItemTable* items_;
};

} // namespace odl::rules
