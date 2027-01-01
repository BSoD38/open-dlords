#include "engine/rules/quick_slots.h"

#include <algorithm>

namespace odl::rules {

using data::Character;
using data::ItemRecord;

namespace {

const ItemRecord* record_of(std::int32_t number, const data::ItemTable& items) {
    if (number < 1 || static_cast<std::size_t>(number) > items.count()) {
        return nullptr;
    }
    const auto& item = items.item(static_cast<std::size_t>(number));
    return item.exists() ? &item : nullptr;
}

} // namespace

bool fits_a_quick_slot(const Character::Carried& carried, const data::ItemTable& items, bool steam_version) {
    const auto* item = record_of(carried.item, items);
    if (item == nullptr || carried.duplicate) {
        return false;
    }
    if (carried.learned || item->invoke > 0) {
        return true;
    }
    switch (item->category) {
    case ItemRecord::Potion:
    case ItemRecord::Scroll:
    case ItemRecord::Food:
    case ItemRecord::Light: return true;
    case ItemRecord::Crystal: return !steam_version || item->use_effect == ItemRecord::RestoreMagic;
    case ItemRecord::ArcaneSpell:
    case ItemRecord::NetherSpell:
    case ItemRecord::RuneSpell: return !steam_version;
    default: return false;
    }
}

bool put_on_quick_slot(Character& character, std::size_t slot, std::size_t place, const data::ItemTable& items,
                       bool steam_version) {
    if (slot >= quick_slot_count(steam_version) || place >= character.carried.size() ||
        !fits_a_quick_slot(character.carried[place], items, steam_version)) {
        return false;
    }
    const auto item = character.carried[place].item;
    if (!steam_version) {
        std::ranges::replace(character.quick_slots, item, 0);
    }
    character.quick_slots[slot] = item;
    return true;
}

std::int32_t item_on_quick_slot(const Character& character, std::size_t slot, const data::ItemTable& items,
                                bool steam_version) {
    const auto item = slot < quick_slot_count(steam_version) ? character.quick_slots[slot] : 0;
    return record_of(item, items) != nullptr ? item : 0;
}

std::optional<std::size_t> place_of_quick_slot(const Character& character, std::size_t slot,
                                               const data::ItemTable& items, bool steam_version) {
    return place_of_quick_item(character, item_on_quick_slot(character, slot, items, steam_version), items,
                               steam_version);
}

std::optional<std::size_t> place_of_quick_item(const Character& character, std::int32_t item,
                                               const data::ItemTable& items, bool steam_version) {
    std::optional<std::size_t> found;
    for (std::size_t place = 0; place < character.carried.size(); ++place) {
        const auto& carried = character.carried[place];
        if (carried.item == item && fits_a_quick_slot(carried, items, steam_version) &&
            (!found || (carried.worn && !character.carried[*found].worn))) {
            found = place;
        }
    }
    return found;
}

std::optional<int> count_on_quick_slot(const Character& character, std::size_t slot, const data::ItemTable& items,
                                       const data::SpellTable& spells, bool steam_version) {
    const auto place = place_of_quick_slot(character, slot, items, steam_version);
    if (!place) {
        return std::nullopt;
    }
    const auto& carried = character.carried[*place];
    if (steam_version) {
        const auto category = record_of(carried.item, items)->category;
        return category == ItemRecord::Potion || category == ItemRecord::Scroll ? std::optional(carried.amount)
                                                                                : std::nullopt;
    }
    const SpellBook book(steam_version, items, spells);
    const auto* spell = book.spell_of(carried);
    // Only the count of a rune spell looks at the spell.
    return book.casts_left(character, carried, spell != nullptr ? *spell : data::Spell{});
}

QuickSlotState state_of_quick_slot(const Character& character, std::size_t slot, const data::ItemTable& items,
                                   std::span<const SpellBook::Entry> spells, const CasterState& now) {
    const auto place = place_of_quick_slot(character, slot, items, true);
    if (!place) {
        return {};
    }
    const auto& carried = character.carried[*place];
    const auto& item = *record_of(carried.item, items);
    const auto entry = std::ranges::find(spells, *place, &SpellBook::Entry::place);
    const auto spell = entry != spells.end() ? entry->spell->number : std::uint16_t{0};
    const bool is_used_up =
        (item.category == ItemRecord::Potion || item.category == ItemRecord::Scroll) && carried.amount < 1;
    const bool lacks_mana = entry != spells.end() && entry->mana > character.mana;
    const bool has_to_be_worn =
        item.invoke == ItemRecord::by_charges && item.category != ItemRecord::Special && !carried.worn;
    const bool is_out_of_place =
        (spell == sneak && now.in_combat) || (is_a_touch(spell) && now.has_a_target && !now.target_in_reach);
    const float whole = static_cast<float>(item.cooldown_ms) / 1000.0F;
    return {.is_usable = !is_used_up && !lacks_mana && !has_to_be_worn && !is_out_of_place,
            .is_out_of_place = is_out_of_place,
            .wait = whole > 0.0F ? std::clamp(carried.cooldown / whole, 0.0F, 1.0F) : 0.0F};
}

void empty_gone_quick_slots(Character& character, const data::ItemTable& items, bool steam_version) {
    if (steam_version) {
        return;
    }
    for (std::size_t slot = 0; slot < character.quick_slots.size(); ++slot) {
        if (!place_of_quick_slot(character, slot, items, steam_version)) {
            character.quick_slots[slot] = 0;
        }
    }
}

} // namespace odl::rules
