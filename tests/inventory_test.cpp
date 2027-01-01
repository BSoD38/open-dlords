#include <doctest/doctest.h>

#include "character_rules_data.h"

#include "engine/rules/combat.h"
#include "engine/rules/growth.h"
#include "engine/rules/inventory.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace {

using odl::data::Attribute;
using odl::data::Character;
using odl::data::ItemRecord;
using odl::data::PackSlot;
using odl::rules::Inventory;
using Carried = Character::Carried;
using Hand = Inventory::Hand;
using Numbers = std::vector<std::int32_t>;
constexpr int kung_fu = 1;

enum Item : std::int32_t {
    sword = 1,
    second_sword,
    dagger,
    mace,
    claymore,
    bow,
    knives,
    staff,
    buckler,
    jacket,
    second_jacket,
    robe,
    belt,
    ring,
    trinket,
    potion,
    large_potion,
    mana_potion,
    crystal,
    letter,
};

odl::data::ItemTable table() {
    odl::data::ItemTable items;
    items.items.resize(letter);
    const auto add = [&](Item number, ItemRecord::Category category, std::uint16_t kind = 0, std::uint16_t skill = 0,
                         std::uint32_t flags = 0) -> ItemRecord& {
        auto& item = items.items[number - 1];
        item.category = category;
        item.kind = kind;
        item.skill = skill;
        item.flags = flags;
        return item;
    };
    add(sword, ItemRecord::Weapon, 0, 3).stance = 1;
    add(second_sword, ItemRecord::Weapon, 0, 3, ItemRecord::ShownOnCharacter).stance = 1;
    add(dagger, ItemRecord::Weapon, 0, 2, ItemRecord::OffHand | ItemRecord::ShownOnCharacter).stance = 2;
    add(mace, ItemRecord::Weapon, 0, 4).stance = 4;
    add(claymore, ItemRecord::Weapon, 0, 3, ItemRecord::TwoHanded).stance = 5;
    add(bow, ItemRecord::Weapon, 2, 10);
    add(knives, ItemRecord::Weapon, 1, 9).quantity = 50;
    add(staff, ItemRecord::Weapon, 3, 0, ItemRecord::MagicWeaponUsableInMelee).stance = 6;
    add(buckler, ItemRecord::Shield, 0, 16);
    add(jacket, ItemRecord::Armour, 0, 11);
    add(second_jacket, ItemRecord::Armour, 0, 11);
    add(robe, ItemRecord::Armour, 2);
    add(belt, ItemRecord::Jewellery, 2, 12);
    add(ring, ItemRecord::Jewellery, 1, 40);
    add(trinket, ItemRecord::Jewellery, 0);
    const auto drink = [&](Item number, ItemRecord::Category category, std::uint32_t effect, std::uint16_t amount,
                           std::uint32_t cooldown_ms) {
        auto& item = add(number, category);
        item.use_effect = effect;
        item.use_parameter = amount;
        item.cooldown_ms = cooldown_ms;
    };
    drink(potion, ItemRecord::Potion, ItemRecord::RestoreHealth, 40, 15000);
    drink(large_potion, ItemRecord::Potion, ItemRecord::RestoreHealth, 250, 0);
    drink(mana_potion, ItemRecord::Potion, ItemRecord::RestoreMana, 100, 30000);
    drink(crystal, ItemRecord::Crystal, ItemRecord::RestoreMagic, 0, 600000);
    add(letter, ItemRecord::Letter);
    return items;
}

Character character_with(std::initializer_list<std::int32_t> items) {
    Character character;
    character.hit_points = 1;
    for (const auto item : items) {
        character.carried.push_back({item, 1, false});
    }
    return character;
}

Numbers worn_by(const Character& character) {
    Numbers worn;
    for (const auto& carried : character.carried) {
        if (carried.worn) {
            worn.push_back(carried.item);
        }
    }
    return worn;
}

// Puts on the items with these numbers, one after the other.
void put_on(const Inventory& rules, Character& character, std::initializer_list<std::int32_t> items) {
    for (const auto item : items) {
        for (std::size_t place = 0; place < character.carried.size(); ++place) {
            if (character.carried[place].item == item && !character.carried[place].worn) {
                rules.put_on(character, place);
                break;
            }
        }
    }
}

} // namespace

TEST_CASE("what a player puts on replaces what it wears on the same part of the body") {
    const auto items = table();
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        auto character = character_with({jacket, second_jacket, robe, buckler, belt, trinket, letter});
        character.skills = {{11, 1}, {12, 1}, {16, 1}};
        put_on(rules, character, {jacket, buckler, belt});
        CHECK(worn_by(character) == Numbers{jacket, buckler, belt});
        put_on(rules, character, {second_jacket});
        CHECK(worn_by(character) == Numbers{second_jacket, buckler, belt});
        // Only in the Steam release are robes worn on the torso.
        put_on(rules, character, {robe});
        CHECK(worn_by(character) ==
              (steam ? Numbers{robe, buckler, belt} : Numbers{second_jacket, robe, buckler, belt}));

        // Only the Collector's Edition has room for trinkets. A letter cannot be worn, and neither can what is not
        // there.
        CHECK(rules.can_put_on(character, 5) == !steam);
        CHECK(!rules.can_put_on(character, 6));
        CHECK(!rules.can_put_on(character, 7));
        CHECK(!rules.can_put_on(character, 3));
        rules.take_off(character, 3);
        CHECK(!character.carried[3].worn);
        CHECK(rules.can_put_on(character, 3));
        rules.take_off(character, 7);
    }
}

TEST_CASE("a player wears four rings in the Collector's Edition and two in the Steam release") {
    const auto items = table();
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        auto character = character_with({ring, ring, ring, ring, ring});
        const std::size_t room = steam ? 2 : 4;
        for (std::size_t i = 0; i < room; ++i) {
            rules.put_on(character, i);
        }
        CHECK(worn_by(character).size() == room);
        // One more takes the place of the last.
        rules.put_on(character, 4);
        CHECK(worn_by(character).size() == room);
        CHECK(character.carried[0].worn);
        CHECK(!character.carried[room - 1].worn);
        CHECK(character.carried[4].worn);
    }
}

TEST_CASE("a player takes one item off a stack to wear it, and a whole stack of thrown weapons") {
    const auto items = table();
    const Inventory rules(false, items);
    auto character = character_with({ring, knives});
    character.carried[0].amount = 3;
    character.carried[1].amount = 50;
    rules.put_on(character, 0);
    CHECK(character.carried == std::vector<Character::Carried>{{ring, 2, false}, {ring, 1, true}, {knives, 50, false}});
    rules.put_on(character, 2);
    CHECK(character.carried[2] == Character::Carried{knives, 50, true});
    CHECK(character.carried.size() == 3);
}

TEST_CASE("the Steam release lets a player put on only what it has the skill or the sex for") {
    auto items = table();
    const Inventory steam(true, items);
    const Inventory collectors(false, items);
    auto character = character_with({sword, claymore, bow, knives, staff, buckler, jacket, belt, ring});
    const auto allowed = [&](const Inventory& rules) {
        Numbers numbers;
        for (std::size_t place = 0; place < character.carried.size(); ++place) {
            if (rules.can_put_on(character, place)) {
                numbers.push_back(character.carried[place].item);
            }
        }
        return numbers;
    };
    CHECK(allowed(collectors).size() == character.carried.size());
    CHECK(allowed(steam) == Numbers{staff, ring});
    steam.put_on(character, 0);
    CHECK(worn_by(character).empty());
    character.skills = {{3, 1}, {9, 1}, {16, 1}, {12, 1}};
    CHECK(allowed(steam) == Numbers{sword, knives, staff, buckler, belt, ring});
    character.skills = {{3, 1}, {7, 1}, {10, 1}, {11, 1}};
    CHECK(allowed(steam) == Numbers{sword, claymore, bow, staff, jacket, ring});

    items.items[staff - 1].flags |= ItemRecord::FemaleOnly;
    CHECK(!steam.can_put_on(character, 4));
    CHECK(collectors.can_put_on(character, 4));
    character.is_female = true;
    CHECK(steam.can_put_on(character, 4));
}

TEST_CASE("the weapons of a player in the Collector's Edition") {
    const auto items = table();
    const Inventory rules(false, items);
    const auto in_hand = [&](const Character& character) {
        const auto* held = odl::rules::carried_in_hand(character, items);
        return held != nullptr ? held->item : 0;
    };

    SUBCASE("one replaces another, and a weapon for two hands leaves the shield on") {
        auto character = character_with({sword, buckler, mace, claymore});
        put_on(rules, character, {sword, buckler, mace});
        CHECK(worn_by(character) == Numbers{buckler, mace});
        CHECK(odl::rules::weapon_stance(character, items, kung_fu) == 4);
        put_on(rules, character, {claymore});
        CHECK(worn_by(character) == Numbers{buckler, claymore});
        put_on(rules, character, {sword});
        CHECK(worn_by(character) == Numbers{sword, buckler});
    }
    SUBCASE("light ones are held in pairs with a skill, and medium ones with another") {
        auto character = character_with({sword, dagger, second_sword, claymore});
        put_on(rules, character, {sword, dagger});
        CHECK(worn_by(character) == Numbers{dagger});
        character.skills[7] = 1;
        put_on(rules, character, {sword});
        // The dagger goes to the other hand, for a sword cannot be there.
        CHECK(worn_by(character) == Numbers{sword, dagger});
        CHECK(in_hand(character) == sword);
        CHECK(odl::rules::weapon_stance(character, items, kung_fu) == 3);
        put_on(rules, character, {second_sword});
        CHECK(worn_by(character) == Numbers{second_sword, dagger});
        CHECK(in_hand(character) == second_sword);
        character.skills[8] = 1;
        put_on(rules, character, {sword});
        CHECK(worn_by(character) == Numbers{second_sword, sword});
        CHECK(in_hand(character) == second_sword);
        // A weapon for two hands replaces both.
        put_on(rules, character, {claymore});
        CHECK(worn_by(character) == Numbers{claymore});
        put_on(rules, character, {dagger});
        CHECK(worn_by(character) == Numbers{dagger});
    }
    SUBCASE("a ranged one is worn beside a melee weapon, and is swapped with it or with the bare hands") {
        auto character = character_with({knives, bow, sword});
        rules.swap_weapons(character);
        CHECK(!character.ranged_in_hand);
        put_on(rules, character, {knives, bow});
        CHECK(worn_by(character) == Numbers{bow});
        CHECK(in_hand(character) == bow);
        CHECK(odl::rules::holds_ranged_weapon(character, items));
        CHECK(odl::rules::weapon_stance(character, items, kung_fu) == 0);
        rules.swap_weapons(character);
        CHECK(in_hand(character) == 0);
        rules.swap_weapons(character);
        put_on(rules, character, {sword});
        CHECK(worn_by(character) == Numbers{bow, sword});
        CHECK(in_hand(character) == sword);
        rules.swap_weapons(character);
        CHECK(in_hand(character) == bow);
        CHECK(odl::rules::weapon_stance(character, items, kung_fu) == 1);
        rules.take_off(character, 1);
        CHECK(in_hand(character) == sword);
        CHECK(!character.ranged_in_hand);
    }
}

TEST_CASE("the weapons of a player in the Steam release") {
    const auto items = table();
    const Inventory rules(true, items);
    auto character = character_with({sword, dagger, second_sword, claymore, buckler, bow});
    character.skills = {{2, 1}, {3, 1}, {7, 1}, {10, 1}, {16, 1}};
    const auto in_hand = [&] {
        const auto* held = odl::rules::carried_in_hand(character, items);
        return held != nullptr ? held->item : 0;
    };

    SUBCASE("a second one is held when the player says so, by a player with the skill, and not with a shield") {
        CHECK(!rules.can_put_on(character, 1, Hand::Second));
        put_on(rules, character, {buckler, sword});
        CHECK(!rules.put_on(character, 1, Hand::Second));
        character.skills[8] = 1;
        CHECK(rules.can_put_on(character, 1, Hand::Second));
        CHECK(!rules.can_put_on(character, 2, Hand::Second));
        CHECK(!rules.can_put_on(character, 4, Hand::Second));
        rules.put_on(character, 1, Hand::Second);
        CHECK(worn_by(character) == Numbers{sword, dagger});
        CHECK(in_hand() == sword);
        put_on(rules, character, {buckler});
        CHECK(worn_by(character) == Numbers{sword, buckler});
        put_on(rules, character, {dagger});
        CHECK(worn_by(character) == Numbers{dagger, buckler});
    }
    SUBCASE("one for two hands leaves no room for a shield or a second one, unless a skill allows it") {
        character.skills[8] = 1;
        put_on(rules, character, {buckler, claymore});
        CHECK(worn_by(character) == Numbers{claymore});
        CHECK(rules.put_on(character, 1, Hand::Second));
        CHECK(worn_by(character) == Numbers{dagger});
        CHECK(in_hand() == 0);
        CHECK(odl::rules::carried_in_second_hand(character, items)->item == dagger);
        CHECK(odl::rules::weapon_stance(character, items, kung_fu) == 3);
        character.skills[49] = 1;
        put_on(rules, character, {sword});
        CHECK(rules.can_put_on(character, 3, Hand::Second));
        rules.put_on(character, 3, Hand::Second);
        CHECK(worn_by(character) == Numbers{sword, claymore});
        put_on(rules, character, {buckler});
        CHECK(worn_by(character) == Numbers{sword, buckler});
    }
    SUBCASE("a ranged one is only taken in hand by a swap, and is never swapped for the bare hands") {
        put_on(rules, character, {bow});
        CHECK(in_hand() == 0);
        rules.swap_weapons(character);
        CHECK(in_hand() == bow);
        rules.swap_weapons(character);
        CHECK(in_hand() == bow);
        put_on(rules, character, {sword});
        CHECK(in_hand() == bow);
        rules.swap_weapons(character);
        CHECK(in_hand() == sword);
        rules.swap_weapons(character);
        rules.take_off(character, 5);
        CHECK(in_hand() == sword);
        CHECK(!character.ranged_in_hand);
    }
}

TEST_CASE("a new item of the Steam version goes to the first empty slot of its bag") {
    // Item n has category n - 1, and one more is a belt.
    odl::data::ItemTable items;
    items.items.resize(25);
    for (std::uint16_t i = 0; i < 24; ++i) {
        items.items[i].category = i;
    }
    items.items[24].category = ItemRecord::Jewellery;
    items.items[24].kind = 2;
    const Inventory rules(true, items);
    const auto slot_of = [&](std::int32_t item, bool learned = false) {
        Character character;
        character.carried = {{.item = item, .learned = learned}};
        CHECK(rules.put_in_slots(character).empty());
        return character.carried[0].slot;
    };
    const std::vector<int> bags{80,  0,  0,  0,  20,  20,  80,  60, 60, 60, 340, 390,
                                60,  60, 100, 80, 60, 40, 100, 100, 60, 60, 60,  100};
    for (std::int32_t category = 0; category < 24; ++category) {
        CAPTURE(category);
        CHECK(slot_of(category + 1) == bags[static_cast<std::size_t>(category)]);
    }
    CHECK(slot_of(25) == 20);
    CHECK(slot_of(26) == 100);
    CHECK(slot_of(ItemRecord::ArcaneSpell + 1, true) == 140);
    CHECK(slot_of(ItemRecord::Crystal + 1, true) == 180);
    CHECK(slot_of(ItemRecord::NetherSpell + 1, true) == 220);
    CHECK(slot_of(ItemRecord::RuneSpell + 1, true) == 260);
    CHECK(slot_of(ItemRecord::ClassAbility + 1, true) == 300);
}

TEST_CASE("a bag of the Steam version that is full sends a new item to the junk bag, then anywhere, then nowhere") {
    auto items = table();
    items.items[potion - 1].flags = ItemRecord::Stackable;
    const Inventory rules(true, items);
    Character character;
    character.give(potion, 2);
    character.give(sword);
    CHECK(rules.put_in_slots(character).empty());
    CHECK(character.carried == std::vector<Character::Carried>{{.item = potion, .amount = 2, .slot = 60},
                                                               {.item = sword, .slot = 0}});
    // A stack grows wherever it is, and an item that does not stack takes a slot for each.
    REQUIRE(rules.move(character, 60, 119));
    character.give(potion, 3);
    character.give(sword, 2);
    CHECK(rules.put_in_slots(character).empty());
    CHECK(character.carried[0] == Character::Carried{.item = potion, .amount = 5, .slot = 119});
    CHECK(character.carried.size() == 4);
    CHECK(character.place_in(1));
    CHECK(character.place_in(2));

    character.give(sword, 17);
    character.give(dagger);
    CHECK(rules.put_in_slots(character).empty());
    CHECK(character.carried[character.place_in(19).value()].item == sword);
    CHECK(character.carried[character.place_in(100).value()].item == dagger);
    // 20 swords, a dagger and the potions leave 98.
    character.give(mace, 97);
    CHECK(rules.put_in_slots(character).empty());
    CHECK(character.place_in(118));
    CHECK(character.place_in(20));
    CHECK(!character.place_in(99));

    character.give(mace, 4);
    character.give(potion, 1);
    const auto left_over = rules.put_in_slots(character);
    CHECK(left_over == std::vector<Character::Carried>{{.item = mace, .amount = 3}});
    CHECK(character.carried.size() == 120);
    CHECK(character.carried[0].amount == 6);
    CHECK(rules.put_in_slots(character).empty());
}

TEST_CASE("what a player of the Steam version wears without a slot gets the one on its body, or a bag") {
    const auto items = table();
    const Inventory rules(true, items);
    Character character;
    character.carried = {{sword, 1, true}, {dagger, 1, true}, {ring, 1, true}, {ring, 1, true},
                         {ring, 1, true},  {jacket, 1, true}, {robe, 1, true}, {knives, 50, true}};
    CHECK(rules.put_in_slots(character).empty());
    std::vector<int> slots;
    for (const auto& carried : character.carried) {
        slots.push_back(carried.slot.value_or(0));
        CHECK(carried.worn == PackSlot::is_worn(*carried.slot));
    }
    CHECK(slots == std::vector<int>{PackSlot::MainHand, PackSlot::SecondHand, PackSlot::FirstRing, PackSlot::SecondRing,
                                    PackSlot::Jewellery, PackSlot::Torso, PackSlot::Armour, PackSlot::Ranged});
    CHECK(character.carried.back().amount == 50);
}

TEST_CASE("the pack of the Collector's Edition has no slots") {
    const auto items = table();
    const Inventory rules(false, items);
    auto character = character_with({sword, ring});
    character.carried[1].amount = 200;
    const auto before = character;
    CHECK(rules.put_in_slots(character).empty());
    CHECK(!rules.move(character, 0, 1));
    CHECK(character == before);
    REQUIRE(rules.put_on(character, 0));
    REQUIRE(rules.take_off(character, 0));
    CHECK(character == before);
}

TEST_CASE("a player of the Steam version moves an item to another slot") {
    const auto items = table();
    const Inventory rules(true, items);
    auto character = character_with({sword, dagger, claymore, buckler, jacket, robe, ring, ring, ring, potion, mace});
    character.skills = {{2, 1}, {3, 1}, {7, 1}, {8, 1}, {11, 1}, {16, 1}};
    REQUIRE(rules.put_in_slots(character).empty());
    const auto in = [&](std::uint16_t slot) {
        const auto place = character.place_in(slot);
        return place ? character.carried[*place].item : 0;
    };
    const auto stays = [&](std::uint16_t from, std::uint16_t to) {
        const auto before = character;
        return !rules.move(character, from, to) && character == before;
    };

    SUBCASE("from bag to bag, where the two change places") {
        CHECK(rules.move(character, 0, 60));
        CHECK(in(60) == sword);
        CHECK(in(0) == potion);
        CHECK(rules.move(character, 60, 99));
        CHECK(in(99) == sword);
        CHECK(in(60) == 0);
        CHECK(stays(98, 0));
        CHECK(stays(0, 0));
        CHECK(stays(0, 140));
        CHECK(stays(0, 405));
    }
    SUBCASE("onto the body, to the place that is its own whichever is meant") {
        CHECK(rules.move(character, 21, PackSlot::Helmet));
        CHECK(in(PackSlot::Torso) == jacket);
        CHECK(character.carried[character.place_in(PackSlot::Torso).value()].worn);
        CHECK(rules.move(character, 22, PackSlot::Torso));
        CHECK(in(PackSlot::Torso) == robe);
        CHECK(in(22) == jacket);
        CHECK(!character.carried[character.place_in(22).value()].worn);
        CHECK(stays(PackSlot::Torso, PackSlot::Boots));
        // It has no place on the body, and the mace asks for a skill.
        CHECK(stays(60, PackSlot::MainHand));
        CHECK(stays(3, PackSlot::MainHand));
    }
    SUBCASE("off the body, where only what can be worn there comes back for it") {
        REQUIRE(rules.move(character, 21, PackSlot::Torso));
        CHECK(stays(PackSlot::Torso, 0));
        CHECK(rules.move(character, PackSlot::Torso, 22));
        CHECK(in(PackSlot::Torso) == robe);
        CHECK(in(22) == jacket);
        CHECK(rules.move(character, PackSlot::Torso, 110));
        CHECK(in(PackSlot::Torso) == 0);
        CHECK(in(110) == robe);
        CHECK(worn_by(character).empty());
    }
    SUBCASE("the rings, to the place that is meant") {
        character.carried[character.place_in(40).value()].spent = 1;
        character.carried[character.place_in(41).value()].spent = 2;
        const auto spent_in = [&](std::uint16_t slot) {
            return character.carried[character.place_in(slot).value()].spent;
        };
        CHECK(rules.move(character, 40, PackSlot::SecondRing));
        CHECK(spent_in(PackSlot::SecondRing) == 1);
        CHECK(!character.place_in(PackSlot::FirstRing));
        CHECK(rules.move(character, 41, PackSlot::Belt));
        CHECK(spent_in(PackSlot::FirstRing) == 2);
        CHECK(rules.move(character, PackSlot::FirstRing, PackSlot::SecondRing));
        CHECK(spent_in(PackSlot::FirstRing) == 1);
        CHECK(spent_in(PackSlot::SecondRing) == 2);
        // The second one does not change places with a ring of a bag, but comes off.
        CHECK(stays(PackSlot::SecondRing, 42));
        CHECK(rules.move(character, PackSlot::FirstRing, 42));
        CHECK(spent_in(42) == 1);
        CHECK(rules.move(character, PackSlot::SecondRing, 41));
        // Without a place that is meant, the third takes that of the last.
        REQUIRE(rules.put_on(character, character.place_in(41).value()));
        REQUIRE(rules.put_on(character, character.place_in(42).value()));
        CHECK(spent_in(PackSlot::FirstRing) == 0);
        CHECK(spent_in(PackSlot::SecondRing) == 1);
        CHECK(spent_in(42) == 2);
        CHECK(!rules.put_on(character, character.place_in(PackSlot::SecondRing).value()));
    }
    SUBCASE("the weapons, each in the hand that is meant if it can be there") {
        CHECK(rules.move(character, 0, PackSlot::SecondHand));
        CHECK(in(PackSlot::MainHand) == sword);
        CHECK(rules.move(character, 1, PackSlot::SecondHand));
        CHECK(in(PackSlot::SecondHand) == dagger);
        CHECK(odl::rules::carried_in_hand(character, items)->item == sword);
        CHECK(odl::rules::carried_in_second_hand(character, items)->item == dagger);
        // The sword cannot be in the second hand.
        CHECK(stays(PackSlot::SecondHand, PackSlot::MainHand));
        CHECK(stays(PackSlot::MainHand, PackSlot::SecondHand));
        CHECK(rules.move(character, PackSlot::MainHand, 0));
        CHECK(odl::rules::carried_in_hand(character, items) == nullptr);
        CHECK(odl::rules::carried_in_second_hand(character, items)->item == dagger);
        CHECK(rules.move(character, PackSlot::SecondHand, PackSlot::MainHand));
        CHECK(in(PackSlot::MainHand) == dagger);
        CHECK(in(PackSlot::SecondHand) == 0);
        character.skills[49] = 1;
        CHECK(rules.move(character, 0, PackSlot::SecondHand));
        CHECK(rules.move(character, PackSlot::MainHand, PackSlot::SecondHand));
        CHECK(in(PackSlot::MainHand) == sword);
        CHECK(in(PackSlot::SecondHand) == dagger);
    }
    SUBCASE("a weapon for two hands, which sends the shield to a bag, and the other way round") {
        CHECK(rules.move(character, 20, PackSlot::SecondHand));
        CHECK(rules.move(character, 2, PackSlot::MainHand));
        CHECK(in(PackSlot::MainHand) == claymore);
        CHECK(in(PackSlot::SecondHand) == 0);
        CHECK(in(20) == buckler);
        CHECK(rules.move(character, 20, PackSlot::SecondHand));
        CHECK(in(PackSlot::SecondHand) == buckler);
        CHECK(in(PackSlot::MainHand) == 0);
        CHECK(in(2) == claymore);
        // With both hands full it takes the slot of neither.
        CHECK(rules.move(character, 0, PackSlot::MainHand));
        CHECK(rules.move(character, 2, PackSlot::MainHand));
        CHECK(in(2) == sword);
        CHECK(in(20) == buckler);
    }
    SUBCASE("only when there is a slot for what comes off besides") {
        REQUIRE(rules.move(character, 20, PackSlot::SecondHand));
        REQUIRE(rules.move(character, 0, PackSlot::MainHand));
        character.give(trinket, 200);
        CHECK(rules.put_in_slots(character).size() == 1);
        CHECK(stays(2, PackSlot::MainHand));
        CHECK(!rules.put_on(character, character.place_in(2).value()));
        CHECK(!rules.take_off(character, character.place_in(PackSlot::SecondHand).value()));
        CHECK(in(PackSlot::SecondHand) == buckler);
        // What changes places with it needs none.
        character.skills[2] = 1;
        CHECK(rules.move(character, 1, PackSlot::MainHand));
        CHECK(in(1) == sword);
        const auto in_the_way = static_cast<std::ptrdiff_t>(character.place_in(50).value());
        character.carried.erase(character.carried.begin() + in_the_way);
        CHECK(rules.take_off(character, character.place_in(PackSlot::SecondHand).value()));
        CHECK(in(50) == buckler);
    }
}

TEST_CASE("what flies from a player's hand is the arrow that its bow names, or the weapon that it throws") {
    auto items = table();
    auto& arrow_of_the_bow = items.items[bow - 1].projectile_item;
    arrow_of_the_bow = letter;
    Character character;
    character.carried = {{sword, 1, true}, {bow, 1, true}};
    CHECK(odl::rules::missile_in_hand(character, items) == 0);
    character.ranged_in_hand = true;
    CHECK(odl::rules::missile_in_hand(character, items) == letter);
    arrow_of_the_bow = letter + 1;
    CHECK(odl::rules::missile_in_hand(character, items) == 0);
    arrow_of_the_bow = 0;
    CHECK(odl::rules::missile_in_hand(character, items) == 0);
    character.carried[1].item = knives;
    CHECK(odl::rules::missile_in_hand(character, items) == knives);
}

TEST_CASE("the bonuses of what a player wears count in its attributes, its strike, its damage and its delay") {
    const auto items = table();
    Character character = character_with({jacket, sword});
    character.attributes = {30, 30, 30, 30, 30, 30};
    character.carried[0].make = odl::data::ItemMake{0, 0, {{Attribute::Strength + 1, 5}, {Attribute::Strength + 1, 2}}};
    // Kinds 7 to 12: armour, dodge or parry, strike, critical hits, attack delay and damage.
    character.carried[1].make = odl::data::ItemMake{0, 0, {{7, 3}, {8, 4}, {9, 6}, {11, 50}, {12, 9}}};
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const odl::rules::CombatRules combat_rules(steam);
        const auto bare = combat_rules.player_fighter(character, items);
        const auto waits = combat_rules.attack_delay(character, items);
        auto dressed = character;
        dressed.carried[0].worn = dressed.carried[1].worn = true;
        CHECK(odl::rules::attribute_in_use(dressed, Attribute::Strength) == 37);
        CHECK(odl::rules::attribute_in_use(dressed, Attribute::Intellect) == 30);
        const auto with = combat_rules.player_fighter(dressed, items);
        CHECK(with.strength == bare.strength + 7);
        CHECK(with.armour == bare.armour + 3);
        CHECK(with.parry == bare.parry + (steam ? 0 : 4));
        CHECK(with.dodge == bare.dodge + (steam ? 4 : 0));
        CHECK(with.strike == bare.strike + 12);
        CHECK(with.damage_bonus_percent == bare.damage_bonus_percent + (steam ? 0 : 7));
        CHECK(combat_rules.attack_delay(dressed, items) == doctest::Approx(waits + 0.05F));
        const auto& in_hand = *odl::rules::carried_in_hand(dressed, items);
        CHECK(combat_rules.weapon(items.item(sword), in_hand.make).damage.base == items.item(sword).damage.base + 9);
    }
}

TEST_CASE("a player that takes off what adds to its Vitality keeps no more hit points than it can have") {
    const auto items = table();
    const Inventory rules(true, items);
    const odl::rules::CombatRules combat_rules(true);
    auto character = character_with({ring});
    character.attributes = {30, 30, 30, 30, 30, 30};
    character.skills[40] = 1;
    character.carried[0].make =
        odl::data::ItemMake{0, 0, {{Attribute::Vitality + 1, 40}, {Attribute::Intellect + 1, 40}}};
    rules.put_on(character, 0);
    character.hit_points = combat_rules.max_hit_points(character);
    character.mana = combat_rules.max_mana(character);
    const auto before = character;
    rules.take_off(character, 0);
    CHECK(character.hit_points == combat_rules.max_hit_points(character));
    CHECK(character.mana == combat_rules.max_mana(character));
    CHECK(character.hit_points < before.hit_points);
    CHECK(character.mana < before.mana);
}

TEST_CASE("a potion gives health back, by its record or by a part of the most that the player can have") {
    const auto items = table();
    std::minstd_rand random(1);
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        const odl::rules::CombatRules combat_rules(steam);
        auto character = character_with({potion, large_potion, letter});
        character.level = 30;
        character.attributes = {60, 60, 60, 60, 200, 60};
        character.carried[0].amount = 2;
        const int max_points = combat_rules.max_hit_points(character);
        REQUIRE(max_points > 300);
        CHECK(rules.can_use(character, 0));
        CHECK(!rules.can_use(character, 2));
        CHECK(!rules.can_use(character, 3));
        CHECK(rules.use(character, 0, random).busy == doctest::Approx(1.8F));
        CHECK(character.hit_points == 1 + (steam ? std::max(40, max_points * 15 / 100) : 40));
        CHECK(character.carried[0].amount == 1);
        CHECK(character.carried[0].cooldown == 15.0F);
        CHECK(!rules.can_use(character, 0));
        character.carried[0].cooldown = 0.0F;

        // The last one leaves the list, and nothing heals past the most.
        rules.use(character, 0, random);
        CHECK(character.carried.size() == 2);
        character.hit_points = max_points - 5;
        const int healed = rules.use(character, 0, random).healed;
        CHECK(character.hit_points == max_points);
        CHECK(healed > 5);
    }
    // An alchemist gets a tenth more, and sometimes one point besides.
    const Inventory rules(false, items);
    bool with_a_point_more = false;
    for (int i = 0; i < 50; ++i) {
        auto character = character_with({potion});
        character.attributes[Attribute::Vitality] = 60;
        character.heraldries = 1U << 10U;
        rules.use(character, 0, random);
        CHECK((character.hit_points == 45 || character.hit_points == 46));
        with_a_point_more = with_a_point_more || character.hit_points == 46;
    }
    CHECK(with_a_point_more);
}

TEST_CASE("a crystal of the Collector's Edition takes its charges and fills every other crystal") {
    auto items = table();
    auto& filling = items.items[crystal - 1];
    filling.quantity = filling.charges_per_use = 100;
    auto& other = items.items[letter - 1];
    other.category = ItemRecord::Crystal;
    other.quantity = 100;
    const Inventory rules(false, items);
    std::minstd_rand random(1);
    auto character = character_with({crystal, letter, crystal});
    character.carried[1].spent = 90;
    character.carried[2].spent = 40;
    REQUIRE(rules.can_use(character, 0));
    CHECK(rules.use(character, 0, random).busy == doctest::Approx(2.75F));
    CHECK(character.carried[0].spent == 100);
    CHECK(character.carried[1].spent == 0);
    CHECK(character.carried[2].spent == 40);
    CHECK(!rules.can_use(character, 0));
}

TEST_CASE("a ring of the Collector's Edition that cures takes a charge and stays") {
    auto items = table();
    auto& cures = items.items[letter - 1];
    cures.category = ItemRecord::Jewellery;
    cures.invoke = ItemRecord::by_charges;
    cures.use_effect = ItemRecord::Cure;
    cures.use_parameter = 3;
    cures.quantity = 2;
    const Inventory rules(false, items);
    std::minstd_rand random(1);
    auto character = character_with({letter});
    for (const int spent : {1, 2}) {
        REQUIRE(rules.can_use(character, 0));
        rules.use(character, 0, random);
        REQUIRE(character.carried.size() == 1);
        CHECK(character.carried[0].spent == spent);
        character.carried[0].cooldown = 0;
    }
    CHECK(!rules.can_use(character, 0));
}

TEST_CASE("only the Steam release has mana, which its potions and crystals give back") {
    const auto items = table();
    std::minstd_rand random(1);
    const Inventory rules(true, items);
    auto character = character_with({mana_potion, crystal});
    character.level = 30;
    character.attributes = {60, 200, 60, 60, 60, 60};
    CHECK(!Inventory(false, items).can_use(character, 0));
    CHECK(!Inventory(false, items).can_use(character, 1));
    const int max_points = odl::rules::CombatRules(true).max_mana(character);
    REQUIRE(max_points > 100);
    CHECK(rules.use(character, 1, random).busy == doctest::Approx(1.5F));
    // A crystal is not used up.
    REQUIRE(character.carried.size() == 2);
    CHECK(character.carried[1].amount == 1);
    CHECK(character.mana == max_points);
    CHECK(character.carried[1].cooldown == 600.0F);
    CHECK(!rules.can_use(character, 1));
    character.mana = 0;
    CHECK(rules.use(character, 0, random).busy == doctest::Approx(1.8F));
    CHECK(character.mana == std::min(max_points, std::max(100, max_points * 35 / 100)));
}

TEST_CASE("a player drops a part of a stack in the Collector's Edition, and all of it in the Steam release") {
    auto items = table();
    items.items[potion - 1].flags = ItemRecord::Stackable;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        auto character = character_with({potion});
        character.carried[0].amount = 5;
        const int most = steam ? 1 : 5;
        CHECK(rules.max_drop(character, 0) == most);
        for (const int amount : {-1, 0, most + 1}) {
            CHECK(!rules.drop(character, 0, amount));
        }
        CHECK(!rules.drop(character, 1, 1));
        if (steam) {
            CHECK(rules.drop(character, 0, 1) == Carried{potion, 5});
        } else {
            CHECK(rules.drop(character, 0, 2) == Carried{potion, 2});
            CHECK(character.carried == std::vector<Carried>{{potion, 3}});
            CHECK(rules.drop(character, 0, 3) == Carried{potion, 3});
        }
        CHECK(character.carried.empty());
    }
}

TEST_CASE("crystals, runes and rune spells are dropped as a whole, and what is no stack one at a time") {
    auto items = table();
    const Inventory rules(false, items);
    auto& stack = items.items[crystal - 1];
    stack.flags = ItemRecord::Stackable;
    stack.quantity = 100;
    for (const auto category : {ItemRecord::Crystal, ItemRecord::Rune, ItemRecord::RuneSpell}) {
        CAPTURE(category);
        stack.category = category;
        auto character = character_with({crystal});
        const Carried crystals{.item = crystal, .amount = 3, .spent = 130, .recharging = 1.5F};
        character.carried[0] = crystals;
        CHECK(rules.max_drop(character, 0) == 1);
        CHECK(rules.drop(character, 0, 1) == crystals);
        CHECK(character.carried.empty());
    }

    items.items[ring - 1].quantity = 3;
    auto character = character_with({ring});
    character.carried[0].amount = 2;
    character.carried[0].spent = 4;
    CHECK(rules.max_drop(character, 0) == 1);
    CHECK(rules.drop(character, 0, 1) == Carried{.item = ring, .spent = 3});
    CHECK(character.carried == std::vector<Carried>{{.item = ring, .spent = 1}});
}

TEST_CASE("a player drops nothing that is worn, bound to it, learned, or without a charge") {
    auto items = table();
    items.items[letter - 1].flags = ItemRecord::QuestItem;
    items.items[belt - 1].flags = ItemRecord::BoundToOwner;
    items.items[crystal - 1].category = ItemRecord::NetherSpell;
    items.items[crystal - 1].flags = ItemRecord::Stackable;
    const Inventory rules(false, items);
    auto character = character_with({sword, letter, belt, mana_potion, crystal, jacket});
    character.carried[0].worn = true;
    character.carried[3].learned = true;
    character.carried[4].amount = 0;
    for (std::size_t place = 0; place < 5; ++place) {
        CAPTURE(place);
        CHECK(rules.max_drop(character, place) == 0);
        CHECK(!rules.drop(character, place, 1));
    }
    // What is worn can be parted with, once it is taken off.
    for (const auto& [place, can] : {std::pair{0, true}, {1, false}, {2, false}, {99, false}}) {
        CAPTURE(place);
        CHECK(rules.can_part_with(character, static_cast<std::size_t>(place)) == can);
    }
    CHECK(rules.max_drop(character, 5) == 1);
    CHECK(character.carried.size() == 6);
}

TEST_CASE("only spellbooks with their charge are dropped") {
    auto items = table();
    auto& book = items.items[letter - 1];
    book.category = ItemRecord::ArcaneSpell;
    book.flags = ItemRecord::Stackable;
    book.quantity = 1;
    const Inventory rules(false, items);
    auto character = character_with({letter});
    character.carried[0].amount = 5;
    character.carried[0].spent = 2;
    CHECK(rules.max_drop(character, 0) == 3);
    CHECK(rules.drop(character, 0, 2) == Carried{letter, 2});
    CHECK(character.carried == std::vector<Carried>{{.item = letter, .amount = 3, .spent = 2}});
    CHECK(rules.drop(character, 0, 1) == Carried{letter, 1});
    CHECK(rules.max_drop(character, 0) == 0);
}

TEST_CASE("a second one of a weapon, a piece of armour, a shield, jewellery or a key is set aside") {
    auto items = table();
    items.items[letter - 1].category = ItemRecord::Key;
    items.items[potion - 1].flags = ItemRecord::Stackable;
    items.items[trinket - 1].flags = ItemRecord::ExemptFromDuplicateCheck;
    const Inventory rules(false, items);
    auto character = character_with({sword, jacket, potion, ring, letter, trinket, trinket, buckler, sword, ring});
    character.carried[1].amount = 3;
    character.carried[2].amount = 5;
    character.carried[9].worn = true;
    CHECK(rules.set_duplicates_aside(character));
    const std::vector<Carried> expected{{sword, 1, false},
                                        {jacket, 1, false},
                                        {.item = jacket, .duplicate = true},
                                        {.item = jacket, .duplicate = true},
                                        {potion, 5, false},
                                        {.item = ring, .duplicate = true},
                                        {letter, 1, false},
                                        {trinket, 1, false},
                                        {trinket, 1, false},
                                        {buckler, 1, false},
                                        {.item = sword, .duplicate = true},
                                        {ring, 1, true}};
    CHECK(character.carried == expected);
    CHECK(!rules.set_duplicates_aside(character));
    CHECK(character.carried == expected);
    CHECK(!rules.can_put_on(character, 2));

    // One that is worn stays, and one that is given is not added to those set aside.
    character.carried = {{ring, 1, true}, {ring, 1, true}, {.item = sword, .duplicate = true}};
    CHECK(!rules.set_duplicates_aside(character));
    character.give(sword);
    CHECK(character.carried.back() == Carried{sword, 1, false});
    CHECK(!rules.set_duplicates_aside(character));

    CHECK(!rules.keep_duplicate(character, 2));
    CHECK(!rules.keep_duplicate(character, 3));
    CHECK(rules.drop(character, 2, 1) == Carried{sword, 1, false});
    character.carried[2].duplicate = true;
    CHECK(rules.keep_duplicate(character, 2));
    CHECK(character.carried[2] == Carried{sword, 1, false});

    character = character_with({sword, sword});
    CHECK(!Inventory(true, items).set_duplicates_aside(character));
    CHECK(character == character_with({sword, sword}));
}

TEST_CASE("a player keeps eighteen items that it set aside, and loses the cheapest when there is one more") {
    auto items = table();
    items.items[sword - 1].value = 20;
    items.items[jacket - 1].value = 10;
    const Inventory rules(false, items);
    auto character = character_with({potion, sword, jacket});
    for (int i = 0; i < 18; ++i) {
        character.carried.push_back({.item = i == 5 || i == 7 ? jacket : sword, .duplicate = true});
    }
    CHECK(!rules.discard_a_duplicate(character));
    character.carried.push_back({.item = sword, .duplicate = true});
    CHECK(rules.discard_a_duplicate(character) == Carried{.item = jacket, .duplicate = true});
    CHECK(character.carried.size() == 21);
    CHECK(character.carried[8].item == sword);
    CHECK(character.carried[9].item == jacket);
    CHECK(!rules.discard_a_duplicate(character));
}

TEST_CASE("the price of an item goes by its condition, and that of a stack by how much of it is meant") {
    auto items = table();
    const auto number = std::numeric_limits<std::uint32_t>::max();
    items.items[sword - 1].value = 1000;
    items.items[sword - 1].durability = 40;
    items.items[letter - 1].value = number;
    auto& stack = items.items[potion - 1];
    stack.value = 30;
    stack.flags = ItemRecord::Stackable;
    const Inventory rules(false, items);
    auto character = character_with({sword, potion, letter});
    character.carried[1].amount = 7;
    CHECK(rules.price_of(character, 0, 1) == 1000);
    character.carried[0].condition = 13;
    CHECK(rules.price_of(character, 0, 1) == 325);
    CHECK(rules.price_of(character, 2, 1) == std::numeric_limits<std::int32_t>::max());
    CHECK(rules.price_of(character, 3, 1) == 0);

    CHECK(rules.price_of(character, 1, 2) == 60);
    stack.quantity = 20;
    CHECK(rules.price_of(character, 1, 2) == 3);
    stack.category = ItemRecord::RuneSpell;
    CHECK(rules.price_of(character, 1, 2) == 30);
    // The price of crystals and runes is that of all of them.
    for (const auto category : {ItemRecord::Crystal, ItemRecord::Rune}) {
        stack.category = category;
        stack.durability = 100;
        CHECK(rules.price_of(character, 1, 1) == 210);
    }
}

TEST_CASE("the chance to identify an item goes by the skill, the level of the item and how tired the player is") {
    auto items = table();
    items.items[sword - 1].identify_level = 5;
    const Inventory rules(false, items);
    struct Row {
        int skill;
        int tired;
        int chance;
    };
    for (const auto& [skill, tired, chance] : std::initializer_list<Row>{
             {6, 0, 100}, {5, 0, 100}, {4, 0, 50}, {3, 0, 25}, {2, 0, 0}, {0, 0, 0},
             {6, 1, 100}, {5, 1, 0}, {5, 2, 0}, {4, 1, 0}, {20, 15, 100}, {20, 16, 0}}) {
        CAPTURE(skill);
        CAPTURE(tired);
        auto character = character_with({sword});
        character.skills[28] = skill;
        character.identify_fatigue.points = tired;
        CHECK(rules.identify_chance(character, 0) == chance);
        CHECK(Inventory(true, items).identify_chance(character, 0) == 0);
        CHECK(rules.identify_chance(character, 1) == 0);
    }
}

TEST_CASE("a player identifies all items of a kind at once, and a try that fails tires it") {
    auto items = table();
    items.items[sword - 1].identify_level = 5;
    const Inventory rules(false, items);
    std::minstd_rand random(1);
    auto unknown = character_with({sword, dagger, sword});
    for (auto& each : unknown.carried) {
        each.identified = false;
    }
    unknown.identify_fatigue.clock = 9;

    auto character = unknown;
    character.skills[28] = 2;
    CHECK(!rules.identify(character, 0, random));
    CHECK(character.identify_fatigue == unknown.identify_fatigue);

    int worked = 0;
    for (int i = 0; i < 1000; ++i) {
        character = unknown;
        character.skills[28] = 4;
        const bool works = rules.identify(character, 0, random);
        worked += works ? 1 : 0;
        CHECK(character.carried[0].identified == works);
        CHECK(!character.carried[1].identified);
        CHECK(character.carried[2].identified == works);
        CHECK(character.identify_fatigue == (works ? unknown.identify_fatigue : Character::Fatigue{5}));
        // Neither one that is tired nor one that knows the item tries again.
        CHECK(!rules.identify(character, 0, random));
    }
    CHECK(worked == doctest::Approx(500).epsilon(0.1));
    CHECK(!Inventory(true, items).identify(unknown, 0, random));
}

TEST_CASE("a player recognises what needs no identifying, and what it carries an identified one of") {
    auto items = table();
    items.items[sword - 1].identify_level = items.items[dagger - 1].identify_level = 5;
    items.items[dagger - 1].flags |= ItemRecord::AlwaysIdentified;
    items.items[mace - 1].quality = ItemRecord::rolled_quality;
    auto character = character_with({sword, mace});
    character.carried[0].identified = false;
    CHECK(odl::rules::recognises(character, items, ring));
    CHECK(odl::rules::recognises(character, items, dagger));
    CHECK(!odl::rules::recognises(character, items, sword));
    character.carried[0].identified = true;
    CHECK(odl::rules::recognises(character, items, sword));
    // Each of these is rolled anew.
    CHECK(!odl::rules::recognises(character, items, mace));
}

TEST_CASE("what identifying and mending tire a player by goes off with time, and faster with the skill") {
    Character character;
    character.identify_fatigue = character.repair_fatigue = {10};
    // Without the skills: one point in 720 seconds of Identify, and none of Repair.
    odl::rules::recover_from_fatigue(character, 719.0F);
    CHECK(character.identify_fatigue == Character::Fatigue{10, 719.0F});
    odl::rules::recover_from_fatigue(character, 2.0F);
    CHECK(character.identify_fatigue == Character::Fatigue{9, 1.0F});
    CHECK(character.repair_fatigue == Character::Fatigue{10});

    character.skills = {{21, 2}, {28, 3}};
    character.identify_fatigue = character.repair_fatigue = {10};
    odl::rules::recover_from_fatigue(character, 185.0F);
    CHECK(character.identify_fatigue == Character::Fatigue{9, 5.0F});
    CHECK(character.repair_fatigue == Character::Fatigue{9, 5.0F});
    odl::rules::recover_from_fatigue(character, 10'000.0F);
    CHECK(character.identify_fatigue == Character::Fatigue{});
    CHECK(character.repair_fatigue == Character::Fatigue{});
}

TEST_CASE("a player of the Collector's Edition mends ten points for each level of Repair, and tires by them") {
    auto items = table();
    items.items[sword - 1].durability = 200;
    const Inventory rules(false, items);
    auto character = character_with({sword, dagger});
    character.carried[0].condition = 100;
    CHECK(rules.worn_off(character, 0) == 100);
    CHECK(rules.mendable(character, 0) == 0);
    CHECK(!rules.asks_for_mending(character, 0));
    CHECK(rules.percent_once_mended(character, 0) == 50);
    CHECK(!rules.mend(character, 0));

    character.skills[21] = 3;
    character.repair_fatigue = {5, 60.0F};
    CHECK(rules.mendable(character, 0) == 25);
    CHECK(rules.percent_once_mended(character, 0) == 63);
    CHECK(rules.mend(character, 0));
    CHECK(character.carried[0].condition == 125);
    CHECK(character.repair_fatigue == Character::Fatigue{30});
    CHECK(rules.mendable(character, 0) == 0);
    CHECK(rules.asks_for_mending(character, 0));
    CHECK(!rules.mend(character, 0));

    // No more than has worn off, and nothing of what is whole or does not wear.
    character.repair_fatigue = {};
    character.carried[0].condition = 190;
    CHECK(rules.mendable(character, 0) == 10);
    CHECK(rules.percent_once_mended(character, 0) == 100);
    CHECK(rules.mend(character, 0));
    CHECK(!character.carried[0].condition);
    CHECK(character.repair_fatigue == Character::Fatigue{10});
    for (const std::size_t place : {0, 1, 2}) {
        CAPTURE(place);
        CHECK(rules.worn_off(character, place) == 0);
        CHECK(rules.percent_once_mended(character, place) == 100);
        CHECK(!rules.asks_for_mending(character, place));
        CHECK(!rules.mend(character, place));
    }

    // A broken one.
    character.carried[0].condition = 0;
    CHECK(rules.mend(character, 0));
    CHECK(character.carried[0].condition == 20);

    character.repair_fatigue = {};
    CHECK(Inventory(true, items).mendable(character, 0) == 0);
    CHECK(!Inventory(true, items).mend(character, 0));
}

TEST_CASE("a repair kit of the Steam release mends by its level and the skill, and may be used up") {
    enum : std::size_t { kit, blade };
    auto items = table();
    auto& tool = items.items[letter - 1];
    tool.category = ItemRecord::Tool;
    tool.kind = 1;
    tool.level = 2;
    items.items[sword - 1].durability = 200;
    auto character_rules = test_character_rules(true);
    character_rules.skills.resize(36);
    const odl::rules::Growth growth(true, character_rules);
    const Inventory rules(true, items);
    std::minstd_rand random(1);
    auto worn_down = character_with({letter, sword});
    worn_down.level = 5;
    worn_down.carried[kit].amount = 2;
    worn_down.carried[blade].condition = 100;
    using KitMend = Inventory::KitMend;
    const auto mend = [&](Character& character) {
        return rules.mend_with_kit(character, kit, blade, growth, random) != KitMend::Failed;
    };

    SUBCASE("without the skill, and with a kit that mends all that it can, which is always used up") {
        auto character = worn_down;
        CHECK(mend(character));
        CHECK(character.carried == std::vector<Carried>{{letter, 1}, {.item = sword, .condition = 150}});
        CHECK(character.skill_experience.empty());
        CHECK(mend(character));
        CHECK(character.carried == std::vector<Carried>{{sword, 1}});
        CHECK(character.repair_fatigue == Character::Fatigue{});
    }
    SUBCASE("with the skill, which gains from it") {
        auto character = worn_down;
        character.skills[35] = 3;
        CHECK(mend(character));
        CHECK(character.carried[blade].condition == 165);
        CHECK(character.skill_experience[35] >= 5);
        CHECK(character.skill_experience[35] < 15);
    }
    SUBCASE("the less it mends, the more often the kit stays") {
        int used_up = 0;
        for (int i = 0; i < 1000; ++i) {
            auto character = worn_down;
            character.carried[blade].condition = 190;
            const auto result = rules.mend_with_kit(character, kit, blade, growth, random);
            CHECK(!character.carried.back().condition);
            CHECK(result == (character.carried[kit].amount == 1 ? KitMend::KitUsedUp : KitMend::KitLeft));
            used_up += result == KitMend::KitUsedUp ? 1 : 0;
        }
        CHECK(used_up == doctest::Approx(200).epsilon(0.2));
    }
    SUBCASE("only weapons, armour and shields that have worn, and only with a repair kit") {
        auto character = worn_down;
        const auto refuses = [&](const Inventory& by) {
            const auto before = character;
            return by.mend_with_kit(character, kit, blade, growth, random) == KitMend::Failed && character == before;
        };
        CHECK(refuses(Inventory(false, items)));
        for (const auto [category, mends] : {std::pair{ItemRecord::Jewellery, false}, {ItemRecord::Armour, true},
                                             {ItemRecord::Shield, true}}) {
            CAPTURE(category);
            items.items[sword - 1].category = category;
            character = worn_down;
            CHECK(refuses(rules) == !mends);
        }
        character = worn_down;
        character.carried[blade].condition.reset();
        CHECK(refuses(rules));
        character = worn_down;
        tool.kind = 0;
        CHECK(refuses(rules));
        character.carried.pop_back();
        CHECK(refuses(rules));
    }
}
