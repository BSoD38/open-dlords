#include <doctest/doctest.h>

#include "engine/rules/combat.h"
#include "engine/rules/inventory.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <vector>

namespace {

using odl::data::Attribute;
using odl::data::Character;
using odl::data::ItemRecord;
using odl::rules::Inventory;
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

Character member_with(std::initializer_list<std::int32_t> items) {
    Character member;
    member.hit_points = 1;
    for (const auto item : items) {
        member.carried.push_back({item, 1, false});
    }
    return member;
}

Numbers worn_by(const Character& member) {
    Numbers worn;
    for (const auto& carried : member.carried) {
        if (carried.worn) {
            worn.push_back(carried.item);
        }
    }
    return worn;
}

// Puts on the items with these numbers, one after the other.
void put_on(const Inventory& rules, Character& member, std::initializer_list<std::int32_t> items) {
    for (const auto item : items) {
        for (std::size_t place = 0; place < member.carried.size(); ++place) {
            if (member.carried[place].item == item && !member.carried[place].worn) {
                rules.put_on(member, place);
                break;
            }
        }
    }
}

} // namespace

TEST_CASE("what a member puts on replaces what it wears on the same part of the body") {
    const auto items = table();
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        auto member = member_with({jacket, second_jacket, robe, buckler, belt, trinket, letter});
        member.skills = {{11, 1}, {12, 1}, {16, 1}};
        put_on(rules, member, {jacket, buckler, belt});
        CHECK(worn_by(member) == Numbers{jacket, buckler, belt});
        put_on(rules, member, {second_jacket});
        CHECK(worn_by(member) == Numbers{second_jacket, buckler, belt});
        // Only in the Steam release are robes worn on the torso.
        put_on(rules, member, {robe});
        CHECK(worn_by(member) ==
              (steam ? Numbers{robe, buckler, belt} : Numbers{second_jacket, robe, buckler, belt}));

        // Only the Collector's Edition has room for trinkets. A letter cannot be worn, and neither can what is not
        // there.
        CHECK(rules.can_put_on(member, 5) == !steam);
        CHECK(!rules.can_put_on(member, 6));
        CHECK(!rules.can_put_on(member, 7));
        CHECK(!rules.can_put_on(member, 3));
        rules.take_off(member, 3);
        CHECK(!member.carried[3].worn);
        CHECK(rules.can_put_on(member, 3));
        rules.take_off(member, 7);
    }
}

TEST_CASE("a member wears four rings in the Collector's Edition and two in the Steam release") {
    const auto items = table();
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        auto member = member_with({ring, ring, ring, ring, ring});
        const std::size_t room = steam ? 2 : 4;
        for (std::size_t i = 0; i < room; ++i) {
            rules.put_on(member, i);
        }
        CHECK(worn_by(member).size() == room);
        // One more takes the place of the last.
        rules.put_on(member, 4);
        CHECK(worn_by(member).size() == room);
        CHECK(member.carried[0].worn);
        CHECK(!member.carried[room - 1].worn);
        CHECK(member.carried[4].worn);
    }
}

TEST_CASE("a member takes one item off a stack to wear it, and a whole stack of thrown weapons") {
    const auto items = table();
    const Inventory rules(false, items);
    auto member = member_with({ring, knives});
    member.carried[0].amount = 3;
    member.carried[1].amount = 50;
    rules.put_on(member, 0);
    CHECK(member.carried == std::vector<Character::Carried>{{ring, 2, false}, {ring, 1, true}, {knives, 50, false}});
    rules.put_on(member, 2);
    CHECK(member.carried[2] == Character::Carried{knives, 50, true});
    CHECK(member.carried.size() == 3);
}

TEST_CASE("the Steam release lets a member put on only what it has the skill or the sex for") {
    auto items = table();
    const Inventory steam(true, items);
    const Inventory collectors(false, items);
    auto member = member_with({sword, claymore, bow, knives, staff, buckler, jacket, belt, ring});
    const auto allowed = [&](const Inventory& rules) {
        Numbers numbers;
        for (std::size_t place = 0; place < member.carried.size(); ++place) {
            if (rules.can_put_on(member, place)) {
                numbers.push_back(member.carried[place].item);
            }
        }
        return numbers;
    };
    CHECK(allowed(collectors).size() == member.carried.size());
    CHECK(allowed(steam) == Numbers{staff, ring});
    steam.put_on(member, 0);
    CHECK(worn_by(member).empty());
    member.skills = {{3, 1}, {9, 1}, {16, 1}, {12, 1}};
    CHECK(allowed(steam) == Numbers{sword, knives, staff, buckler, belt, ring});
    member.skills = {{3, 1}, {7, 1}, {10, 1}, {11, 1}};
    CHECK(allowed(steam) == Numbers{sword, claymore, bow, staff, jacket, ring});

    items.items[staff - 1].flags |= ItemRecord::FemaleOnly;
    CHECK(!steam.can_put_on(member, 4));
    CHECK(collectors.can_put_on(member, 4));
    member.is_female = true;
    CHECK(steam.can_put_on(member, 4));
}

TEST_CASE("the weapons of a member in the Collector's Edition") {
    const auto items = table();
    const Inventory rules(false, items);
    const auto in_hand = [&](const Character& member) {
        const auto* held = odl::rules::carried_in_hand(member, items);
        return held != nullptr ? held->item : 0;
    };

    SUBCASE("one replaces another, and a weapon for two hands leaves the shield on") {
        auto member = member_with({sword, buckler, mace, claymore});
        put_on(rules, member, {sword, buckler, mace});
        CHECK(worn_by(member) == Numbers{buckler, mace});
        CHECK(odl::rules::weapon_stance(member, items, kung_fu) == 4);
        put_on(rules, member, {claymore});
        CHECK(worn_by(member) == Numbers{buckler, claymore});
        put_on(rules, member, {sword});
        CHECK(worn_by(member) == Numbers{sword, buckler});
    }
    SUBCASE("light ones are held in pairs with a skill, and medium ones with another") {
        auto member = member_with({sword, dagger, second_sword, claymore});
        put_on(rules, member, {sword, dagger});
        CHECK(worn_by(member) == Numbers{dagger});
        member.skills[7] = 1;
        put_on(rules, member, {sword});
        // The dagger goes to the other hand, for a sword cannot be there.
        CHECK(worn_by(member) == Numbers{sword, dagger});
        CHECK(in_hand(member) == sword);
        CHECK(odl::rules::weapon_stance(member, items, kung_fu) == 3);
        put_on(rules, member, {second_sword});
        CHECK(worn_by(member) == Numbers{second_sword, dagger});
        CHECK(in_hand(member) == second_sword);
        member.skills[8] = 1;
        put_on(rules, member, {sword});
        CHECK(worn_by(member) == Numbers{second_sword, sword});
        CHECK(in_hand(member) == second_sword);
        // A weapon for two hands replaces both.
        put_on(rules, member, {claymore});
        CHECK(worn_by(member) == Numbers{claymore});
        put_on(rules, member, {dagger});
        CHECK(worn_by(member) == Numbers{dagger});
    }
    SUBCASE("a ranged one is worn beside a melee weapon, and is swapped with it or with the bare hands") {
        auto member = member_with({knives, bow, sword});
        rules.swap_weapons(member);
        CHECK(!member.ranged_in_hand);
        put_on(rules, member, {knives, bow});
        CHECK(worn_by(member) == Numbers{bow});
        CHECK(in_hand(member) == bow);
        CHECK(odl::rules::holds_ranged_weapon(member, items));
        CHECK(odl::rules::weapon_stance(member, items, kung_fu) == 0);
        rules.swap_weapons(member);
        CHECK(in_hand(member) == 0);
        rules.swap_weapons(member);
        put_on(rules, member, {sword});
        CHECK(worn_by(member) == Numbers{bow, sword});
        CHECK(in_hand(member) == sword);
        rules.swap_weapons(member);
        CHECK(in_hand(member) == bow);
        CHECK(odl::rules::weapon_stance(member, items, kung_fu) == 1);
        rules.take_off(member, 1);
        CHECK(in_hand(member) == sword);
        CHECK(!member.ranged_in_hand);
    }
}

TEST_CASE("the weapons of a member in the Steam release") {
    const auto items = table();
    const Inventory rules(true, items);
    auto member = member_with({sword, dagger, second_sword, claymore, buckler, bow});
    member.skills = {{2, 1}, {3, 1}, {7, 1}, {10, 1}, {16, 1}};
    const auto in_hand = [&] {
        const auto* held = odl::rules::carried_in_hand(member, items);
        return held != nullptr ? held->item : 0;
    };

    SUBCASE("a second one is held when the player says so, by a member with the skill, and not with a shield") {
        CHECK(!rules.can_put_on(member, 1, Hand::Second));
        put_on(rules, member, {buckler, sword});
        CHECK(!rules.can_put_on(member, 1, Hand::Second));
        member.skills[8] = 1;
        CHECK(rules.can_put_on(member, 1, Hand::Second));
        CHECK(!rules.can_put_on(member, 2, Hand::Second));
        CHECK(!rules.can_put_on(member, 4, Hand::Second));
        rules.put_on(member, 1, Hand::Second);
        CHECK(worn_by(member) == Numbers{sword, dagger});
        CHECK(in_hand() == sword);
        put_on(rules, member, {buckler});
        CHECK(worn_by(member) == Numbers{sword, buckler});
        put_on(rules, member, {dagger});
        CHECK(worn_by(member) == Numbers{dagger, buckler});
    }
    SUBCASE("one for two hands leaves no room for a shield or a second one, unless a skill allows it") {
        member.skills[8] = 1;
        put_on(rules, member, {buckler, claymore});
        CHECK(worn_by(member) == Numbers{claymore});
        CHECK(!rules.can_put_on(member, 1, Hand::Second));
        member.skills[49] = 1;
        CHECK(!rules.can_put_on(member, 1, Hand::Second));
        put_on(rules, member, {sword});
        CHECK(rules.can_put_on(member, 3, Hand::Second));
        rules.put_on(member, 3, Hand::Second);
        CHECK(worn_by(member) == Numbers{sword, claymore});
        put_on(rules, member, {buckler});
        CHECK(worn_by(member) == Numbers{sword, buckler});
    }
    SUBCASE("a ranged one is only taken in hand by a swap, and is never swapped for the bare hands") {
        put_on(rules, member, {bow});
        CHECK(in_hand() == 0);
        rules.swap_weapons(member);
        CHECK(in_hand() == bow);
        rules.swap_weapons(member);
        CHECK(in_hand() == bow);
        put_on(rules, member, {sword});
        CHECK(in_hand() == bow);
        rules.swap_weapons(member);
        CHECK(in_hand() == sword);
        rules.swap_weapons(member);
        rules.take_off(member, 5);
        CHECK(in_hand() == sword);
        CHECK(!member.ranged_in_hand);
    }
}

TEST_CASE("what flies from a member's hand is the arrow that its bow names, or the weapon that it throws") {
    auto items = table();
    auto& arrow_of_the_bow = items.items[bow - 1].projectile_item;
    arrow_of_the_bow = letter;
    Character member;
    member.carried = {{sword, 1, true}, {bow, 1, true}};
    CHECK(odl::rules::missile_in_hand(member, items) == 0);
    member.ranged_in_hand = true;
    CHECK(odl::rules::missile_in_hand(member, items) == letter);
    arrow_of_the_bow = letter + 1;
    CHECK(odl::rules::missile_in_hand(member, items) == 0);
    arrow_of_the_bow = 0;
    CHECK(odl::rules::missile_in_hand(member, items) == 0);
    member.carried[1].item = knives;
    CHECK(odl::rules::missile_in_hand(member, items) == knives);
}

TEST_CASE("the bonuses of what a member wears count in its attributes, its strike, its damage and its delay") {
    const auto items = table();
    Character member = member_with({jacket, sword});
    member.attributes = {30, 30, 30, 30, 30, 30};
    member.carried[0].make = odl::data::ItemMake{0, 0, {{Attribute::Strength + 1, 5}, {Attribute::Strength + 1, 2}}};
    // Kinds 7 to 12: armour, dodge or parry, strike, critical hits, attack delay and damage.
    member.carried[1].make = odl::data::ItemMake{0, 0, {{7, 3}, {8, 4}, {9, 6}, {11, 50}, {12, 9}}};
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const odl::rules::CombatRules combat_rules(steam);
        const auto bare = combat_rules.member(member, items);
        const auto waits = combat_rules.attack_delay(member, items);
        auto dressed = member;
        dressed.carried[0].worn = dressed.carried[1].worn = true;
        CHECK(odl::rules::attribute_in_use(dressed, Attribute::Strength) == 37);
        CHECK(odl::rules::attribute_in_use(dressed, Attribute::Intellect) == 30);
        const auto with = combat_rules.member(dressed, items);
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

TEST_CASE("a member that takes off what adds to its Vitality keeps no more hit points than it can have") {
    const auto items = table();
    const Inventory rules(true, items);
    const odl::rules::CombatRules combat_rules(true);
    auto member = member_with({ring});
    member.attributes = {30, 30, 30, 30, 30, 30};
    member.skills[40] = 1;
    member.carried[0].make = odl::data::ItemMake{0, 0, {{Attribute::Vitality + 1, 40}, {Attribute::Intellect + 1, 40}}};
    rules.put_on(member, 0);
    member.hit_points = combat_rules.max_hit_points(member);
    member.mana = combat_rules.max_mana(member);
    const auto before = member;
    rules.take_off(member, 0);
    CHECK(member.hit_points == combat_rules.max_hit_points(member));
    CHECK(member.mana == combat_rules.max_mana(member));
    CHECK(member.hit_points < before.hit_points);
    CHECK(member.mana < before.mana);
}

TEST_CASE("a potion gives health back, by its record or by a part of the most that the member can have") {
    const auto items = table();
    std::minstd_rand random(1);
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const Inventory rules(steam, items);
        const odl::rules::CombatRules combat_rules(steam);
        auto member = member_with({potion, large_potion, letter});
        member.level = 30;
        member.attributes = {60, 60, 60, 60, 200, 60};
        member.carried[0].amount = 2;
        const int max_points = combat_rules.max_hit_points(member);
        REQUIRE(max_points > 300);
        CHECK(rules.can_use(member, 0));
        CHECK(!rules.can_use(member, 2));
        CHECK(!rules.can_use(member, 3));
        CHECK(rules.use(member, 0, random) == doctest::Approx(1.8F));
        CHECK(member.hit_points == 1 + (steam ? std::max(40, max_points * 15 / 100) : 40));
        CHECK(member.carried[0].amount == 1);
        CHECK(member.carried[0].cooldown == 15.0F);
        CHECK(!rules.can_use(member, 0));
        member.carried[0].cooldown = 0.0F;

        // The last one leaves the list, and nothing heals past the most.
        rules.use(member, 0, random);
        CHECK(member.carried.size() == 2);
        member.hit_points = max_points - 5;
        rules.use(member, 0, random);
        CHECK(member.hit_points == max_points);
    }
    // An alchemist gets a tenth more, and sometimes one point besides.
    const Inventory rules(false, items);
    bool with_a_point_more = false;
    for (int i = 0; i < 50; ++i) {
        auto member = member_with({potion});
        member.attributes[Attribute::Vitality] = 60;
        member.heraldries = 1U << 10U;
        rules.use(member, 0, random);
        CHECK((member.hit_points == 45 || member.hit_points == 46));
        with_a_point_more = with_a_point_more || member.hit_points == 46;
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
    auto member = member_with({crystal, letter, crystal});
    member.carried[1].spent = 90;
    member.carried[2].spent = 40;
    REQUIRE(rules.can_use(member, 0));
    CHECK(rules.use(member, 0, random) == doctest::Approx(2.75F));
    CHECK(member.carried[0].spent == 100);
    CHECK(member.carried[1].spent == 0);
    CHECK(member.carried[2].spent == 40);
    CHECK(!rules.can_use(member, 0));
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
    auto member = member_with({letter});
    for (const int spent : {1, 2}) {
        REQUIRE(rules.can_use(member, 0));
        rules.use(member, 0, random);
        REQUIRE(member.carried.size() == 1);
        CHECK(member.carried[0].spent == spent);
        member.carried[0].cooldown = 0;
    }
    CHECK(!rules.can_use(member, 0));
}

TEST_CASE("only the Steam release has mana, which its potions and crystals give back") {
    const auto items = table();
    std::minstd_rand random(1);
    const Inventory rules(true, items);
    auto member = member_with({mana_potion, crystal});
    member.level = 30;
    member.attributes = {60, 200, 60, 60, 60, 60};
    CHECK(!Inventory(false, items).can_use(member, 0));
    CHECK(!Inventory(false, items).can_use(member, 1));
    const int max_points = odl::rules::CombatRules(true).max_mana(member);
    REQUIRE(max_points > 100);
    CHECK(rules.use(member, 1, random) == doctest::Approx(1.5F));
    // A crystal is not used up.
    REQUIRE(member.carried.size() == 2);
    CHECK(member.carried[1].amount == 1);
    CHECK(member.mana == max_points);
    CHECK(member.carried[1].cooldown == 600.0F);
    CHECK(!rules.can_use(member, 1));
    member.mana = 0;
    CHECK(rules.use(member, 0, random) == doctest::Approx(1.8F));
    CHECK(member.mana == std::min(max_points, std::max(100, max_points * 35 / 100)));
}
