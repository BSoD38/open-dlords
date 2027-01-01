#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/data/spell_table.h"
#include "engine/rules/spell_book.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// What `Character::quick_slots` can hold and what a slot stands for (docs/systems/ui/quick-slots.md). `place` is an
// index into `Character::carried`.
namespace odl::rules {

constexpr std::size_t quick_slot_count(bool steam_version) {
    return steam_version ? data::Character::quick_slot_count : 8;
}

// 1.5C `004dd550`, Steam `004f97e0`.
bool fits_a_quick_slot(const data::Character::Carried& carried, const data::ItemTable& items, bool steam_version);
// Replaces what the slot had. In the Collector's Edition the item also leaves the slot that it was on. Returns false,
// and changes nothing, for an item that does not fit.
bool put_on_quick_slot(data::Character& character, std::size_t slot, std::size_t place, const data::ItemTable& items,
                       bool steam_version);

// The number of the item on the slot, which the player may have none of. 0 for an empty slot, and for a number that no
// item has.
std::int32_t item_on_quick_slot(const data::Character& character, std::size_t slot, const data::ItemTable& items,
                                bool steam_version);
// The item that a use of the slot takes: a worn one before others. Empty when the player has none.
std::optional<std::size_t> place_of_quick_slot(const data::Character& character, std::size_t slot,
                                               const data::ItemTable& items, bool steam_version);
// The same for the number of the item, which need not be on a slot.
std::optional<std::size_t> place_of_quick_item(const data::Character& character, std::int32_t item,
                                               const data::ItemTable& items, bool steam_version);
// The number that the slot shows: uses left in the Collector's Edition (`004de9d0`), and the amount of a potion or a
// scroll in the Steam version (`004f9f90`). Empty for any other item there, and when the player has none.
std::optional<int> count_on_quick_slot(const data::Character& character, std::size_t slot,
                                       const data::ItemTable& items, const data::SpellTable& spells,
                                       bool steam_version);

// Whether a slot of the Steam version can be used now, and how long its item has to wait (`004f9260`, `004f9f90`).
struct QuickSlotState {
    bool is_usable = false;
    // Sneak in a fight, or a spell that touches while the target is out of reach.
    bool is_out_of_place = false;
    // The part of the cooldown of the item that is left, 0 to 1.
    float wait = 0;

    bool operator==(const QuickSlotState&) const = default;
};
// `spells` are those of `SpellBook::entries`.
QuickSlotState state_of_quick_slot(const data::Character& character, std::size_t slot, const data::ItemTable& items,
                                   std::span<const SpellBook::Entry> spells, const CasterState& now);

// Collector's Edition: empties each slot whose item the player no longer has (`004dbc70`). In the Steam version the
// slot keeps the number, and works again once the player has another (`004f9530`, `004f95a0`).
void empty_gone_quick_slots(data::Character& character, const data::ItemTable& items, bool steam_version);

} // namespace odl::rules
