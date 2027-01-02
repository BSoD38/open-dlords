#include "engine/rules/pack_list.h"

#include "engine/rules/inventory.h"
#include "engine/rules/lock_attempt.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <utility>

namespace odl::rules {

using data::ItemRecord;
using Carried = data::Character::Carried;

namespace {

std::size_t rank_in(std::span<const std::uint16_t> order, std::uint16_t number) {
    return static_cast<std::size_t>(std::ranges::find(order, number) - order.begin());
}

std::pair<std::size_t, std::size_t> rank_of(const ItemRecord& item) {
    static constexpr std::array<std::uint16_t, 23> categories{
        ItemRecord::Special, ItemRecord::Weapon,      ItemRecord::Utility,   ItemRecord::Ammunition,
        ItemRecord::Armour,  ItemRecord::Shield,      ItemRecord::Jewellery, ItemRecord::Potion,
        ItemRecord::Scroll,  ItemRecord::ArcaneSpell, ItemRecord::Crystal,   ItemRecord::NetherSpell,
        ItemRecord::Reagent, ItemRecord::RuneSpell,   ItemRecord::Rune,      ItemRecord::Letter,
        ItemRecord::Key,     ItemRecord::Tool,        ItemRecord::Light,     ItemRecord::Food,
        ItemRecord::Gold,    ItemRecord::Energy,      ItemRecord::Cargo};
    static constexpr std::array<std::uint16_t, 4> weapons{3, 0, 2, 1};
    static constexpr std::array<std::uint16_t, 12> armour{5, 0, 7, 9, 8, 1, 2, 3, 4, 10, 11, 6};
    static constexpr std::array<std::uint16_t, 3> jewellery{2, 0, 1};
    static constexpr std::array<std::uint16_t, 6> ammunition{4, 5, 3, 2, 1, 0};
    static constexpr std::array<std::uint16_t, 3> energy{0, 2, 1};
    const auto kinds = [&]() -> std::span<const std::uint16_t> {
        switch (item.category) {
        case ItemRecord::Weapon: return weapons;
        case ItemRecord::Armour: return armour;
        case ItemRecord::Jewellery: return jewellery;
        case ItemRecord::Ammunition: return ammunition;
        case ItemRecord::Energy: return energy;
        default: return {};
        }
    }();
    return {rank_in(categories, item.category), rank_in(kinds, item.kind)};
}

bool is_listed(PackTab tab, const data::Character& character, const Carried& carried, const ItemRecord& item) {
    const auto is_of = [&](std::initializer_list<ItemRecord::Category> categories) {
        return std::ranges::find(categories, item.category) != categories.end();
    };
    if (carried.duplicate && tab != PackTab::Junk && tab != PackTab::All) {
        return false;
    }
    switch (tab) {
    case PackTab::Equip:
        return !carried.worn && (!item.has(ItemRecord::FemaleOnly) || character.is_female) &&
               is_of({ItemRecord::Weapon, ItemRecord::Armour, ItemRecord::Shield, ItemRecord::Jewellery});
    case PackTab::Keys: return is_of({ItemRecord::Key, ItemRecord::Tool});
    case PackTab::Letters: return is_of({ItemRecord::Letter});
    case PackTab::Junk: return carried.duplicate;
    case PackTab::All: return !is_of({ItemRecord::Special});
    case PackTab::Trade: return false;
    case PackTab::Arcane: return is_of({ItemRecord::ArcaneSpell});
    case PackTab::Celestial: return is_of({ItemRecord::Crystal});
    case PackTab::Nether: return is_of({ItemRecord::NetherSpell, ItemRecord::Reagent});
    case PackTab::Rune: return is_of({ItemRecord::RuneSpell, ItemRecord::Rune});
    case PackTab::Potion: return is_of({ItemRecord::Potion, ItemRecord::Scroll, ItemRecord::Food});
    case PackTab::Invoke: return item.invoke > 0 || is_of({ItemRecord::Light});
    }
    return false;
}

template <typename IsListed>
std::vector<std::size_t> in_order(const data::Character& character, const data::ItemTable& items, IsListed is_listed) {
    std::vector<std::size_t> places;
    const auto record_at = [&](std::size_t place) -> const ItemRecord& {
        return items.item(static_cast<std::size_t>(character.carried[place].item));
    };
    for (std::size_t place = 0; place < character.carried.size(); ++place) {
        const auto& carried = character.carried[place];
        const bool known = carried.item > 0 && static_cast<std::size_t>(carried.item) <= items.count();
        if (known && !carried.learned && is_listed(carried, record_at(place))) {
            places.push_back(place);
        }
    }
    std::ranges::stable_sort(places, {}, [&](std::size_t place) { return rank_of(record_at(place)); });
    return places;
}

// The first of the two or four places for a trinket or a ring. Nothing for armour that has none.
std::optional<std::size_t> gear_place_of(const ItemRecord& item, bool in_second_hand) {
    enum Weapon : std::uint16_t { Melee, Magic = 3 };
    switch (item.category) {
    case ItemRecord::Weapon:
        return (item.kind == Melee && !in_second_hand) ||
                       (item.kind == Magic && item.has(ItemRecord::MagicWeaponUsableInMelee))
                   ? GearPlace::MainWeapon
                   : GearPlace::SecondWeapon;
    case ItemRecord::Shield: return GearPlace::Shield;
    case ItemRecord::Jewellery: {
        constexpr std::array<std::size_t, 3> jewellery_places{GearPlace::Trinkets, GearPlace::Rings, GearPlace::Belt};
        return item.kind < jewellery_places.size() ? jewellery_places[item.kind] : std::size_t{GearPlace::Trinkets};
    }
    case ItemRecord::Armour:
        switch (item.kind) {
        case 0: return GearPlace::Armour;
        case 1: return GearPlace::Trousers;
        case 3: return GearPlace::Gloves;
        case 4: return GearPlace::Boots;
        case 5: return GearPlace::Helmet;
        case 7: return GearPlace::Shoulders;
        default: return std::nullopt;
        }
    default: return std::nullopt;
    }
}

} // namespace

std::vector<std::size_t> listed_in(PackTab tab, const data::Character& character, const data::ItemTable& items) {
    return in_order(character, items, [&](const Carried& carried, const ItemRecord& item) {
        return is_listed(tab, character, carried, item);
    });
}

std::vector<std::size_t> lockpicks_of(const data::Character& character, const data::ItemTable& items) {
    return in_order(character, items, [](const Carried& carried, const ItemRecord& item) {
        return LockAttempt::is_lockpick(item) && !carried.duplicate;
    });
}

std::array<std::optional<std::size_t>, GearPlace::Count> worn_page_items(const data::Character& character,
                                                                         const data::ItemTable& items) {
    std::array<std::optional<std::size_t>, GearPlace::Count> at;
    const auto* second = second_hand_item(character, items);
    for (std::size_t i = 0; i < character.carried.size(); ++i) {
        const auto& carried = character.carried[i];
        const bool known = carried.item > 0 && static_cast<std::size_t>(carried.item) <= items.count();
        if (!known || !carried.worn) {
            continue;
        }
        auto place = gear_place_of(items.item(static_cast<std::size_t>(carried.item)), &carried == second);
        if (!place) {
            continue;
        }
        const std::size_t last = *place == GearPlace::Trinkets ? *place + 1 : *place == GearPlace::Rings ? *place + 3
                                                                                                         : *place;
        while (*place < last && at[*place]) {
            ++*place;
        }
        at[*place] = i;
    }
    return at;
}

} // namespace odl::rules
