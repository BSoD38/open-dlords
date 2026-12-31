#include "game_data.h"
#include "installs.h"

#include "engine/data/character_rules.h"
#include "engine/formats/io.h"
#include "engine/rules/combat.h"
#include "engine/rules/making.h"
#include "engine/rules/spell_book.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <vector>

namespace {

using odl::data::Character;
using odl::data::ItemRecord;
using odl::data::Spell;
using odl::data::SpellSchool;
using odl::rules::CasterState;
using odl::rules::Refusal;
using odl::rules::SpellBook;

enum Item : std::int32_t {
    page = 1,
    crystal,
    large_crystal,
    mixture,
    rune,
    first_stone,
    second_stone,
    reagent,
    second_reagent,
    scroll,
    attack_scroll,
    spell_potion,
    ring,
    blade_page,
    sword,
    bow,
    magic_staff,
    freeing_page,
    reviving_page,
    ability,
    later_page,
    aimed_scroll,
    last_item = aimed_scroll,
};

// Numbers of spells that the rules name.
constexpr std::uint16_t blade = 96;
constexpr std::uint16_t unbind = 85;
constexpr std::uint16_t resurrection = 91;
constexpr std::uint16_t dispel = 14;
constexpr std::uint16_t sneak = 145;
constexpr std::uint16_t shadowlord = 140;
// Spells that they do not.
constexpr std::uint16_t dart = 201;
constexpr std::uint16_t glow = 202;
constexpr std::uint16_t brew = 203;
constexpr std::uint16_t ward = 204;
constexpr std::uint16_t storm = 205;

struct Tables {
    odl::data::ItemTable items;
    odl::data::SpellTable spells;
};

Tables tables(bool steam) {
    using Effect = ItemRecord::UseEffect;
    Tables tables;
    const auto spell = [&](std::uint16_t number, SpellSchool school, std::uint8_t level, std::uint8_t learned_at) {
        Spell added;
        added.number = number;
        added.school = school;
        added.level = level;
        added.learned_at_level = learned_at;
        tables.spells.spells.push_back(added);
    };
    spell(dart, SpellSchool::Arcane, 1, 1);
    spell(storm, SpellSchool::Arcane, 3, 4);
    spell(glow, SpellSchool::Celestial, 1, 1);
    spell(brew, SpellSchool::Nether, 2, 1);
    spell(ward, SpellSchool::Rune, 1, 1);
    spell(blade, SpellSchool::Arcane, 1, 1);
    spell(unbind, SpellSchool::Arcane, 1, 1);
    spell(resurrection, SpellSchool::Arcane, 1, 1);
    spell(dispel, SpellSchool::Celestial, 1, 1);
    spell(sneak, SpellSchool::Creatures, 0, 0);
    spell(shadowlord, SpellSchool::Creatures, 8, 0);
    if (steam) {
        tables.spells.reagents = {{brew, mixture, {{5, 100}}}};
    } else {
        tables.spells.reagents = {{brew, mixture, {{5, 100}, {6, 100}, {5, 100}}}};
        tables.spells.stones = {{ward, rune, {{0, 100}, {1, 50}}}};
    }

    tables.items.items.resize(last_item);
    const auto add = [&](Item number, ItemRecord::Category category, std::uint16_t casts = 0,
                         Effect effect = Effect::AttackSpell) -> ItemRecord& {
        auto& item = tables.items.items[static_cast<std::size_t>(number) - 1];
        item.category = category;
        item.quantity = 1;
        item.flags = ItemRecord::Stackable;
        item.use_parameter = casts;
        item.use_effect = casts == 0 ? 0U : steam ? std::uint32_t{Effect::AttackSpell} : std::uint32_t{effect};
        return item;
    };
    for (auto* of_the_arcane : {&add(page, ItemRecord::ArcaneSpell, dart),
                                &add(later_page, ItemRecord::ArcaneSpell, storm),
                                &add(blade_page, ItemRecord::ArcaneSpell, blade, Effect::EnchantHeldWeapon),
                                &add(freeing_page, ItemRecord::ArcaneSpell, unbind, Effect::OtherSpell),
                                &add(reviving_page, ItemRecord::ArcaneSpell, resurrection, Effect::Revive)}) {
        of_the_arcane->recharge_seconds = 180;
        of_the_arcane->mana_cost = 10;
        of_the_arcane->cooldown_ms = 4000;
    }
    for (auto* holds_a_hundred : {&add(crystal, ItemRecord::Crystal, glow, Effect::OtherSpell),
                                  &add(large_crystal, ItemRecord::Crystal, dispel, Effect::OtherSpell),
                                  &add(first_stone, ItemRecord::Rune), &add(second_stone, ItemRecord::Rune)}) {
        holds_a_hundred->quantity = holds_a_hundred->charges_per_use = 100;
        holds_a_hundred->recharge_seconds = 2;
    }
    auto& large = tables.items.items[large_crystal - 1];
    large.quantity = large.charges_per_use = 200;
    tables.items.items[second_stone - 1].kind = 1;
    add(mixture, ItemRecord::NetherSpell, brew).mana_cost = 20;
    add(rune, ItemRecord::RuneSpell, ward, Effect::OtherSpell);
    add(reagent, ItemRecord::Reagent).kind = 5;
    add(second_reagent, ItemRecord::Reagent).kind = 6;
    add(scroll, ItemRecord::Scroll, glow, Effect::OtherSpell);
    add(attack_scroll, ItemRecord::Scroll, dart);
    add(aimed_scroll, ItemRecord::Scroll, dispel, Effect::OtherSpell);
    add(spell_potion, ItemRecord::Potion, glow, Effect::OtherSpell);
    auto& worn = add(ring, ItemRecord::Jewellery, glow, Effect::OtherSpell);
    worn.flags = 0;
    worn.quantity = 2;
    worn.invoke = 2;
    worn.recharge_seconds = 3600;
    worn.cooldown_ms = 60000;
    add(sword, ItemRecord::Weapon).blade_shape = 1;
    add(bow, ItemRecord::Weapon).kind = 2;
    auto& staff = add(magic_staff, ItemRecord::Weapon);
    staff.kind = 3;
    staff.ammunition_kind = 4;
    staff.quantity = 7;
    staff.recharge_seconds = 10;
    add(ability, ItemRecord::ClassAbility, sneak).cooldown_ms = 15000;
    return tables;
}

Character member_with(std::initializer_list<Character::Carried> carried) {
    Character member;
    member.attributes = {15, 15, 15, 15, 15, 15};
    member.hit_points = 20;
    member.carried = carried;
    return member;
}

Refusal refusal(const SpellBook& book, const Character& member, const CasterState& now = {}) {
    const auto entries = book.entries(member, now);
    REQUIRE(!entries.empty());
    return entries.front().refusal;
}

} // namespace

TEST_CASE("in the Collector's Edition a cast takes charges, which stay with the item and come back with time") {
    const auto [items, spells] = tables(false);
    const SpellBook book(false, items, spells);
    std::minstd_rand random;
    auto member = member_with({{page, 2}, {crystal, 1}, {large_crystal, 1}, {sword}});
    auto entries = book.entries(member, {});
    REQUIRE(entries.size() == 3);
    CHECK(entries[0].place == 0);
    CHECK(entries[0].spell->number == dart);
    CHECK(entries[0].casts == 2);
    CHECK(entries[1].casts == 1);
    CHECK(entries[2].casts == 1);
    for (const auto& entry : entries) {
        CHECK(entry.mana == 0);
        CHECK(entry.refusal == Refusal::None);
        CHECK(book.cast(member, entry.place, {}, random) == Refusal::None);
    }
    CHECK(book.charges_of(member.carried[0]) == 1);
    CHECK(book.charges_of(member.carried[1]) == 0);
    CHECK(book.charges_of(member.carried[2]) == 0);
    entries = book.entries(member, {});
    CHECK(entries[0].refusal == Refusal::None);
    CHECK(entries[1].refusal == Refusal::NoCharge);
    CHECK(book.cast(member, 1, {}, random) == Refusal::NoCharge);
    CHECK(book.cast(member, 3, {}, random) == Refusal::NoCharge);
    CHECK(book.cast(member, 9, {}, random) == Refusal::NoCharge);

    // Another page adds one charge, and one more that the pages can hold.
    member.give(page);
    CHECK(book.charges_of(member.carried[0]) == 2);

    book.pass_time(member, 179, {});
    CHECK(book.charges_of(member.carried[0]) == 2);
    CHECK(book.charges_of(member.carried[1]) == 89);
    CHECK(book.entries(member, {})[1].casts == 0);
    book.pass_time(member, 2, {});
    CHECK(book.charges_of(member.carried[0]) == 3);
    book.pass_time(member, 100000, {});
    CHECK(book.charges_of(member.carried[0]) == 3);
    CHECK(book.charges_of(member.carried[1]) == 100);
}

TEST_CASE("Scribe, Channel and heraldries bring the charges back faster, of a member that lives") {
    const auto [items, spells] = tables(false);
    const SpellBook book(false, items, spells);
    constexpr std::uint8_t scribe = 35;
    constexpr std::uint8_t channel = 36;
    const auto charges_after = [&](Character member) {
        member.carried = {{.item = page, .amount = 100, .spent = 100}, {.item = crystal, .spent = 100}};
        book.pass_time(member, 180 * 20, {});
        member.carried[1].spent = 100;
        member.carried[1].recharging = 0;
        const int pages = book.charges_of(member.carried[0]);
        book.pass_time(member, 101, {});
        return std::pair(pages, book.charges_of(member.carried[1]));
    };
    auto member = member_with({});
    CHECK(charges_after(member) == std::pair(20, 50));
    member.skills = {{scribe, 5}, {channel, 2}};
    CHECK(charges_after(member) == std::pair(30, 60));
    member.heraldries = std::uint64_t{1} << 34 | std::uint64_t{1} << 36;
    CHECK(charges_after(member) == std::pair(32, 63));
    member.hit_points = 0;
    CHECK(charges_after(member) == std::pair(30, 60));
}

TEST_CASE("a rune of the Collector's Edition is cast with the charges of its stones") {
    const auto [items, spells] = tables(false);
    const SpellBook book(false, items, spells);
    std::minstd_rand random;
    auto member = member_with({{rune}, {first_stone, 3}});
    CHECK(refusal(book, member) == Refusal::NoCharge);
    member.carried.push_back({second_stone});
    CHECK(book.entries(member, {})[0].casts == 2);
    CHECK(book.cast(member, 0, {}, random) == Refusal::None);
    CHECK(book.cast(member, 0, {}, random) == Refusal::None);
    CHECK(book.cast(member, 0, {}, random) == Refusal::NoCharge);
    REQUIRE(member.carried.size() == 3);
    CHECK(book.charges_of(member.carried[1]) == 100);
    CHECK(book.charges_of(member.carried[2]) == 0);
}

TEST_CASE("reagents make as many mixtures as there are enough for, and a mixture that is used up stays in the pack") {
    const auto [items, spells] = tables(false);
    const SpellBook book(false, items, spells);
    std::minstd_rand random;
    // The recipe takes two of the first reagent.
    auto member = member_with({{reagent, 5}, {second_reagent, 2}});
    const auto& recipe = spells.reagents.front();
    CHECK(book.most_mixtures(member, recipe) == 2);
    book.mix(member, recipe);
    CHECK(member.carried == std::vector<Character::Carried>{{reagent, 1}, {mixture, 2}});
    CHECK(book.most_mixtures(member, recipe) == 0);
    book.mix(member, recipe);
    CHECK(member.carried.size() == 2);
    CHECK(book.cast(member, 1, {}, random) == Refusal::None);
    CHECK(book.cast(member, 1, {}, random) == Refusal::None);
    CHECK(member.carried[1] == Character::Carried{mixture, 0});
    CHECK(book.cast(member, 1, {}, random) == Refusal::NoCharge);
    member.give(mixture);
    CHECK(book.cast(member, 1, {}, random) == Refusal::None);

    const auto of_steam = tables(true);
    CHECK(SpellBook(true, of_steam.items, of_steam.spells)
              .most_mixtures(member_with({{reagent, 5}}), of_steam.spells.reagents.front()) == 0);
}

TEST_CASE("what a member of the Collector's Edition can cast while something is wrong with it") {
    const auto [items, spells] = tables(false);
    const SpellBook book(false, items, spells);
    std::minstd_rand random;
    const CasterState held{.held = true, .busy = true};
    const CasterState silenced{.silenced = true};
    const CasterState ill{.ill = true};
    CHECK(refusal(book, member_with({{page}}), {.busy = true}) == Refusal::Busy);
    CHECK(refusal(book, member_with({{page}}), held) == Refusal::Held);
    CHECK(refusal(book, member_with({{freeing_page}}), held) == Refusal::None);
    CHECK(refusal(book, member_with({{page}}), ill) == Refusal::Ill);
    CHECK(refusal(book, member_with({{crystal}}), ill) == Refusal::None);
    CHECK(refusal(book, member_with({{crystal}}), silenced) == Refusal::Silenced);
    CHECK(refusal(book, member_with({{scroll}}), silenced) == Refusal::None);
    CHECK(refusal(book, member_with({{ring}}), silenced) == Refusal::None);
    auto dead = member_with({{page}, {reviving_page}});
    dead.hit_points = 0;
    CHECK(book.entries(dead, {})[0].refusal == Refusal::Dead);
    CHECK(book.entries(dead, {})[1].refusal == Refusal::None);
    // Without a target a spell goes off all the same.
    CHECK(refusal(book, member_with({{large_crystal}}), {.has_a_target = false}) == Refusal::None);

    CHECK(refusal(book, member_with({{blade_page}})) == Refusal::NoWeapon);
    CHECK(refusal(book, member_with({{blade_page}, {bow, 1, true}})) == Refusal::NoWeapon);
    CHECK(refusal(book, member_with({{blade_page}, {sword, 1, true}})) == Refusal::None);

    // A silenced member reads a scroll with an attack spell for nothing.
    auto reader = member_with({{page}, {attack_scroll, 2}});
    CHECK(book.cast(reader, 0, silenced, random) == Refusal::Silenced);
    CHECK(reader.carried[0].spent == 0);
    CHECK(book.cast(reader, 1, silenced, random) == Refusal::Silenced);
    CHECK(reader.carried[1].amount == 1);
    CHECK(book.cast(reader, 1, {}, random) == Refusal::None);
    CHECK(reader.carried.size() == 1);
}

TEST_CASE("a worn item with a spell and a magic weapon hold charges, which come back") {
    std::minstd_rand random;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto [items, spells] = tables(steam);
        const SpellBook book(steam, items, spells);
        auto member = member_with({{ring, 1, true}, {magic_staff}, {sword}});
        CHECK(book.entries(member, {}).size() == 1);
        CHECK(book.charges_of(member.carried[0]) == 2);
        CHECK(book.charges_of(member.carried[2]) == 0);
        CHECK(!book.take_a_charge(member, 2));
        for (int shot = 0; shot < 7; ++shot) {
            CHECK(book.take_a_charge(member, 1));
        }
        CHECK(!book.take_a_charge(member, 1));
        book.pass_time(member, 25, {});
        CHECK(book.charges_of(member.carried[1]) == 2);

        // The Steam release has a cooldown in place of the charge.
        CHECK(book.cast(member, 0, {}, random) == Refusal::None);
        CHECK(book.charges_of(member.carried[0]) == (steam ? 2 : 1));
        CHECK(refusal(book, member) == (steam ? Refusal::OnCooldown : Refusal::None));
        CHECK(member.carried[0].cooldown == (steam ? 60.0F : 0.0F));
        book.pass_time(member, 61, {});
        CHECK(book.cast(member, 0, {}, random) == Refusal::None);
        book.pass_time(member, 61, {});
        CHECK(refusal(book, member) == (steam ? Refusal::None : Refusal::NoCharge));
        member.carried[0].worn = false;
        member.carried[0].spent = 0;
        CHECK(refusal(book, member) == (steam ? Refusal::NotWorn : Refusal::None));
    }
}

TEST_CASE("a member of the Steam release learns with the skill of the school and the level for the spell") {
    const auto [items, spells] = tables(true);
    const SpellBook book(true, items, spells);
    constexpr std::uint8_t arcane = 18;
    auto member = member_with({{page}, {later_page}, {crystal}, {ability}, {reagent, 3}});
    CHECK(book.entries(member, {}).empty());
    CHECK(!book.learn_from(member, 0));
    member.skills[arcane] = 1;
    book.learn_the_kit(member);
    using Carried = Character::Carried;
    const auto learned = [](std::int32_t item) { return Carried{.item = item, .learned = true}; };
    CHECK(member.carried ==
          std::vector<Carried>{{later_page}, {crystal}, {reagent, 3}, learned(page), learned(ability)});
    CHECK(book.entries(member, {}).size() == 2);
    // A second page of a known spell stays in the pack, apart from the learned one.
    CHECK(!book.learn(member, page));
    member.give(page);
    CHECK(member.carried.back() == Carried{page});

    member.classes[0] = 2;
    member.level = 3;
    book.learn_of_the_level(member);
    CHECK(!std::ranges::count(member.carried, learned(later_page)));
    CHECK(std::ranges::count(member.carried, learned(blade_page)) == 1);
    member.level = 4;
    book.learn_of_the_level(member);
    CHECK(std::ranges::count(member.carried, learned(later_page)) == 1);
    CHECK(std::ranges::count(member.carried, learned(page)) == 1);
    CHECK(!std::ranges::count(member.carried, learned(crystal)));

    const auto of_the_collectors_edition = tables(false);
    CHECK(!SpellBook(false, of_the_collectors_edition.items, of_the_collectors_edition.spells).learn(member, page));
}

TEST_CASE("in the Steam release a cast takes mana and starts a cooldown, and a Nether spell may use up its reagent") {
    const auto [items, spells] = tables(true);
    const SpellBook book(true, items, spells);
    std::minstd_rand random;
    constexpr std::uint8_t alchemy = 22;
    auto member = member_with({{.item = page, .learned = true}, {.item = mixture, .learned = true}, {reagent, 2}});
    member.mana = 30;
    // 0.7 × 10 + 0.5, and 0.7 × 20 + 0.5.
    auto entries = book.entries(member, {});
    CHECK(entries[0].mana == 8);
    CHECK(!entries[0].casts);
    CHECK(entries[1].mana == 15);
    CHECK(entries[1].casts == 2);
    CHECK(book.cast(member, 0, {}, random) == Refusal::None);
    CHECK(member.mana == 22);
    CHECK(member.carried[0].cooldown == 4.0F);
    CHECK(book.cast(member, 0, {}, random) == Refusal::OnCooldown);
    CHECK(book.cast(member, 1, {}, random) == Refusal::None);
    CHECK(member.mana == 7);
    CHECK(member.carried[2].amount == 1);
    CHECK(book.entries(member, {})[1].refusal == Refusal::NoMana);
    CHECK(book.cast(member, 1, {}, random) == Refusal::NoMana);
    member.mana = 30;
    CHECK(book.cast(member, 1, {}, random) == Refusal::None);
    CHECK(member.carried.size() == 2);
    member.mana = 30;
    CHECK(book.entries(member, {})[1].refusal == Refusal::NoReagent);

    // 100 % × 0.9 for each level of Alchemy up to 20 is 12 %.
    member.skills[alchemy] = 40;
    member.carried.push_back({reagent, 1000});
    for (int i = 0; i < 1000; ++i) {
        member.mana = 30;
        REQUIRE(book.cast(member, 1, {}, random) == Refusal::None);
    }
    CHECK(member.carried.back().amount > 830);
    CHECK(member.carried.back().amount < 930);
}

TEST_CASE("in the Steam release a cast without a target or a fit weapon takes nothing but a scroll") {
    const auto [items, spells] = tables(true);
    const SpellBook book(true, items, spells);
    std::minstd_rand random;
    const CasterState alone{.has_a_target = false};
    auto member = member_with({{.item = large_crystal, .learned = true}, {.item = blade_page, .learned = true},
                               {aimed_scroll, 2}, {.item = ability, .learned = true}});
    member.mana = 30;
    CHECK(book.cast(member, 0, alone, random) == Refusal::NoTarget);
    CHECK(book.cast(member, 1, {}, random) == Refusal::NoWeapon);
    CHECK(member.mana == 30);
    CHECK(member.carried[1].cooldown == 0.0F);
    CHECK(book.cast(member, 2, alone, random) == Refusal::NoTarget);
    CHECK(member.carried[2].amount == 1);
    CHECK(book.cast(member, 3, {.in_a_fight = true}, random) == Refusal::InAFight);
    CHECK(book.cast(member, 3, {.silenced = true}, random) == Refusal::None);
    // The cooldown of Sneak begins once the member is seen again.
    book.pass_time(member, 10, {.sneaking = true});
    CHECK(member.carried[3].cooldown == 15.0F);
    book.pass_time(member, 10, {});
    CHECK(member.carried[3].cooldown == 5.0F);

    // Nothing is cast by who is held or dead, not even what would free or revive it.
    auto freed = member_with({{.item = freeing_page, .learned = true}, {.item = reviving_page, .learned = true}});
    freed.mana = 30;
    CHECK(refusal(book, freed, {.held = true}) == Refusal::Held);
    freed.hit_points = 0;
    CHECK(book.entries(freed, {})[1].refusal == Refusal::Dead);
}

TEST_CASE("Scribe saves scrolls in the Steam release, and a potion is always used up") {
    const auto [items, spells] = tables(true);
    const SpellBook book(true, items, spells);
    std::minstd_rand random;
    constexpr std::uint8_t scribe = 26;
    const auto used = [&](Item item, int skill) {
        auto member = member_with({{item, 2000}});
        member.skills[scribe] = skill;
        for (int i = 0; i < 1000; ++i) {
            REQUIRE(book.cast(member, 0, {}, random) == Refusal::None);
        }
        return 2000 - member.carried[0].amount;
    };
    CHECK(used(scroll, 0) == 1000);
    // (16 - 6) × 5 %.
    CHECK(used(scroll, 6) == doctest::Approx(500).epsilon(0.1));
    CHECK(used(scroll, 16) == 0);
    CHECK(used(spell_potion, 16) == 1000);
}

TEST_CASE("mana comes back by the Intellect and the level, faster in camp and slower in a fight") {
    const auto [items, spells] = tables(true);
    const SpellBook book(true, items, spells);
    constexpr std::uint8_t channel = 24;
    auto member = member_with({});
    member.level = 10;
    member.attributes[odl::data::Intellect] = 40;
    const auto after = [&](float seconds, const SpellBook::Rest& rest) {
        auto rested = member;
        for (int i = 0; i < 10; ++i) {
            book.pass_time(rested, seconds / 10, rest);
        }
        return rested.mana;
    };
    // (10 + 40) / 5 a second.
    CHECK(after(1, {}) == 10);
    CHECK(after(1, {.in_camp = true}) == 50);
    CHECK(after(5, {.in_a_fight = true}) == 10);
    CHECK(after(5, {.casting = true}) == 0);
    member.skills[channel] = 20;
    CHECK(after(1, {}) == 20);
    CHECK(after(1000, {}) == odl::rules::CombatRules(true).most_mana(member));
    member.hit_points = 0;
    CHECK(after(1, {}) == 0);

    const auto of_the_collectors_edition = tables(false);
    member.hit_points = 20;
    SpellBook(false, of_the_collectors_edition.items, of_the_collectors_edition.spells).pass_time(member, 10, {});
    CHECK(member.mana == 0);
}

TEST_CASE("the power of a member's spell comes from the skill and the heraldries of its school") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        auto [items, spells] = tables(steam);
        items.items[sword - 1].required_strength = 18;
        const SpellBook book(steam, items, spells);
        auto member = member_with({{sword, 1, true}});
        member.level = 7;
        member.skills = steam ? std::map<std::uint8_t, std::int32_t>{{18, 4}, {20, 6}, {44, 3}, {45, 9}}
                              : std::map<std::uint8_t, std::int32_t>{{30, 4}, {32, 6}, {42, 3}, {44, 9}};
        const auto arcane = book.power(member, *spells.find(dart));
        CHECK(arcane.member);
        CHECK(arcane.level == 7);
        CHECK(arcane.skill == 4);
        CHECK(arcane.heraldries == 0.0F);
        CHECK(arcane.spellfire == 3);
        CHECK(arcane.shortfall == (steam ? 0 : 3));
        CHECK(book.power(member, *spells.find(glow)).skill == 0);
        CHECK(book.power(member, *spells.find(brew)).skill == 6);
        CHECK(book.power(member, *spells.find(shadowlord)).skill == 9);

        member.heraldries = std::uint64_t{1} << 23 | std::uint64_t{1} << 33 | std::uint64_t{1} << 1;
        CHECK(book.power(member, *spells.find(dart)).heraldries == doctest::Approx(0.35F));
        CHECK(book.power(member, *spells.find(brew)).heraldries == doctest::Approx(0.25F));
        CHECK(book.power(member, *spells.find(glow)).heraldries == doctest::Approx(0.1F));
        CHECK(book.power(member, *spells.find(shadowlord)).heraldries == doctest::Approx(0.1F));
        member.hit_points = 0;
        CHECK(book.power(member, *spells.find(dart)).heraldries == 0.0F);
    }
}

RELEASE_TEST_CASE("game data: a new Mage and a new Adept have spells that they can cast, and learn by their release") {
    using odl::formats::read_file;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto imported = imported_from(root);
        const auto rules = odl::data::CharacterRules::parse(read_file(imported / odl::data::CharacterRules::file_name));
        const auto items = odl::data::ItemTable::parse(read_file(imported / odl::data::ItemTable::file_name));
        const auto spells = odl::data::SpellTable::parse(read_file(imported / odl::data::SpellTable::file_name));
        const SpellBook book(steam, items, spells);
        std::minstd_rand random;
        const auto castable = [&](const Character& member, SpellSchool school) {
            std::vector<std::uint16_t> numbers;
            for (const auto& entry : book.entries(member, {})) {
                if (entry.spell->school == school && entry.refusal == Refusal::None) {
                    numbers.push_back(entry.spell->number);
                }
            }
            std::ranges::sort(numbers);
            return numbers;
        };
        const auto new_member = [&](std::uint8_t first_class) {
            auto member = odl::rules::new_character(rules, items, steam, {"", 0, false, first_class}, random);
            book.learn_the_kit(member);
            return member;
        };
        auto mage = new_member(2);
        using Numbers = std::vector<std::uint16_t>;
        CHECK(castable(mage, SpellSchool::Arcane) == (steam ? Numbers{2, 39} : Numbers{1, 39}));
        CHECK(castable(new_member(3), SpellSchool::Celestial) == Numbers{4, 80});

        const auto first = book.entries(mage, {}).front();
        const int mana = mage.mana;
        CHECK(book.cast(mage, first.place, {}, random) == Refusal::None);
        CHECK(mage.mana == mana - first.mana);
        CHECK((mage != new_member(2)));
        if (!steam) {
            // Two pages of each spell, and two crystals.
            CHECK(first.casts == 2);
            CHECK(book.entries(new_member(3), {}).front().casts == 2);
            continue;
        }
        mage.level = 5;
        book.learn_of_the_level(mage);
        CHECK(std::ranges::count_if(mage.carried, [&](const Character::Carried& carried) {
                  const auto* spell = carried.learned ? spells.find(items.item(static_cast<std::size_t>(carried.item))
                                                                        .use_parameter)
                                                      : nullptr;
                  return spell != nullptr && spell->school == SpellSchool::Arcane;
              }) == 5);
        // The Rogue has reagents for its Nether spells.
        CHECK(!castable(new_member(4), SpellSchool::Nether).empty());
        CHECK(!castable(new_member(1), SpellSchool::Rune).empty());
    }
}
