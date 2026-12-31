#include "engine/rules/pack_list.h"

#include <algorithm>
#include <array>
#include <initializer_list>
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

} // namespace

std::vector<std::size_t> listed_in(PackTab tab, const data::Character& character, const data::ItemTable& items) {
    return in_order(character, items, [&](const Carried& carried, const ItemRecord& item) {
        return is_listed(tab, character, carried, item);
    });
}

std::vector<std::size_t> lockpicks_of(const data::Character& character, const data::ItemTable& items) {
    return in_order(character, items, [](const Carried& carried, const ItemRecord& item) {
        return item.category == ItemRecord::Tool && !carried.duplicate;
    });
}

} // namespace odl::rules
