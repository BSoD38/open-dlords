#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

// What a player character wears, holds and uses (docs/systems/inventory.md).
namespace odl::rules {

class Growth;

// The item that an empty hand fights with.
inline constexpr std::size_t empty_hand = 1;
// The weapon in the player's main hand: the worn ranged one while `Character::ranged_in_hand` is set, else the first
// worn melee weapon that is not in `PackSlot::SecondHand`. Null when it fights with its fists.
const data::Character::Carried* carried_in_hand(const data::Character& character, const data::ItemTable& items);
const data::ItemRecord* weapon_in_hand(const data::Character& character, const data::ItemTable& items);
// The other worn melee weapon. Null when the player holds none in its second hand.
const data::Character::Carried* second_hand_item(const data::Character& character, const data::ItemTable& items);
// The melee weapon in the main hand, also while the ranged one is in use. Null when the player wears none.
const data::ItemRecord* melee_weapon_of(const data::Character& character, const data::ItemTable& items);
bool holds_ranged_weapon(const data::Character& character, const data::ItemTable& items);
// The item that flies when the player attacks with the bow or the weapon to throw in its hand: the arrow that the bow
// names, or the weapon itself. 0 when it holds neither, or a bow that names no arrow. Nothing is used up (1.5C
// `0042bb00`, Steam `00437850`).
std::uint16_t missile_in_hand(const data::Character& character, const data::ItemTable& items);
// Which of a body type's seven weapon stances the player uses (1.5C `004825a0`, Steam `00498fb0`): that of its melee
// weapon in the main hand, or else in the second, or the two-dagger stance when the second one is visible. A ranged
// weapon in hand does not change it. With no melee weapon it is 6 for a player that knows Kung Fu, the skill `kung_fu`
// of the release (`CombatRules::skills`), and 0 for any other.
std::uint8_t weapon_stance(const data::Character& character, const data::ItemTable& items, int kung_fu);
// The player's level in a skill, 0 without it.
int skill_of(const data::Character& character, int skill);
// A heraldry counts only while its owner is alive (1.5C `004eb3e0`, Steam `004fddc0`).
bool has_heraldry(const data::Character& character, int number);
inline constexpr int acrobat_heraldry = 3;
// Whether the player sees what an item does as it finds it: the item needs no identifying, or the player carries an
// identified one like it (1.5C `0044c320`, Steam `0045eb50`).
bool recognises(const data::Character& character, const data::ItemTable& items, std::int32_t item);
// Takes off what identifying and mending have tired a player of the Collector's Edition by (`004386c0`).
void recover_from_fatigue(data::Character& character, float seconds);
// An attribute with the bonuses of the worn items (Steam `004fae80`).
int attribute_in_use(const data::Character& character, data::Attribute attribute);

// How a player puts on, takes off, swaps and uses items, by the rules of one release. `place` is an index into
// `Character::carried`. A change to what the player wears can change the order of `carried`.
class Inventory {
public:
    enum class Hand : std::uint8_t { Main, Second };

    // `items` has to outlive this object.
    Inventory(bool steam_version, const data::ItemTable& items) : steam_version_(steam_version), items_(&items) {}

    // Steam version: gives each item without a slot the stack or the slot that a new item goes to (`0045ed20`,
    // `0052cb50`). Removes what the pack has no room for, and returns it. The Collector's Edition has no slots.
    std::vector<data::Character::Carried> put_in_slots(data::Character& character) const;
    // Steam version: the player moves the item of one slot to another, onto its body and off it as well
    // (`0044c1a0`). Returns false when the item stays where it is.
    bool move(data::Character& character, std::uint16_t from, std::uint16_t to) const;

    // Collector's Edition: gives everything that is no stack a place of its own, and sets aside each weapon, piece of
    // armour, shield, piece of jewellery and key that the player has another of (`0044be20`, `0044bdb0`). Returns
    // whether it set any aside.
    bool set_duplicates_aside(data::Character& character) const;
    // Takes a duplicate back out. False when the player carries another one of the item that is not set aside (`004dd550`).
    bool keep_duplicate(data::Character& character, std::size_t place) const;
    // Removes the cheapest duplicate when there are more than the player can keep, and returns it (`0044c3c0`).
    std::optional<data::Character::Carried> discard_duplicate(data::Character& character) const;

    // Whether the item can leave the player, once it is taken off.
    bool can_part_with(const data::Character& character, std::size_t place) const;

    // Whether the player can put on an item that it does not wear yet. Only the Steam release lets the player choose
    // the second hand.
    bool can_put_on(const data::Character& character, std::size_t place, Hand hand = Hand::Main) const;
    // Puts on an item, in the Collector's Edition one of a stack, and takes off what it replaces (1.5C `004df810` and
    // `004df580`, Steam `00509800` and `00509580`). Returns false when it cannot, as when Steam's pack has no slot for
    // what comes off.
    bool put_on(data::Character& character, std::size_t place, Hand hand = Hand::Main) const;
    bool take_off(data::Character& character, std::size_t place) const;
    // Swaps the melee weapon in hand for the worn ranged weapon, or back (1.5C `00419060`, Steam `00453d80`).
    void swap_weapons(data::Character& character) const;

    // Whether using the item does something, and its cooldown is over.
    // `SpellBook` has the items with a spell.
    bool can_use(const data::Character& character, std::size_t place) const;
    struct Used {
        // How long the player is busy with it, in seconds.
        float busy = 0;
        // The hit points that it gives, which can be more than the player lacked.
        std::int32_t healed = 0;
    };
    // Uses one of the item (1.5C `00424070`, Steam `00435460`). A crystal is not used up; that of the Collector's
    // Edition takes charges and fills every other crystal (`0042aab0`). Requires `can_use`, and an item whose `invoke`
    // is not `as_horn`: `simulation::Simulation::use_item` blows the horn.
    Used use(data::Character& character, std::size_t place, std::minstd_rand& random) const;

    // The most of the item that the player can drop at once, 0 for an item that it cannot drop. 1 for what is only
    // dropped as a whole, however many there are (1.5C `004dd140` and `004dd550`, Steam `004f9db0`).
    int max_drop(const data::Character& character, std::size_t place) const;
    // Takes what the player drops out of `carried`, and returns it. Nothing unless `amount` is from 1 to `max_drop`.
    std::optional<data::Character::Carried> drop(data::Character& character, std::size_t place, int amount) const;

    // What the shops of the Collector's Edition count the item as worth, for this much of a stack (`004cf890`).
    int price_of(const data::Character& character, std::size_t place, int amount) const;

    // The chance of the player to identify the item, in percent. 0 in the Steam release, where only a shop does it.
    int identify_chance(const data::Character& character, std::size_t place) const;
    // The player tries it, and is tired when it fails. Returns whether the item is identified now, and all like it
    // with it (1.5C `004dd300`).
    bool identify(data::Character& character, std::size_t place, std::minstd_rand& random) const;

    // The durability points that the item has lost.
    int worn_off(const data::Character& character, std::size_t place) const;
    // How many of them the skill of a player of the Collector's Edition mends now, and the condition that the item has
    // after that, in percent.
    int mendable(const data::Character& character, std::size_t place) const;
    int percent_once_mended(const data::Character& character, std::size_t place) const;
    // Whether the item has lost some and the player has the skill Repair, however tired it is.
    bool can_be_mended(const data::Character& character, std::size_t place) const;
    // Mends them, which tires the player. False when there are none (1.5C `004dd460`).
    bool mend(data::Character& character, std::size_t place) const;
    enum class KitMend : std::uint8_t { Failed, KitLeft, KitUsedUp };
    // Mends a weapon, armour or a shield with the repair kit at the place `kit`, which may be used up. Fails when the
    // item has lost nothing or cannot be mended (Steam `00509890`).
    KitMend mend_with_kit(data::Character& character, std::size_t kit, std::size_t place, const Growth& growth,
                          std::minstd_rand& random) const;

private:
    const data::ItemRecord* item_at(const data::Character& character, std::size_t place) const;
    // Collector's Edition.
    void put_on_weapon(data::Character& character, std::size_t place) const;
    std::optional<std::uint16_t> free_slot(const data::Character& character,
                                           const data::Character::Carried& carried) const;
    std::optional<std::uint16_t> slot_to_wear(const data::Character& character, std::size_t place,
                                              std::optional<std::uint16_t> wanted) const;
    bool wear(data::Character& character, std::size_t place, std::uint16_t slot) const;
    void come_off(data::Character& character, std::size_t place, std::optional<std::uint16_t> slot) const;
    void fill_other_crystals(data::Character& character, std::size_t place) const;
    bool uses_charge(const data::ItemRecord& item) const;
    bool drops_whole_stack(const data::ItemRecord& item) const;
    void mend_by(data::Character& character, std::size_t place, int points) const;
    void limit_health_and_mana(data::Character& character) const;

    bool steam_version_;
    const data::ItemTable* items_;
};

} // namespace odl::rules
