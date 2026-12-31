#include <doctest/doctest.h>

#include "engine/rules/pack_list.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace {

using odl::data::Character;
using odl::data::ItemRecord;
using odl::rules::listed_in;
using odl::rules::PackTab;
using Places = std::vector<std::size_t>;
using Kinds = std::vector<std::uint16_t>;

struct Pack {
    odl::data::ItemTable items;
    Character character;

    // Adds an item of its own to the table and to what the player carries, and returns it.
    Character::Carried& add(std::uint16_t category, std::uint16_t kind = 0, std::uint32_t flags = 0) {
        ItemRecord record;
        record.category = category;
        record.kind = kind;
        record.flags = flags;
        items.items.push_back(record);
        return character.carried.emplace_back(
            Character::Carried{.item = static_cast<std::int32_t>(items.items.size())});
    }
    Places listed(PackTab tab) const { return listed_in(tab, character, items); }
    // The kinds of what `tab` lists.
    Kinds kinds(PackTab tab) const {
        Kinds kinds;
        for (const auto place : listed(tab)) {
            kinds.push_back(items.items[place].kind);
        }
        return kinds;
    }
};

} // namespace

TEST_CASE("each tab of the pack lists items of its own categories, in the order of the categories") {
    Pack pack;
    for (std::uint16_t category = 0; category <= ItemRecord::ClassAbility; ++category) {
        pack.add(category);
    }
    const std::vector<std::pair<PackTab, Places>> expected{
        {PackTab::Equip, {1, 4, 5, 17}},
        {PackTab::Keys, {6, 20}},
        {PackTab::Letters, {15}},
        {PackTab::Junk, {}},
        {PackTab::All, {1, 2, 3, 4, 5, 17, 8, 9, 7, 12, 21, 10, 22, 11, 15, 6, 20, 16, 13, 14, 19, 18, 23}},
        {PackTab::Trade, {}},
        {PackTab::Arcane, {7}},
        {PackTab::Celestial, {12}},
        {PackTab::Nether, {21, 10}},
        {PackTab::Rune, {22, 11}},
        {PackTab::Potion, {8, 9, 13}},
        {PackTab::Invoke, {16}},
    };
    CHECK(expected.size() == odl::rules::pack_tab_count);
    for (const auto& [tab, places] : expected) {
        CAPTURE(static_cast<int>(tab));
        CHECK(pack.listed(tab) == places);
    }
    CHECK(odl::rules::lockpicks_of(pack.character, pack.items) == Places{20});

    // An item of any category can be invoked, and what is worn is listed too.
    pack.items.items[17].invoke = 2;
    pack.character.carried[17].worn = true;
    CHECK(pack.listed(PackTab::Invoke) == Places{17, 16});
    CHECK(pack.listed(PackTab::Equip) == Places{1, 4, 5});
    CHECK(pack.listed(PackTab::All).size() == 23);
}

TEST_CASE("the items of a category are in the order of their kinds, and equal ones as the player carries them") {
    const std::vector<std::pair<std::uint16_t, Kinds>> orders{
        {ItemRecord::Weapon, {3, 0, 2, 1}},
        {ItemRecord::Ammunition, {4, 5, 3, 2, 1, 0}},
        {ItemRecord::Armour, {5, 0, 7, 9, 8, 1, 2, 3, 4, 10, 11, 6}},
        {ItemRecord::Jewellery, {2, 0, 1}},
        {ItemRecord::Energy, {0, 2, 1}},
    };
    for (const auto& [category, kinds] : orders) {
        CAPTURE(category);
        Pack pack;
        for (std::uint16_t kind = 0; kind < kinds.size(); ++kind) {
            pack.add(category, kind);
        }
        CHECK(pack.kinds(PackTab::All) == kinds);
    }

    Pack letters;
    letters.add(ItemRecord::Letter, 4);
    letters.add(ItemRecord::Letter, 1);
    letters.add(ItemRecord::Letter, 4);
    CHECK(letters.listed(PackTab::Letters) == Places{0, 1, 2});
}

TEST_CASE("what is set aside is listed as junk and with everything, and what only a woman wears is not for a man") {
    Pack pack;
    pack.add(ItemRecord::Weapon);
    pack.add(ItemRecord::Weapon).duplicate = true;
    pack.add(ItemRecord::Key).duplicate = true;
    pack.add(ItemRecord::Armour, 0, ItemRecord::FemaleOnly);
    CHECK(pack.listed(PackTab::Junk) == Places{1, 2});
    CHECK(pack.listed(PackTab::All) == Places{0, 1, 3, 2});
    CHECK(pack.listed(PackTab::Keys).empty());
    CHECK(pack.listed(PackTab::Equip) == Places{0});
    pack.character.is_female = true;
    CHECK(pack.listed(PackTab::Equip) == Places{0, 3});

    // An item that the table does not have is in no list.
    pack.character.carried[0].item = 0;
    pack.character.carried[1].item = 99;
    CHECK(pack.listed(PackTab::All) == Places{3, 2});
}
