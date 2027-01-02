#include <doctest/doctest.h>

#include "character_rules_data.h"
#include "treasure_data.h"

#include "engine/rules/attack_exceptions.h"
#include "engine/rules/collectors_rules.h"
#include "engine/rules/combat.h"
#include "engine/rules/creature_moves.h"
#include "engine/rules/growth.h"
#include "engine/rules/inventory.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/kill_quests.h"
#include "engine/rules/making.h"
#include "engine/rules/steam_rules.h"
#include "engine/rules/treasure.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

using odl::data::Attribute;

TEST_CASE("collectors rules: experience, levels and the points they give") {
    using namespace odl::rules::collectors;
    const std::vector<int> totals{0, 2000, 6000, 14000, 30000, 62000, 126000, 254000, 510000, 1022000, 2044000};
    for (std::size_t i = 0; i < totals.size(); ++i) {
        const int level = static_cast<int>(i) + 1;
        CHECK(experience_of_level(level) == totals[i]);
        CHECK(level_of(totals[i]) == level);
        if (level > 1) {
            CHECK(level_of(totals[i] - 1) == level - 1);
        }
    }
    CHECK(level_bonus_points(2) == 2500);
    CHECK(level_bonus_points(5) == 10000);
}

TEST_CASE("collectors rules: what attributes and skills cost") {
    using namespace odl::rules::collectors;
    auto rules = test_character_rules();
    rules.races[2].affinities = {3, 0, -1, 0, 0, 0};
    rules.female_affinities = {-1, 0, 0, 0, 0, 0};
    CHECK(attribute_price(rules, {2, false}, Attribute::Intellect, 10) == 1000);
    CHECK(attribute_price(rules, {2, false}, Attribute::Intellect, 20) == 2000);
    CHECK(attribute_price(rules, {2, false}, Attribute::Strength, 22) == 1000);
    CHECK(attribute_price(rules, {2, true}, Attribute::Strength, 28) == 2000);
    CHECK(attribute_price(rules, {2, false}, Attribute::Dexterity, 16) == 2000);

    rules.skills[1] = {1.0F};
    rules.skills[2] = {1.0F, 1, 3};
    rules.skills[3] = {2.0F, 2, 3};
    rules.classes[1].favoured_skills = {{3, 0.5F}};
    rules.classes[2].favoured_skills = {{3, 0.75F}};
    constexpr std::array<std::uint8_t, 0> no_class{};
    constexpr std::array<std::uint8_t, 1> one{1};
    constexpr std::array<std::uint8_t, 2> two{1, 2};
    CHECK(skill_price(rules, no_class, 1, 0, 10) == 1000);
    CHECK(skill_price(rules, no_class, 1, 3, 10) == 8000);
    CHECK(skill_price(rules, no_class, 1, 3, 30) == 7200);
    // Four levels of the two skills it builds on.
    CHECK(skill_price(rules, no_class, 3, 0, 10) == 32000);
    CHECK(skill_price(rules, one, 3, 0, 10) == 10497);
    CHECK(skill_price(rules, one, 3, 0, 8) == 10601);
    CHECK(skill_price(rules, two, 3, 0, 10) == 5165);
}

TEST_CASE("collectors rules: the numbers of a fighter") {
    using namespace odl::rules::collectors;
    CHECK(max_hit_points(14) == 48);
    CHECK(parry(13, 12) == 1);
    CHECK(parry(9, 9) == 0);
    CHECK(parry(30, 30) == 10);
    CHECK(attack_interval_ms(5) == 724);
    CHECK(attack_interval_ms(12) == 724);
    CHECK(attack_interval_ms(40) == 455);
    CHECK(attack_interval_ms(99) == 200);

    CHECK(chance_to_hit(20, 20) == 50);
    CHECK(chance_to_hit(0, 40) == 30);
    CHECK(chance_to_hit(0, 200) == 5);
    CHECK(chance_to_hit(40, 20) == 68);
    CHECK(chance_to_hit(120, 40) == 95);
    // Above 100, the second part of the formula is subtracted.
    CHECK(chance_to_hit(200, 40) == 82);
    CHECK(chance_to_hit(300, 0) == 5);
}

namespace {

constexpr int kung_fu = 1;

// The outcomes of 10,000 attacks, and the minimum and maximum damage of those that do damage.
struct Tally {
    std::map<odl::rules::AttackResult::Outcome, int> outcomes;
    int min = 1 << 30;
    int max = 0;

    int of(odl::rules::AttackResult::Outcome outcome) const {
        return outcomes.contains(outcome) ? outcomes.at(outcome) : 0;
    }
};

Tally tally(const odl::rules::CombatRules& combat_rules, const odl::rules::Fighter& attacker,
            const odl::rules::Weapon& weapon, const odl::rules::Fighter& target) {
    std::minstd_rand random(1);
    Tally all;
    for (int i = 0; i < 10000; ++i) {
        const auto result = combat_rules.resolve_attack(attacker, weapon, target, random);
        ++all.outcomes[result.outcome];
        CHECK((result.damage == 0 || result.outcome == odl::rules::AttackResult::Outcome::Hit));
        CHECK(result.force >= result.damage);
        if (result.damage > 0) {
            all.min = std::min(all.min, result.damage);
            all.max = std::max(all.max, result.damage);
        }
    }
    return all;
}

bool about(int count, int expected) { return std::abs(count - expected) <= 200; }

} // namespace

TEST_CASE("an attack of the Collector's Edition hits by the smaller of its two chances") {
    using Outcome = odl::rules::AttackResult::Outcome;
    const odl::rules::CombatRules combat_rules(false);
    odl::rules::Fighter creature;
    creature.strike = 20;
    odl::rules::Fighter player;
    player.is_player = true;
    player.parry = 20;
    const odl::rules::Weapon sword{{1, 4, 1}, 0, 1};

    // The chance against the parry is 50, so 51 rolls out of 100 pass it, and all of them also pass the armour,
    // against which the chance is 68.
    const auto warded = tally(combat_rules, creature, sword, player);
    CHECK(about(warded.of(Outcome::Parried), 4900));
    CHECK(warded.of(Outcome::Absorbed) == 0);
    CHECK(warded.of(Outcome::Missed) + warded.of(Outcome::Dodged) == 0);
    // The roll is from 2 to 5, and a creature does up to 1 less to a player.
    CHECK(warded.min == 1);
    CHECK(warded.max == 5);

    player.parry = 0;
    player.armour = 40;
    const auto stopped = tally(combat_rules, creature, sword, player);
    CHECK(about(stopped.of(Outcome::Parried), 3100));
    CHECK(about(stopped.of(Outcome::Absorbed), 2800));
    // The accuracy of the weapon counts twice against the armour: 45 in place of 40.
    const auto aimed = tally(combat_rules, creature, {{1, 4, 1}, 5, 1}, player);
    CHECK(about(aimed.of(Outcome::Absorbed), 2300));
}

TEST_CASE("a hit pushes by its force, the harder the bigger the attacker and the lighter its target") {
    using odl::rules::AttackResult;
    using odl::rules::Fighter;
    using odl::rules::push_of;
    constexpr std::size_t giant = 8;
    constexpr std::size_t dragon = 63;
    constexpr std::size_t immovable = 36;
    const auto creature = [](std::size_t body_type, int weight = 0) {
        Fighter fighter;
        fighter.weight = weight;
        fighter.body_type = body_type;
        return fighter;
    };
    Fighter player;
    player.is_player = true;
    const auto goblin = creature(20);
    const AttackResult hit{AttackResult::Outcome::Hit, 2, 4};

    CHECK(push_of(hit, player, goblin) == doctest::Approx(3072.0F + 512.0F));
    CHECK(push_of(hit, goblin, creature(20)) == doctest::Approx(1536.0F + 512.0F));
    CHECK(push_of({AttackResult::Outcome::Hit, 0, 4}, player, goblin) == push_of(hit, player, goblin));
    CHECK(push_of({AttackResult::Outcome::Hit, 90, 90}, player, goblin) == doctest::Approx(5120.0F));
    // A player weighs 150, and a creature's weight counts as at most 200.
    CHECK(push_of(hit, goblin, player) == doctest::Approx(2048.0F * 0.88F));
    CHECK(push_of(hit, player, creature(20, 10000)) == doctest::Approx(3584.0F * 0.84F));
    CHECK(push_of(hit, creature(giant), goblin) == doctest::Approx(3584.0F + 2048.0F));
    CHECK(push_of(hit, player, creature(giant)) == doctest::Approx(3584.0F / 2.0F));
    CHECK(push_of(hit, player, creature(dragon)) == doctest::Approx(3584.0F / 16.0F));
    CHECK(push_of(hit, player, creature(immovable)) == 0.0F);

    auto firm = goblin;
    firm.kind = 740;
    CHECK(push_of(hit, player, firm) == 0.0F);
    auto gentle = goblin;
    gentle.pushes = false;
    CHECK(push_of(hit, gentle, player) == 0.0F);
    CHECK(push_of({AttackResult::Outcome::Hit}, player, goblin) == 0.0F);
    for (const auto outcome : {AttackResult::Outcome::Blocked, AttackResult::Outcome::Absorbed}) {
        CHECK(push_of({outcome, 0, 4}, goblin, player) == 0.0F);
        CHECK(push_of({outcome, 0, 4}, creature(giant), player) > 0.0F);
    }
    for (const auto outcome :
         {AttackResult::Outcome::Missed, AttackResult::Outcome::Parried, AttackResult::Outcome::Dodged}) {
        CHECK(push_of({outcome}, creature(giant), player) == 0.0F);
    }

    // The first of the two hits of a move pushes by half its force, and not at all when it is stopped.
    CHECK(push_of({AttackResult::Outcome::Hit, 5, 5}, player, goblin, true) == doctest::Approx(3072.0F + 256.0F));
    CHECK(push_of({AttackResult::Outcome::Hit, 1, 1}, player, goblin, true) == doctest::Approx(3072.0F));
    CHECK(push_of({AttackResult::Outcome::Blocked, 0, 4}, creature(giant), player, true) == 0.0F);
    using odl::rules::Hit;
    odl::rules::Move move;
    move.hits = {Hit{0.3F}, Hit{0.4F, Hit::Sweep{}}, Hit{0.6F, {}, true}};
    CHECK(move.has_reduced_push(move.hits[0]));
    CHECK(!move.has_reduced_push(move.hits[1]));
    CHECK(!move.has_reduced_push(move.hits[2]));
    move.hits = {Hit{0.3F}, Hit{0.6F, Hit::Sweep{}, true}};
    CHECK(!move.has_reduced_push(move.hits[0]));
}

TEST_CASE("a creature that avoids an attack counters it now and then, by the rule of each release") {
    using odl::rules::AttackResult;
    const auto answers = [](bool steam, AttackResult::Outcome outcome) {
        std::minstd_rand random(1);
        int count = 0;
        for (int i = 0; i < 6000; ++i) {
            count += odl::rules::CombatRules(steam).roll_instant_counter({outcome}, random) ? 1 : 0;
        }
        return count;
    };
    CHECK(about(answers(false, AttackResult::Outcome::Blocked), 3000));
    CHECK(about(answers(false, AttackResult::Outcome::Parried), 3000));
    CHECK(answers(true, AttackResult::Outcome::Blocked) == 0);
    for (const auto outcome :
         {AttackResult::Outcome::Missed, AttackResult::Outcome::Parried, AttackResult::Outcome::Dodged}) {
        CHECK(about(answers(true, outcome), 2000));
    }
    for (const bool steam : {false, true}) {
        CHECK(answers(steam, AttackResult::Outcome::Hit) == 0);
        CHECK(answers(steam, AttackResult::Outcome::Absorbed) == 0);
    }
}

TEST_CASE("the claws of a few body types and the strike effects of weapons show on whom they meet") {
    using odl::data::ItemRecord;
    using odl::rules::AttackResult;
    using odl::rules::hit_effect_of;
    odl::rules::Fighter creature;
    creature.body_type = 154;
    ItemRecord claw;
    claw.attack_flags = ItemRecord::Claw;
    CHECK(hit_effect_of(claw, creature) == 95);
    CHECK(!hit_effect_of({}, creature));
    creature.body_type = 20;
    CHECK(!hit_effect_of(claw, creature));

    ItemRecord blade;
    blade.flags = ItemRecord::HasStrikeEffect;
    blade.level = 3;
    for (const auto& [effect, kind] : std::map<int, int>{{50, 114}, {57, 118}, {58, 122}, {74, 68}, {85, 125}}) {
        blade.strike_effect = static_cast<std::uint16_t>(effect);
        CHECK(hit_effect_of(blade, creature) == kind);
    }
    // A player needs a skill for the strike effect. The index of the skill differs between the releases.
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto shows = [&](std::uint8_t skill, int level) {
            odl::data::Character character;
            character.skills[skill] = static_cast<std::uint8_t>(level);
            return hit_effect_of(blade, odl::rules::CombatRules(steam).player_fighter(character, {})).has_value();
        };
        const std::uint8_t magic_weaponry = steam ? 25 : 34;
        const std::uint8_t another = steam ? 34 : 25;
        CHECK(!shows(magic_weaponry, 2));
        CHECK(shows(magic_weaponry, 3));
        CHECK(!shows(another, 3));
    }
    odl::rules::Fighter player;
    player.is_player = true;
    blade.level = 0;
    CHECK(hit_effect_of(blade, player) == 125);
    blade.flags = 0;
    CHECK(!hit_effect_of(blade, player));

    for (const auto outcome :
         {AttackResult::Outcome::Hit, AttackResult::Outcome::Blocked, AttackResult::Outcome::Absorbed}) {
        CHECK(AttackResult{outcome}.has_hit_effect());
    }
    for (const auto outcome :
         {AttackResult::Outcome::Missed, AttackResult::Outcome::Parried, AttackResult::Outcome::Dodged}) {
        CHECK(!AttackResult{outcome}.has_hit_effect());
    }
}

TEST_CASE("a shield and armour throw sparks, and a hit that does no damage throws none") {
    using odl::rules::AttackResult;
    for (const auto outcome : {AttackResult::Outcome::Missed, AttackResult::Outcome::Parried,
                               AttackResult::Outcome::Dodged, AttackResult::Outcome::Hit}) {
        CHECK(!AttackResult{outcome}.has_sparks());
    }
    CHECK(AttackResult{AttackResult::Outcome::Blocked}.has_sparks());
    CHECK(AttackResult{AttackResult::Outcome::Absorbed}.has_sparks());
    // With a damage bonus of -100%, the player's 1 damage becomes 0.
    odl::rules::Fighter player;
    player.is_player = true;
    player.strike = 100;
    player.damage_bonus_percent = -100;
    const auto weak = tally(odl::rules::CombatRules(false), player, {{0, 0, 1}, 0, 1}, {});
    CHECK(weak.max == 0);
    CHECK(weak.of(AttackResult::Outcome::Hit) > 9000);
    CHECK(weak.of(AttackResult::Outcome::Absorbed) == 0);

    constexpr std::size_t man = 30;
    constexpr std::size_t dragon = 63;
    CHECK(odl::rules::sparks_of(man).apart == 380.0F);
    CHECK(odl::rules::sparks_of(dragon).apart == 1024.0F);
    CHECK(odl::rules::sparks_of(dragon).lower == 768.0F);
    CHECK(odl::rules::sparks_of(man).guard_kind == 109);
    CHECK(odl::rules::sparks_of(dragon).kind == 109);
    CHECK(odl::rules::sparks_of(dragon).guard_kind == 118);
    CHECK(!odl::rules::is_felt_when_stopped(man));
    CHECK(odl::rules::is_felt_when_stopped(dragon));
}

TEST_CASE("the Strength of a player of the Collector's Edition adds to the damage in percent, the rest as a chance") {
    const odl::rules::CombatRules combat_rules(false);
    odl::rules::Fighter player;
    player.is_player = true;
    player.strike = 100;
    const odl::rules::Weapon club{{0, 0, 3}, 0, 1};
    const auto damage_with = [&](int more) {
        player.damage_bonus_percent = more;
        const auto all = tally(combat_rules, player, club, {});
        return std::pair(all.min, all.max);
    };
    CHECK(damage_with(0) == std::pair(3, 3));
    CHECK(damage_with(100) == std::pair(6, 6));
    CHECK(damage_with(50) == std::pair(4, 5));
    CHECK(damage_with(-50) == std::pair(1, 2));
}

TEST_CASE("an attack of the Steam release goes by the levels, and a creature does more damage to a player") {
    using Outcome = odl::rules::AttackResult::Outcome;
    const odl::rules::CombatRules combat_rules(true);
    odl::rules::Fighter creature;
    creature.level = 2;
    creature.strength = 10;
    creature.dexterity = 11;
    creature.skill = 1;
    odl::rules::Fighter player;
    player.is_player = true;
    const odl::rules::Weapon club{{0, 0, 10}, 0, 1};

    // One level above its target, a creature almost never misses. Its 10 damage is multiplied by the difficulty
    // factor, 1.25 to 1.75, and without armour up to 1 is subtracted.
    const auto sure = tally(combat_rules, creature, club, player);
    CHECK(sure.of(Outcome::Missed) < 100);
    CHECK(sure.of(Outcome::Dodged) == 0);
    CHECK(sure.min == 11);
    CHECK(sure.max == 17);

    // At the easy difficulty the damage is not multiplied, and a player below level 4 is spared up to 1 more of it.
    const auto easy = tally(odl::rules::CombatRules(true, 0), creature, club, player);
    CHECK(easy.min == 8);
    CHECK(easy.max == 10);
    const auto hardest = tally(odl::rules::CombatRules(true, 3), creature, club, player);
    CHECK(hardest.min == 29);
    CHECK(hardest.max == 35);

    player.agility = 50;
    CHECK(about(tally(combat_rules, creature, club, player).of(Outcome::Dodged), 980));

    // A player six levels under a creature misses four times in ten.
    player.dexterity = 14;
    odl::rules::Fighter ogre;
    ogre.level = 7;
    const auto unsure = tally(combat_rules, player, club, ogre);
    CHECK(unsure.of(Outcome::Missed) > 3700);
    CHECK(unsure.of(Outcome::Missed) < 4500);
}

TEST_CASE("armour of the Steam release takes up to three quarters off the damage, less against an accurate weapon") {
    const odl::rules::CombatRules combat_rules(true);
    odl::rules::Fighter player;
    player.is_player = true;
    player.strength = 10;
    odl::rules::Fighter armoured;
    armoured.armour = 100;
    // A player's hit does twice the damage now and then.
    const auto blunt = tally(combat_rules, player, {{0, 0, 100}, 0, 1}, armoured);
    CHECK(blunt.min == 25);
    CHECK(blunt.max == 50);
    const auto keen = tally(combat_rules, player, {{0, 0, 100}, 20, 1}, armoured);
    CHECK(keen.min >= 80);
    CHECK(keen.min <= 82);
}

TEST_CASE("a creature fights with the numbers of its record, which the difficulty and its encounter make stronger") {
    odl::formats::MonsterRecord kind;
    kind.hit_points = {2, 3, 4};
    kind.attack = 18;
    kind.defences = {2, 6};
    kind.delay = 1000;
    kind.experience = 200;
    kind.speed = 100;
    std::minstd_rand random(3);
    const auto unscaled = [&](const odl::rules::CombatRules& combat_rules, float strength) {
        auto apart = kind;
        apart.flags = odl::formats::MonsterRecord::Unscaled;
        const auto same = combat_rules.creature(apart, strength, random);
        return same.strike == 18 && same.armour == 6 && combat_rules.hit_points(apart, 100, strength) == 100 &&
               combat_rules.attack_delay(apart, strength) == doctest::Approx(1.5F) &&
               combat_rules.experience(apart, strength) == 200 && combat_rules.speed(apart, strength) == 100.0F;
    };

    SUBCASE("the Collector's Edition at the normal difficulty") {
        const odl::rules::CombatRules combat_rules(false);
        const float strength = combat_rules.roll_creature_strength(random);
        CHECK(strength == 1.0F);
        const auto plain = combat_rules.creature(kind, strength, random);
        CHECK(plain.level == 2);
        CHECK(plain.strike == 18);
        CHECK(plain.parry == 2);
        CHECK(plain.armour == 6);
        CHECK(!plain.is_player);
        CHECK(combat_rules.hit_points(kind, 100, strength) == 100);
        CHECK(combat_rules.attack_delay(kind, strength) == doctest::Approx(1.5F));
        CHECK(combat_rules.experience(kind, strength) == 200);
        CHECK(combat_rules.speed(kind, strength) == 100.0F);
        // A value below 0 rises by 1.
        kind.defences = {-5, -1};
        CHECK(combat_rules.creature(kind, strength, random).parry == -4);
        CHECK(combat_rules.creature(kind, strength, random).armour == 0);
    }
    SUBCASE("the Collector's Edition at the hard difficulty, and what an encounter adds") {
        const odl::rules::CombatRules combat_rules(false, 2);
        const float strength = combat_rules.roll_creature_strength(random);
        CHECK(strength == 1.75F);
        const auto tough = combat_rules.creature(kind, strength, random);
        CHECK(tough.strike == 26);
        CHECK(tough.parry == 10);
        CHECK(tough.armour == 14);
        CHECK(combat_rules.hit_points(kind, 100, strength) == 138);
        CHECK(combat_rules.hit_points(kind, 30000, strength) == 32500);
        CHECK(combat_rules.attack_delay(kind, strength) == doctest::Approx(1.124F));
        CHECK(combat_rules.experience(kind, strength) == 238);
        CHECK(combat_rules.speed(kind, strength) == 119.25F);
        CHECK(unscaled(combat_rules, strength));

        const odl::rules::CombatRules normal(false);
        const float met = normal.roll_creature_strength(random, 3);
        CHECK(met == doctest::Approx(1.3F));
        CHECK(normal.creature(kind, met, random).strike == 21);
        CHECK(normal.hit_points(kind, 100, met) == 115);
    }
    SUBCASE("the Collector's Edition at the easy difficulty") {
        const odl::rules::CombatRules combat_rules(false, 0);
        const float strength = combat_rules.roll_creature_strength(random);
        CHECK(strength == 0.65F);
        // A value from 4 to 7 loses 4 and any other loses 3, by the precision of a float.
        for (const int value : {-2, 0, 3, 4, 7, 8, 18}) {
            kind.attack = static_cast<std::int16_t>(value);
            CHECK(combat_rules.creature(kind, strength, random).strike == value - (value >= 4 && value <= 7 ? 4 : 3));
        }
        CHECK(combat_rules.hit_points(kind, 100, strength) == 100);
        CHECK(combat_rules.attack_delay(kind, strength) == doctest::Approx(1.675F));
        CHECK(combat_rules.experience(kind, strength) == 200);
        CHECK(combat_rules.speed(kind, strength) == 100.0F);
    }
    SUBCASE("the Steam release at the normal difficulty") {
        const odl::rules::CombatRules combat_rules(true);
        for (int i = 0; i < 100; ++i) {
            const float strength = combat_rules.roll_creature_strength(random);
            CHECK((strength == 1.25F || strength == 1.5F || strength == 1.75F));
            const auto tough = combat_rules.creature(kind, strength, random);
            CHECK(tough.level == 2);
            CHECK(tough.agility == (strength == 1.25F ? 5 : strength == 1.5F ? 7 : 10));
            CHECK(tough.armour == tough.agility + 4);
            CHECK(tough.strength >= 10);
            CHECK(tough.strength <= 12);
            CHECK(tough.dexterity >= 10);
            CHECK(tough.dexterity <= 12);
            CHECK(tough.skill == 1);
            CHECK(combat_rules.hit_points(kind, 100, strength) == static_cast<int>(100.0F * strength));
            CHECK(combat_rules.attack_delay(kind, strength) ==
                  doctest::Approx(0.5F + static_cast<float>(static_cast<int>(1000.0F / strength)) / 1000.0F));
        }
        CHECK(combat_rules.experience(kind, 1.5F) == 225);
        CHECK(combat_rules.speed(kind, 1.5F) == 113.0F);
        CHECK(unscaled(combat_rules, 1.5F));
        CHECK(combat_rules.roll_creature_strength(random, 4) >= 1.64F);
    }
    SUBCASE("the Steam release at the easy difficulty and at the hardest") {
        const odl::rules::CombatRules easy(true, 0);
        const float strength = easy.roll_creature_strength(random);
        CHECK(strength == 0.65F);
        const auto weak = easy.creature(kind, strength, random);
        CHECK(weak.agility == -1);
        CHECK(weak.armour == 3);
        CHECK(easy.hit_points(kind, 100, strength) == 100);
        CHECK(easy.attack_delay(kind, strength) == doctest::Approx(2.038F));
        CHECK(easy.experience(kind, strength) == 200);
        CHECK(easy.speed(kind, strength) == 80.0F);
        kind.speed = 1;
        CHECK(easy.speed(kind, strength) == 1.0F);

        const odl::rules::CombatRules hardest(true, 3);
        for (int i = 0; i < 100; ++i) {
            const float max_strength = hardest.roll_creature_strength(random);
            CHECK((max_strength == 3.0F || max_strength == 3.25F || max_strength == 3.5F));
        }
        CHECK(odl::rules::CombatRules(true, 2).roll_creature_strength(random) >= 2.0F);
    }
}

TEST_CASE("a player fights with its attributes, and a creature with the dice of its weapon") {
    odl::data::Character character;
    character.level = 3;
    character.attributes[Attribute::Strength] = 30;
    character.attributes[Attribute::Dexterity] = 13;
    character.attributes[Attribute::Agility] = 12;
    const auto player = odl::rules::CombatRules(false).player_fighter(character, {});
    CHECK(player.is_player);
    CHECK(player.level == 3);
    CHECK(player.strike == 13);
    CHECK(player.parry == 1);
    CHECK(player.damage_bonus_percent == 5);
    CHECK(player.armour == 0);
    CHECK(player.strength == 30);
    CHECK(player.agility == 12);

    odl::data::ItemRecord sword;
    sword.damage = {1, 4, 1};
    sword.accuracy = 2;
    sword.min_rolled_quality = 3;
    CHECK(odl::rules::CombatRules(false).weapon(sword).damage == sword.damage);
    CHECK(odl::rules::CombatRules(false).weapon(sword).accuracy == 2);
    CHECK(odl::rules::CombatRules(false).weapon(sword).quality == 1);
    CHECK(odl::rules::CombatRules(true).weapon(sword).quality == 3);
    sword.min_rolled_quality = 0;
    CHECK(odl::rules::CombatRules(true).weapon(sword).quality == 1);
}

TEST_CASE("what a player wears is armour to it and adds to its parry, by the rule of each release") {
    using odl::data::ItemRecord;
    // 1 a doublet, 2 a belt, 3 a shield, 4 and 5 swords, 6 bracers, 7 a ring and 8 a helm.
    odl::data::ItemTable items;
    items.items.resize(8);
    const auto item = [&](std::size_t number) -> ItemRecord& { return items.items[number - 1]; };
    struct Made {
        std::uint16_t category;
        std::uint16_t kind;
        std::int16_t armour;
        std::int16_t armour_bonus;
        std::int16_t parry_bonus;
    };
    const std::array<Made, 8> made{{{ItemRecord::Armour, 0, 4, 1, 2},
                                    {ItemRecord::Jewellery, 2, 1, 0, 0},
                                    {ItemRecord::Shield, 0, 2, 1, 3},
                                    {ItemRecord::Weapon, 0, 0, 2, 1},
                                    {ItemRecord::Weapon, 0, 0, 0, 10},
                                    {ItemRecord::Jewellery, 4, 3, 0, 0},
                                    {ItemRecord::Jewellery, 0, 7, 1, 0},
                                    {ItemRecord::Armour, 0, 5, 0, 5}}};
    for (std::size_t i = 0; i < made.size(); ++i) {
        items.items[i].category = made[i].category;
        items.items[i].kind = made[i].kind;
        items.items[i].armour = made[i].armour;
        items.items[i].armour_bonus = made[i].armour_bonus;
        items.items[i].parry_bonus = made[i].parry_bonus;
    }
    item(1).skill = 12;
    item(1).min_rolled_quality = 2;
    odl::data::Character character;
    character.attributes[Attribute::Dexterity] = 13;
    character.attributes[Attribute::Agility] = 12;
    for (std::int32_t worn = 1; worn <= 7; ++worn) {
        character.carried.push_back({worn, 1, true});
    }
    // Items that are carried but not worn, and items missing from the table, do not count.
    character.carried.push_back({8, 1, false});
    character.carried.push_back({9, 1, true});

    // The Collector's Edition: the rating of armour and of a belt, and what each thing adds. Of the
    // weapons the one in the hand alone adds anything, and the shield's rating waits for a raised guard.
    const auto plain = odl::rules::CombatRules(false).player_fighter(character, items);
    CHECK(plain.armour == 4 + 1 + (1 + 1 + 2 + 1));
    CHECK(plain.parry == 1 + 2 + 3 + 1);
    CHECK(plain.dodge == 0);
    CHECK(plain.armour_skill == 1.0);
    CHECK(plain.shield == 2);
    CHECK(!plain.guards);
    // Two of one sword are one in the hand.
    character.carried.push_back({4, 1, true});
    CHECK(odl::rules::CombatRules(false).player_fighter(character, items).parry == plain.parry);
    character.carried.pop_back();

    // The Steam release: a shield and bracers are armour too, every weapon adds its bonuses, and what adds to the
    // parry in the Collector's Edition adds to the dodge here.
    const odl::rules::CombatRules steam(true);
    const auto unskilled = steam.player_fighter(character, items);
    CHECK(unskilled.armour == 4 + 1 + 2 + 3 + (1 + 1 + 2 + 1));
    CHECK(unskilled.parry == 1);
    CHECK(unskilled.dodge == 2 + 3 + 1 + 10);
    CHECK(unskilled.shield == 2);
    // The doublet, the belt and the bracers are of the qualities 2, 1 and 1.
    CHECK(unskilled.armour_quality == 1);
    // Leather without the skill for it lowers `armour_skill` by 0.02 times the quality, times 2 as the second armour
    // skill.
    CHECK(unskilled.armour_skill == doctest::Approx(0.9 - 0.04 * 2));
    // The leather skill counts fully and the neighbouring skills by half, rounded down: 3 and 2 here. The quality is
    // subtracted from that.
    character.skills = {{11, 1}, {12, 3}, {13, 4}};
    CHECK(steam.player_fighter(character, items).armour_skill == doctest::Approx(0.9 + 0.04 * 1.5));
    // The rest of the skill counts by half, at most 5, and `armour_skill` is clamped to 0.25 to 1.5.
    item(2).skill = 15;
    item(6).skill = 15;
    character.skills[15] = 40;
    CHECK(steam.player_fighter(character, items).armour_skill == 1.5);
    character.skills.clear();
    item(1).min_rolled_quality = 20;
    CHECK(steam.player_fighter(character, items).armour_skill == 0.25);
    CHECK(steam.player_fighter(character, items).armour_quality == (20 + 1 + 1) / 3);
    CHECK(steam.player_fighter({}, items).armour_quality == 0);
}

TEST_CASE("heavy armour slows its wearer in the Steam release, and the skill for it makes up for that") {
    using odl::data::ItemRecord;
    // 1 a cloth coat, 2 a plate and 3 a belt.
    odl::data::ItemTable items;
    items.items.resize(3);
    items.items[0].category = items.items[1].category = ItemRecord::Armour;
    items.items[0].skill = 11;
    items.items[1].skill = 15;
    items.items[2].category = ItemRecord::Jewellery;
    items.items[2].kind = 2;
    odl::data::Character character;
    character.attributes[Attribute::Strength] = 20;
    const odl::rules::CombatRules steam(true);
    const auto pace = [&](std::initializer_list<std::int32_t> worn) {
        character.carried.clear();
        for (const auto item : worn) {
            character.carried.push_back({item, 1, true});
        }
        return steam.pace_in_gear(character, items);
    };
    CHECK(pace({}) == 1.0F);
    CHECK(pace({3}) == 1.0F);
    // Without the skill every piece costs a tenth, and the plate four tenths more for its weight.
    CHECK(pace({1}) == doctest::Approx(0.9F));
    CHECK(pace({2}) == 0.75F);
    CHECK(pace({1, 2}) == doctest::Approx(0.75F));
    character.skills[15] = 4;
    CHECK(pace({2}) == doctest::Approx(1.0F - 0.4F + 0.3F));
    CHECK(pace({1}) == doctest::Approx(1.3F));
    character.attributes[Attribute::Strength] = 100;
    CHECK(pace({2}) == doctest::Approx(1.0F - 0.2F + 0.3F));
    character.skills[15] = 9;
    CHECK(pace({1}) == 1.35F);
    CHECK(odl::rules::CombatRules(false).pace_in_gear(character, items) == 1.0F);
}

TEST_CASE("gear that asks for more than its wearer has costs strike, parry and time in the Collector's Edition alone") {
    using odl::data::ItemRecord;
    // 1 a cuirass that asks for Heavy Armor 2 and a Strength of 20, 2 a sword that asks for Medium Weapons 1.
    odl::data::ItemTable items;
    items.items.resize(2);
    items.items[0].category = ItemRecord::Armour;
    items.items[0].skill = 14;
    items.items[0].required_skill_level = 2;
    items.items[0].required_strength = 20;
    items.items[1].category = ItemRecord::Weapon;
    items.items[1].skill = 3;
    items.items[1].required_skill_level = 1;
    odl::data::Character character;
    character.attributes[Attribute::Strength] = 17;
    character.attributes[Attribute::Dexterity] = 13;
    character.attributes[Attribute::Agility] = 12;
    character.carried = {{1, 1, true}, {2, 1, true}};
    auto fit = character;
    fit.attributes[Attribute::Strength] = 20;
    fit.skills = {{3, 1}, {13, 1}, {14, 2}};

    const odl::rules::CombatRules collectors(false);
    const auto unhindered = collectors.player_fighter(fit, items);
    // The cuirass: 3 of Strength, 2 levels, 10 for no Heavy Armor at all and 5 for no Medium Armor. The sword: 1 level
    // and 5 for no Medium Weapons.
    const auto hindered = collectors.player_fighter(character, items);
    CHECK(hindered.strike == unhindered.strike - 2 * 26);
    CHECK(hindered.parry == unhindered.parry - 26);
    CHECK(collectors.attack_delay(character, items) ==
          doctest::Approx(collectors.attack_delay(fit, items) + 0.025F * 26));
    character.skills[13] = 1;
    CHECK(collectors.player_fighter(character, items).parry == unhindered.parry - 21);
    // Unworn gear costs nothing.
    character.carried[0].worn = false;
    CHECK(collectors.player_fighter(character, items).parry == unhindered.parry - 6);

    const odl::rules::CombatRules steam(true);
    CHECK(steam.player_fighter(character, items).skill == steam.player_fighter(fit, items).skill);
    CHECK(steam.attack_delay(character, items) == steam.attack_delay(fit, items));
}

TEST_CASE("a player of the Steam release dodges by what it wears, and its armour takes off by its skill with "
          "it and less for the quality of the pieces") {
    using Outcome = odl::rules::AttackResult::Outcome;
    const odl::rules::CombatRules combat_rules(true);
    odl::rules::Fighter attacker;
    attacker.is_player = true;
    attacker.strength = 10;
    attacker.dexterity = 50;
    odl::rules::Fighter player;
    player.is_player = true;
    player.armour = 40;
    const odl::rules::Weapon club{{0, 0, 100}, 0, 1};
    // Armour 40, divided by 1.1 for the level and by 1.1 for the quality, takes a third off.
    CHECK(tally(combat_rules, attacker, club, player).min == 67);
    player.armour_skill = 0.5;
    CHECK(tally(combat_rules, attacker, club, player).min == 84);
    // The difficulty takes 1 or 2 off the quality, which counts up to 10. `armour_skill` is still a half.
    player.armour_quality = 12;
    CHECK(tally(combat_rules, attacker, club, player).min == 91);
    CHECK(tally(combat_rules, attacker, club, player).of(Outcome::Dodged) == 0);
    player.dodge = 10;
    CHECK(about(tally(combat_rules, attacker, club, player).of(Outcome::Dodged), 1000));
}

TEST_CASE("a shield blocks every attack that reaches one who holds its guard up towards it") {
    using Outcome = odl::rules::AttackResult::Outcome;
    odl::rules::Fighter creature;
    creature.strike = 20;
    creature.dexterity = 10;
    odl::rules::Fighter player;
    player.is_player = true;
    player.parry = 20;
    player.agility = 50;
    const odl::rules::Weapon sword{{1, 4, 1}, 0, 1};
    for (const bool steam : {false, true}) {
        const odl::rules::CombatRules combat_rules(steam);
        const auto open = tally(combat_rules, creature, sword, player);
        REQUIRE(open.of(Outcome::Hit) > 3000);
        CHECK(open.of(Outcome::Blocked) == 0);

        // A parry, a miss and a dodge come before the block, as often as without a shield.
        auto player_behind = player;
        player_behind.shield = 1;
        player_behind.guards = true;
        const auto blocked = tally(combat_rules, creature, sword, player_behind);
        CHECK(blocked.of(Outcome::Hit) + blocked.of(Outcome::Absorbed) == 0);
        CHECK(about(blocked.of(Outcome::Blocked), open.of(Outcome::Hit) + open.of(Outcome::Absorbed)));
        CHECK(about(blocked.of(Outcome::Parried), open.of(Outcome::Parried)));
        CHECK(about(blocked.of(Outcome::Missed), open.of(Outcome::Missed)));

        // A guard without a shield stops nothing, and neither does a shield that is not held up.
        player_behind.shield = 0;
        CHECK(tally(combat_rules, creature, sword, player_behind).of(Outcome::Blocked) == 0);
        player_behind.shield = 1;
        player_behind.guards = false;
        CHECK(tally(combat_rules, creature, sword, player_behind).of(Outcome::Blocked) == 0);
    }
    // Steam release: a creature strikes back at once after half of the attacks at its shield.
    odl::rules::Fighter shielded;
    shielded.shield = 1;
    shielded.guards = true;
    const odl::rules::CombatRules steams(true);
    std::minstd_rand random(1);
    int blocks = 0;
    int answers = 0;
    for (int i = 0; i < 6000; ++i) {
        const auto result = steams.resolve_attack(player, sword, shielded, random);
        blocks += result.outcome == Outcome::Blocked ? 1 : 0;
        answers += steams.roll_instant_counter(result, random) && result.outcome == Outcome::Blocked ? 1 : 0;
    }
    CHECK(blocks > 3000);
    CHECK(about(answers, blocks / 2));

    // The guard of the Collector's Edition comes down after one to two seconds; that of the Steam release stays
    // for as long as the button is held, and the steps behind it play faster.
    const auto collectors = odl::rules::CombatRules(false).guard();
    CHECK(collectors.forward.pace == 0.45F);
    CHECK(collectors.sideways.pace == 0.6F);
    CHECK(collectors.back.pace == 1.0F);
    CHECK(collectors.forward.speed == 1.0F);
    CHECK(!collectors.is_held_guard);
    CHECK(!collectors.back_before_sideways);
    CHECK(collectors.seconds == 1.0F);
    CHECK(collectors.more_seconds == 1.0F);
    const auto steam = odl::rules::CombatRules(true).guard();
    CHECK(steam.forward.pace == 0.75F);
    CHECK(steam.sideways.pace == 0.75F);
    CHECK(steam.back.pace == 0.9F);
    CHECK(steam.forward.speed == 1.675F);
    CHECK(steam.sideways.speed == 1.5F);
    CHECK(steam.back.speed == 1.35F);
    CHECK(steam.is_held_guard);
    CHECK(steam.back_before_sideways);
    CHECK(steam.seconds == 0.0F);
}

TEST_CASE(
    "a player holds its breath by its Vitality and its Athletics, and water costs one without any a tenth or two") {
    odl::data::Character character;
    character.attributes[Attribute::Vitality] = 40;
    const odl::rules::CombatRules collectors(false);
    const odl::rules::CombatRules steam(true);
    CHECK(collectors.max_breath(character) == 50);
    CHECK(steam.max_breath(character) == 60);
    character.skills = {{18, 3}, {32, 9}};
    CHECK(collectors.max_breath(character) == 80);
    CHECK(steam.max_breath(character) == 150);
    character.skills[18] = 9;
    CHECK(collectors.max_breath(character) == 110);

    // By the rules of the other version the character keeps its own Athletics.
    character.skills = {{18, 7}, {32, 8}};
    odl::rules::CombatRules collectors_with_steam_rules(false);
    collectors_with_steam_rules.set_survival_rules(true);
    CHECK(collectors_with_steam_rules.max_breath(character) == 130);
    odl::rules::CombatRules steam_with_collectors_rules(true);
    steam_with_collectors_rules.set_survival_rules(false);
    CHECK(steam_with_collectors_rules.max_breath(character) == 110);

    // Drowning damage: a tenth of the 100 hit points plus 1 to 10.
    std::minstd_rand random;
    std::set<int> amounts;
    for (int i = 0; i < 1000; ++i) {
        amounts.insert(collectors.drowning_damage(character, random));
    }
    CHECK(amounts.size() == 10);
    CHECK(*amounts.begin() == 11);
    CHECK(*amounts.rbegin() == 20);
}

TEST_CASE("a player heals by itself by its Vitality, and in the Steam release by its level as well") {
    constexpr std::int32_t ring = 1;
    odl::data::ItemTable items;
    items.items.resize(ring);
    items.items[ring - 1].category = odl::data::ItemRecord::Jewellery;
    odl::data::Character character;
    character.level = 10;
    character.attributes[Attribute::Vitality] = 40;
    character.hit_points = 1;
    float clock = 0.0F;
    const auto healed = [&](const odl::rules::CombatRules& rules, int steps, float step, bool interrupted = false) {
        const auto before = character.hit_points;
        for (int i = 0; i < steps; ++i) {
            character.hit_points += rules.natural_healing(character, items, step, interrupted, clock);
        }
        return character.hit_points - before;
    };
    const auto wear_ring = [&](float regeneration) {
        items.items[ring - 1].regeneration_seconds = regeneration;
        character.carried = {{.item = ring, .worn = true}};
    };

    SUBCASE("one point every 8 seconds in the Collector's Edition, in a fight as well") {
        const odl::rules::CombatRules rules(false);
        CHECK(healed(rules, 7, 1.0F) == 0);
        CHECK(healed(rules, 1, 1.0F) == 1);
        CHECK(healed(rules, 80, 1.0F, true) == 10);
        // 8 seconds and 30 make 8 × 30 / 38.
        wear_ring(30.0F);
        clock = 0.0F;
        CHECK(healed(rules, 64, 1.0F) == 10);
        character.status_effects.diseased = true;
        CHECK(healed(rules, 80, 1.0F) == 0);
    }
    SUBCASE("the Collector's Edition saves healing up while nothing is missing") {
        const odl::rules::CombatRules rules(false);
        const auto most = rules.max_hit_points(character);
        character.hit_points = most;
        CHECK(healed(rules, 60, 1.0F) == 0);
        character.hit_points = most - 5;
        CHECK(healed(rules, 1, 0.1F) == 5);
        character.hit_points = most - 5;
        CHECK(healed(rules, 1, 0.1F) == 0);
    }
    SUBCASE("5 points a second in the Steam release, but none in a fight") {
        const odl::rules::CombatRules rules(true);
        // A point comes every seventh step, since what is over at each is lost.
        CHECK(healed(rules, 100, 0.03125F) == 14);
        CHECK(healed(rules, 100, 0.03125F, true) == 0);
        CHECK(clock == 0.0F);
        wear_ring(2.0F);
        CHECK(healed(rules, 32, 0.03125F) == 8);
        character.status_effects.poison = 1;
        CHECK(healed(rules, 100, 0.03125F) == 0);
        character.status_effects.poison = 0;
        character.hit_points = rules.max_hit_points(character) - 1;
        CHECK(healed(rules, 100, 0.03125F) == 1);
    }
    SUBCASE("by the rules of the other version, with gear that does what it does in its own") {
        odl::rules::CombatRules collectors_with_steam_rules(false);
        collectors_with_steam_rules.set_healing_rules(true);
        CHECK(healed(collectors_with_steam_rules, 100, 0.03125F) == 14);
        CHECK(healed(collectors_with_steam_rules, 100, 0.03125F, true) == 0);
        // A point every half second besides makes 7 points a second, and one every fifth step.
        wear_ring(0.5F);
        CHECK(healed(collectors_with_steam_rules, 100, 0.03125F) == 20);

        odl::rules::CombatRules steam_with_collectors_rules(true);
        steam_with_collectors_rules.set_healing_rules(false);
        character.carried.clear();
        character.hit_points = 1;
        clock = 0.0F;
        CHECK(healed(steam_with_collectors_rules, 80, 1.0F, true) == 10);
        wear_ring(2.0F);
        CHECK(healed(steam_with_collectors_rules, 80, 1.0F) == 20);
    }
    SUBCASE("below one point a second the Steam release gives more than that, after the first") {
        const odl::rules::CombatRules rules(true);
        character.level = 1;
        character.attributes[Attribute::Vitality] = 4;
        REQUIRE(rules.max_hit_points(character) > 10);
        CHECK(healed(rules, 7, 0.25F) == 0);
        CHECK(healed(rules, 1, 0.25F) == 1);
        CHECK(healed(rules, 8, 0.25F) == 4);
    }
}

TEST_CASE("a deep fall hurts a player, less with its Athletics, and in the Steam release by what it has left") {
    constexpr std::uint16_t athletics = 18;
    constexpr std::uint16_t athletics_of_steam = 32;
    odl::data::Character character;
    character.hit_points = 100;
    std::minstd_rand random;
    // The least and the most damage of a fall.
    const auto damage_by = [&](const odl::rules::CombatRules& rules, float height) {
        std::set<int> amounts;
        for (int i = 0; i < 4000; ++i) {
            amounts.insert(rules.fall_damage(character, height, random));
        }
        return std::pair{*amounts.begin(), *amounts.rbegin()};
    };
    const auto damage = [&](bool steam, float height) { return damage_by(odl::rules::CombatRules(steam), height); };
    CHECK(damage(false, 4095.0F) == std::pair{0, 0});
    CHECK(damage(true, 4095.0F) == std::pair{0, 0});
    CHECK(damage(false, 4096.0F) == std::pair{1, 2});
    CHECK(damage(false, 3072.0F + 2048.0F + 512.0F) == std::pair{3, 7});
    // Four times the safe height costs from half of the hit points to all of them.
    CHECK(damage(true, 4.0F * 3072.0F) == std::pair{56, 100});
    CHECK(damage(true, 4096.0F) == std::pair{16, 20});

    character.skills = {{athletics, 1}, {athletics_of_steam, 2}};
    CHECK(damage(false, 4096.0F) == std::pair{1, 1});
    CHECK(damage(true, 5119.0F) == std::pair{0, 0});
    // By the rules of the other version the character keeps its own Athletics.
    odl::rules::CombatRules collectors_with_steam_rules(false);
    collectors_with_steam_rules.set_survival_rules(true);
    CHECK(damage_by(collectors_with_steam_rules, 4607.0F) == std::pair{0, 0});
    CHECK(damage_by(collectors_with_steam_rules, 4.0F * 3584.0F) == std::pair{56, 100});
    CHECK(collectors_with_steam_rules.fall_stagger().seconds == 1.4F);
    odl::rules::CombatRules steam_with_collectors_rules(true);
    steam_with_collectors_rules.set_survival_rules(false);
    CHECK(damage_by(steam_with_collectors_rules, 4607.0F) == std::pair{0, 0});
    CHECK(damage_by(steam_with_collectors_rules, 4608.0F) == std::pair{1, 1});
    CHECK(steam_with_collectors_rules.fall_stagger().seconds == 1.5F);
    character.heraldries = std::uint64_t{1} << odl::rules::acrobat_heraldry;
    CHECK(damage(false, 5119.0F) == std::pair{0, 0});
    CHECK(damage(true, 6655.0F) == std::pair{0, 0});
}

TEST_CASE("the numbers of a player in the Collector's Edition, without its gear and with it") {
    using odl::rules::CombatRules;
    const CombatRules rules(false);
    odl::data::Character character;
    character.hit_points = 50;
    character.attributes = {30, 20, 21, 20, 20, 25};
    odl::data::ItemTable items;
    odl::data::ItemRecord armour;
    armour.category = odl::data::ItemRecord::Armour;
    armour.strike_bonus = 3;
    armour.parry_bonus = 2;
    armour.damage_bonus_percent = -15;
    armour.influence_bonus = 4;
    armour.attack_delay = -124;
    armour.required_strength = 32;
    items.items = {armour};
    character.carried = {{1, 1, true}};

    // An attack every 610 ms at an Agility of 20, where the quickest at 12 is every 724.
    const auto bare = rules.sheet(character, items, false);
    CHECK(bare == CombatRules::Sheet{21, 5, 18, 5, 12});
    // It lacks 2 of the Strength that the armour asks for: 2 less strike and parry, and 50 ms.
    const auto geared = rules.sheet(character, items, true);
    CHECK(geared == CombatRules::Sheet{21 + 3 - 2, 5 - 15, 35, 5 + 2 - 2, 12 + 4});

    character.heraldries = std::uint64_t{1} << 12 | std::uint64_t{1} << 11;
    CHECK(rules.sheet(character, items, false) == CombatRules::Sheet{23, 5, 28, 9, 27});
    character.attributes[odl::data::Strength] = 10;
    CHECK(rules.sheet(character, {}, true).damage_percent == 0);

    // 100 × 724 / 900 is 80.4.
    character.heraldries = 0;
    items.items[0].required_strength = 0;
    items.items[0].attack_delay = 290;
    CHECK(rules.sheet(character, items, true).speed_percent == -19);
}

TEST_CASE("the numbers of the fight in the equipment window of Steam") {
    using odl::data::ItemRecord;
    using odl::data::PackSlot;
    using Damage = odl::rules::CombatRules::FightNumbers::Damage;
    const odl::rules::CombatRules rules(true);
    constexpr std::uint16_t bow = 2;
    odl::data::ItemTable items;
    items.items.resize(6);
    auto& fist = items.items[0];
    auto& sword = items.items[1];
    auto& dagger = items.items[2];
    auto& armour = items.items[3];
    fist.category = sword.category = dagger.category = items.items[4].category = ItemRecord::Weapon;
    fist.damage = {1, 3, 0};
    sword.damage = {2, 4, 3};
    sword.skill = 2;
    sword.strike_bonus = -6;
    sword.damage_bonus_percent = 10;
    dagger.damage = {1, 6, 1};
    dagger.skill = 3;
    armour.category = ItemRecord::Armour;
    armour.armour = 40;
    armour.critical_bonus = 50;
    armour.parry_bonus = 4;
    armour.damage_bonus_percent = 5;
    armour.attack_delay = -261;
    items.items[4].kind = bow;
    items.items[4].skill = 5;
    items.items[5].category = ItemRecord::Shield;

    odl::data::Character character;
    character.level = 11;
    character.attributes[Attribute::Dexterity] = 15;
    character.attributes[Attribute::Agility] = 20;
    // 17 is Parry.
    character.skills = {{2, 4}, {3, 20}, {5, 40}, {17, 6}};

    const auto bare = rules.fight_numbers(character, items);
    CHECK(bare.strike == 80 + 15);
    CHECK(bare.damage == Damage{1, 3});
    CHECK(!bare.second_damage);
    // 300 and 1500 / 7, in hundredths.
    CHECK(bare.critical == doctest::Approx(5.14));
    // It attacks every 610 ms, and 724 / 610 is 1.
    CHECK(bare.speed == 0);
    CHECK(bare.parry == doctest::Approx(6.0 / 2.1));
    CHECK(bare.dodge == doctest::Approx(0.2 * 20 / 1.1));
    CHECK(bare.protection == 0.0);

    const auto worn = [](std::int32_t item, std::uint16_t slot, std::vector<odl::data::ItemMake::Bonus> bonuses) {
        return odl::data::Character::Carried{
            .item = item, .worn = true, .make = odl::data::ItemMake{1, 1, std::move(bonuses)}, .slot = slot};
    };
    using namespace odl::rules;
    character.carried = {worn(2, PackSlot::MainHand, {{damage_bonus, 2}, {critical_bonus, 25}}),
                         worn(3, PackSlot::SecondHand, {{damage_bonus, 1}}),
                         worn(4, PackSlot::Torso, {{damage_bonus, 4}, {strike_bonus, 3}, {dodge_bonus, 1}}),
                         worn(5, PackSlot::Ranged, {{damage_bonus, 50}})};
    for (const bool ranged : {false, true}) {
        character.ranged_in_hand = ranged;
        const auto geared = rules.fight_numbers(character, items);
        CHECK(geared.strike == 80 + 15 - 6 + 3);
        // 15 % of 11 to 17, and of 3 to 8, each cut to an integer. The armour adds to the main hand.
        CHECK(geared.damage == Damage{11 + 1, 17 + 2});
        CHECK(geared.second_damage == Damage{3 + 0, 8 + 1});
        CHECK(geared.critical == doctest::Approx(5.14 + 0.5 + 0.25));
        // 724 / 349 is 2.
        CHECK(geared.speed == 100);
        CHECK(geared.parry == doctest::Approx((6 + 0.5 * 4) / 2.1));
        CHECK(geared.dodge == doctest::Approx(0.2 * 20 / 1.1 + 4 + 1));
        // 40 × 0.9 / 2.1 / 1.1 is 15.58.
        CHECK(geared.protection == doctest::Approx(15.5));
    }

    // 22 adds 10 % damage and 10 speed, and 35 adds 2 to the strike, 10 % damage and 2 to the dodge.
    character.heraldries = std::uint64_t{1} << 22 | std::uint64_t{1} << 35;
    character.status_effects.statuses = {{odl::data::Status::RuneArmour, 10}};
    const auto honoured = rules.fight_numbers(character, items);
    CHECK(honoured.strike == 80 + 15 - 6 + 3 + 2);
    CHECK(honoured.damage == Damage{11 + 3, 17 + 5});
    CHECK(honoured.second_damage == Damage{3 + 1, 8 + 2});
    CHECK(honoured.speed == 110);
    CHECK(honoured.dodge == doctest::Approx(0.2 * 20 / 1.1 + 4 + 1 + 2));
    // 15 % more armour is 17.92.
    CHECK(honoured.protection == doctest::Approx(17.9));

    character.heraldries = 0;
    armour.damage_bonus_percent = -50;
    armour.attack_delay = 200;
    armour.armour = 1000;
    sword.strike_bonus = -200;
    character.carried[1] = worn(6, PackSlot::SecondHand, {});
    const auto worse = rules.fight_numbers(character, items);
    CHECK(worse.strike == 5);
    // The 40 % that come off are cut to an integer too.
    CHECK(worse.damage == Damage{11 - 4, 17 - 6});
    CHECK(!worse.second_damage);
    CHECK(worse.speed == -100);
    CHECK(worse.protection == 75.0);
    character.attributes[Attribute::Dexterity] = 300;
    CHECK(rules.fight_numbers(character, items).strike == 100);
    character.level = 1;
    CHECK(rules.fight_numbers(odl::data::Character{}, {}).damage == Damage{0, 0});
}

TEST_CASE("the attack delay of a player goes by its Agility, and it swings quicker with its level in the Steam release "
          "alone") {
    odl::data::Character character;
    character.level = 5;
    character.attributes[Attribute::Agility] = 20;
    for (const bool steam : {false, true}) {
        const odl::rules::CombatRules combat_rules(steam);
        CHECK(combat_rules.attack_delay(character, {}) == doctest::Approx(0.61F));
        CHECK(combat_rules.max_hit_points(character) ==
              (steam ? odl::rules::steam::max_hit_points({0, 0}, 5, 0) : odl::rules::collectors::max_hit_points(0)));
        CHECK(combat_rules.attack_speed(character, 0) == doctest::Approx(steam ? 1.1F : 1.0F));
        // Two daggers are slower.
        CHECK(combat_rules.attack_speed(character, 3) == doctest::Approx(steam ? 0.88F : 1.0F));
    }
}

TEST_CASE("a player of the Collector's Edition spends what it earns on attributes and skills, and a level adds to it") {
    const auto rules = test_character_rules();
    const odl::rules::Growth growth(false, rules);
    odl::data::Character character;
    character.race = 2;
    character.hit_points = 10;
    character.attributes[Attribute::Intellect] = 10;

    CHECK(growth.earn(character, 6500) == 6500);
    CHECK(character.experience == 6500);
    CHECK(character.points == 6500);
    // The level waits until the character page opens. Levels 2 and 3 add 2,500 and 5,000 points.
    CHECK(character.level == 1);
    CHECK(growth.level_up(character) == 2);
    CHECK(character.level == 3);
    CHECK(character.points == 14000);
    CHECK(growth.next_level(character).asked == 14000);
    CHECK(growth.experience_of_level(3).shown == 6000);
    CHECK(growth.experience_of_level(1).shown == 0);
    CHECK(growth.level_up(character) == 0);
    CHECK(character.points == 14000);

    CHECK(growth.price(character, Attribute::Intellect) == 1000);
    CHECK(growth.raise(character, Attribute::Intellect));
    CHECK(character.attributes[Attribute::Intellect] == 11);
    CHECK(character.points == 13000);

    // Skill 2 is open to everyone. A point of Intellect over 10 takes half a percent off.
    CHECK(growth.price_of_skill(character, 2) == 995);
    CHECK(growth.raise_skill(character, 2));
    CHECK(character.skills.at(2) == 1);
    CHECK(character.points == 12005);
    // The hidden skill has no price, and skill 1 is only for the classes that list it. Class 1 learns it for half.
    CHECK(!growth.price_of_skill(character, 0));
    CHECK(!growth.price_of_skill(character, 1));
    CHECK(!growth.raise_skill(character, 1));
    character.classes[0] = 1;
    CHECK(growth.price_of_skill(character, 1) == 497);
    // Skill 3 builds on skill 2 at level 4, and cannot rise to the level of skill 2 or above it.
    CHECK(!growth.price_of_skill(character, 3));
    character.skills[2] = 4;
    CHECK(growth.price_of_skill(character, 3));
    character.skills[3] = 4;
    CHECK(!growth.price_of_skill(character, 3));

    // Skill experience counts below the limit, takes its amount off the price, and raises the skill when it reaches the
    // price.
    character.skills = {{2, 1}};
    CHECK(growth.add_skill_experience(character, 2, 990, 3));
    CHECK(character.skill_experience.at(2) == 990);
    CHECK(growth.price_of_skill(character, 2) == 1000);
    CHECK(growth.add_skill_experience(character, 2, 1005, 3));
    CHECK(character.skills.at(2) == 2);
    CHECK(character.skill_experience.at(2) == 5);
    CHECK(!growth.add_skill_experience(character, 2, 5, 2));
    // A price below what is gained already asks for nothing, and gives no points back.
    auto learned = character;
    learned.skill_experience[2] = 100000;
    CHECK(growth.price_of_skill(learned, 2) == 0);
    CHECK(growth.raise_skill(learned, 2));
    CHECK(learned.points == character.points);
    CHECK(!growth.add_skill_experience(character, 4, 5, 9));
    CHECK(growth.raise_skill(character, 2));
    CHECK(character.skills.at(2) == 3);
    CHECK(character.skill_experience.empty());
    CHECK(character.points == 12005 - 3975);

    // The skill experience of an attack: 1 to 5 points, while the skill is less than two levels above the target.
    std::minstd_rand random;
    growth.add_attack_experience(character, 2, 1, random);
    CHECK(character.skill_experience.empty());
    growth.add_attack_experience(character, 2, 2, random);
    CHECK(character.skill_experience.at(2) >= 1);
    CHECK(character.skill_experience.at(2) <= 5);
    growth.add_attack_experience(character, 0, 9, random);
    CHECK(character.skill_experience.size() == 1);

    // A dead player earns and buys nothing.
    auto dead = character;
    dead.hit_points = 0;
    CHECK(growth.earn(dead, 500) == 0);
    CHECK(!growth.raise(dead, Attribute::Intellect));
    CHECK(!growth.raise_skill(dead, 2));
    CHECK(dead == [&] {
        auto same = character;
        same.hit_points = 0;
        return same;
    }());
}

TEST_CASE("the points that a player of Steam puts into its attributes are its own until it spends them") {
    odl::data::Character character;
    character.attributes = {10, 11, 12, 13, 14, 15};
    character.attribute_points = 2;
    odl::rules::BonusPoints points(character);
    CHECK(points.offered());
    points.take_back_one(Attribute::Agility);
    CHECK(points.left(character) == 2);
    points.put_in_one(character, Attribute::Agility);
    points.put_in_one(character, Attribute::Honor);
    CHECK(points.left(character) == 0);
    // There is no third one.
    points.put_in_one(character, Attribute::Honor);
    CHECK(points.put_in(Attribute::Honor) == 1);
    points.take_back_one(Attribute::Agility);
    CHECK(points.put_in(Attribute::Agility) == 0);
    CHECK(points.left(character) == 1);
    CHECK(character.attributes == std::array<std::int16_t, 6>{10, 11, 12, 13, 14, 15});
    CHECK(character.attribute_points == 2);

    // A level brings more while the window is open. The player is dead, and has not put in all.
    character.attribute_points += 3;
    CHECK(points.left(character) == 4);
    points.put_in_one(character, Attribute::Strength);
    character.hit_points = 0;
    points.spend(character);
    CHECK(character.attributes == std::array<std::int16_t, 6>{11, 11, 12, 13, 14, 16});
    CHECK(character.attribute_points == 3);

    CHECK(!odl::rules::BonusPoints(odl::data::Character{}).offered());
}

TEST_CASE("a player of the Steam release gains levels, which bring points, and banks experience for more") {
    const auto rules = test_character_rules(true);
    const odl::rules::Growth growth(true, rules);
    const odl::rules::CombatRules combat_rules(true);
    odl::data::Character character;
    character.hit_points = 5;
    character.classes[0] = 1;
    character.attributes[Attribute::Honor] = 30;
    character.attributes[Attribute::Vitality] = 10;

    // Each point of Honor over 20 pays a percent more, up to half as much again.
    growth.earn(character, 1000);
    CHECK(character.experience == 1100);
    CHECK(character.bank == 1100);
    CHECK(growth.level_up(character) == 1);
    CHECK(character.level == 2);
    CHECK(character.points == 3);
    CHECK(character.attribute_points == 3);
    CHECK(character.hit_points == combat_rules.max_hit_points(character));
    CHECK(character.hit_points > 5);
    CHECK(character.mana == combat_rules.max_mana(character));
    CHECK(growth.next_level(character).asked == 2500);
    CHECK(growth.next_level(character).shown == 2600);
    CHECK(growth.experience_of_level(3).shown == 2600);
    CHECK(growth.experience_of_level(2).shown == 1000);
    CHECK(growth.experience_of_level(1).shown == 0);
    // The bank buys a skill point for each 1,000 times the level.
    CHECK(character.bank == 1100);
    growth.earn(character, 1000);
    CHECK(growth.level_up(character) == 0);
    CHECK(character.points == 4);
    CHECK(character.bank == 200);
    auto honored = character;
    honored.attributes[Attribute::Honor] = 90;
    CHECK(growth.earn(honored, 1000) == 1500);
    CHECK(honored.experience == character.experience + 1500);

    CHECK(growth.price(character, Attribute::Strength) == 1);
    CHECK(growth.raise(character, Attribute::Strength));
    CHECK(character.attributes[Attribute::Strength] == 1);
    CHECK(character.attribute_points == 2);

    // A skill point opens a skill of one of the player's classes, as skill 1, or one that is open to all, as skill 8.
    // Skill 5 is for other classes alone.
    CHECK(growth.price_of_skill(character, 1) == 1);
    CHECK(growth.price_of_skill(character, 8) == 1);
    CHECK(!growth.price_of_skill(character, 5));
    auto classless = character;
    classless.classes = {};
    CHECK(!growth.may_have(classless, 1));
    CHECK(growth.raise_skill(classless, 8));
    CHECK(classless.skills.at(8) == 1);
    CHECK(classless.points == character.points - 1);
    CHECK(growth.raise_skill(character, 1));
    CHECK(character.skills.at(1) == 1);
    CHECK(character.points == 3);
    // The next point is 100 skill experience, the price of the second level. A skill does not pass the player's level.
    CHECK(growth.raise_skill(character, 1));
    CHECK(character.skills.at(1) == 2);
    CHECK(character.skill_experience.empty());
    CHECK(character.points == 2);
    CHECK(!growth.price_of_skill(character, 1));
    CHECK(!growth.raise_skill(character, 1));
    // Experience from use takes the skill one level further, where the experience left over is lost.
    CHECK(growth.add_skill_experience(character, 1, 250, 3));
    CHECK(character.skills.at(1) == 3);
    CHECK(character.skill_experience.empty());
    CHECK(!growth.add_skill_experience(character, 1, 50, 3));

    // An attack on a target ten levels below the player or more gives no skill experience.
    std::minstd_rand random;
    character.level = 12;
    growth.add_attack_experience(character, 1, 2, random);
    CHECK(character.skill_experience.empty());
    growth.add_attack_experience(character, 1, 3, random);
    CHECK(character.skill_experience.at(1) >= 1);
    CHECK(character.skill_experience.at(1) <= 4);
}

TEST_CASE("an NPC may start a player on a class that has a slot left, and in the Collector's Edition only a player "
          "with the attributes and the skills of the class") {
    const auto collectors_rules = test_character_rules(false);
    const auto steam_rules = test_character_rules(true);
    const odl::rules::Growth collectors(false, collectors_rules);
    const odl::rules::Growth steam(true, steam_rules);
    odl::data::Character character;
    character.classes = {1, 0, -5, 0, 0};
    // What the invented class 6 asks for, less a point of Honor.
    character.attributes = {20, 5, 30, 0, 15, 44};
    character.skills = {{1, 3}, {2, 6}, {4, 7}, {6, 2}};

    CHECK(!collectors.can_take_class(character, 2, 3, 6));
    CHECK(steam.can_take_class(character, 2, 3, 6));
    character.carried.push_back({.item = 40, .worn = true});
    character.carried[0].make = odl::data::ItemMake{1, 1, {{Attribute::Honor + 1, 1}}};
    CHECK(collectors.can_take_class(character, 2, 3, 6));
    character.skills[4] = 6;
    CHECK(!collectors.can_take_class(character, 2, 3, 6));
    // Class 4 asks for nothing, and there is no class 9.
    CHECK(collectors.can_take_class(character, 1, 1, 4));
    CHECK(!collectors.can_take_class(character, 1, 1, 9));
    CHECK(steam.can_take_class(character, 1, 1, 9));

    // A slot with a class or with the open quest for a class is not free.
    for (const auto* growth : {&collectors, &steam}) {
        CAPTURE(growth->is_steam_version());
        CHECK(!growth->can_take_class(character, 0, 2, 4));
        CHECK(!growth->can_take_class(character, 2, 2, 4));
        CHECK(growth->can_take_class(character, 2, 3, 4));
        CHECK(!growth->can_take_class(character, 2, 5, 4));
    }

    CHECK(steam.ability_of_class(1) == 952);
    CHECK(steam.ability_of_class(4) == 955);
    CHECK(steam.ability_of_class(5) == 0);
    CHECK(steam.ability_of_class(0) == 0);
    CHECK(collectors.ability_of_class(1) == 0);
}

TEST_CASE("the harder a hit, the worse and the longer its target staggers, by the measure of each release") {
    using odl::rules::CombatRules;
    using odl::rules::DamageTaken;
    using Severity = odl::rules::Stagger::Severity;
    // The distinct results over many rolls, each with its duration in milliseconds.
    using Outcomes = std::set<std::pair<std::optional<Severity>, long>>;
    std::minstd_rand random(1);
    // `body_type` defaults to a human one.
    const auto outcomes = [&](bool steam, const DamageTaken& damage, bool recently_hurt = false,
                              std::size_t body_type = 30) {
        Outcomes seen;
        for (int i = 0; i < 200; ++i) {
            const auto stagger = CombatRules(steam).stagger(damage, recently_hurt, body_type, random);
            seen.insert(stagger ? std::pair{std::optional(stagger->severity), std::lround(stagger->seconds * 1000.0F)}
                                : std::pair{std::optional<Severity>(), 0L});
        }
        return seen;
    };
    const Outcomes steadily{{std::nullopt, 0}};

    SUBCASE("the Collector's Edition, by how often the damage divides by 3") {
        const auto of = [&](std::int32_t lost) { return outcomes(false, {lost, 1000, 1000}); };
        CHECK(of(2) == Outcomes{{Severity::Light, 200}});
        CHECK(of(3) == Outcomes{{Severity::Light, 300}, {Severity::Medium, 500}});
        CHECK(of(9) == Outcomes{{Severity::Medium, 600}, {Severity::Heavy, 1200}});
        CHECK(of(27) == Outcomes{{Severity::Heavy, 1300}});
        CHECK(of(100000) == Outcomes{{Severity::Heavy, 1500}});
        // A target hurt a moment ago staggers only from damage that is large compared with its remaining hit points.
        CHECK(outcomes(false, {2, 1000, 1000}, true) == steadily);
        CHECK(outcomes(false, {1003, 1000, 5000}, true) == Outcomes{{Severity::Heavy, 1500}});
        CHECK(CombatRules(false).seconds_recently_hurt() == 3.0F);
    }
    SUBCASE("the Steam release, by the twentieths of its most hit points") {
        const auto of = [&](std::int32_t lost) { return outcomes(true, {lost, 50, 100}); };
        CHECK(of(9) == steadily);
        CHECK(of(10) == Outcomes{{Severity::Light, 300}});
        CHECK(of(15) == Outcomes{{Severity::Medium, 600}});
        CHECK(of(20) == Outcomes{{Severity::Medium, 700}, {Severity::Heavy, 1300}});
        CHECK(of(25) == Outcomes{{Severity::Heavy, 1400}});
        CHECK(of(99) == Outcomes{{Severity::Heavy, 1500}});
        CHECK(outcomes(true, {99, 50, 100}, true) == steadily);
        CHECK(CombatRules(true).seconds_recently_hurt() == 0.1F);
    }
    SUBCASE("a medium or heavy hit knocks a goblin down one time in two, and a heavy one a borloth") {
        constexpr std::size_t borloth = 73;
        for (const bool steam : {false, true}) {
            CAPTURE(steam);
            const DamageTaken light{steam ? 10 : 2, 1000, 100};
            const DamageTaken harder{steam ? 15 : 3, 1000, 100};
            const DamageTaken hard{steam ? 20 : 27, 1000, 100};
            for (const std::size_t goblin : {20U, 31U, 155U}) {
                CAPTURE(goblin);
                CHECK(outcomes(steam, harder, false, goblin).contains({Severity::Knockdown, 1750}));
                CHECK(outcomes(steam, harder, false, goblin).size() > 1);
                CHECK(outcomes(steam, light, false, goblin).contains({Severity::Knockdown, 1750}) == steam);
            }
            CHECK(outcomes(steam, hard, false, borloth).contains({Severity::Knockdown, 4000}));
            // A borloth is one of the big body types, which damage of 3 never staggers.
            CHECK(outcomes(steam, harder, false, borloth) == (steam ? outcomes(steam, harder) : steadily));
            CHECK(outcomes(steam, harder) == outcomes(steam, harder, false, 41));
        }
    }
    SUBCASE("a big body type does not stagger from damage below 5 to 9, and damage too slight to stagger is told "
            "apart") {
        constexpr std::size_t ogre = 25;
        for (const bool steam : {false, true}) {
            CAPTURE(steam);
            CHECK(outcomes(steam, {4, 1000, 20}, false, ogre) == steadily);
            CHECK(outcomes(steam, {7, 1000, 20}, false, ogre).contains({std::nullopt, 0}));
            CHECK(outcomes(steam, {7, 1000, 20}, false, ogre).size() > 1);
            CHECK(!outcomes(steam, {9, 1000, 20}, false, ogre).contains({std::nullopt, 0}));
            CHECK(!CombatRules(steam).hit_reaction({4, 1000, 1000}, true, ogre, random).slight);
        }
        CHECK(CombatRules(false).hit_reaction({2, 1000, 1000}, true, 30, random).slight);
        CHECK(!CombatRules(false).hit_reaction({2, 1000, 1000}, false, 30, random).slight);
        CHECK(CombatRules(true).hit_reaction({99, 50, 100}, true, 30, random).slight);
        CHECK(CombatRules(true).hit_reaction({5, 50, 100}, false, 30, random).slight);
        CHECK(!CombatRules(true).hit_reaction({6, 50, 100}, false, 30, random).slight);
    }
}

TEST_CASE("claws are lit before an attack, which costs the first try of a combo") {
    using odl::rules::claw_light_of;
    using Lit = std::array<bool, 2>;
    const auto move = [](std::uint8_t style, float hits_after) {
        odl::rules::Move made;
        made.style = style;
        made.hits = {{hits_after}};
        return made;
    };
    // The attack interval is half a second and the delay of the record: one second here.
    constexpr float attack_delay = 1.5F;
    const auto lost = [&](const odl::rules::ClawLight& light) { return light.wait + light.wait_share * attack_delay; };
    CHECK(!claw_light_of({.body_type = 38}, move(0xC, 0.5F)));
    CHECK(!claw_light_of({.body_type = 20, .claws = true}, move(0xC, 0.5F)));

    const auto opener = claw_light_of({.body_type = 38, .claws = true}, move(0xC, 0.5F));
    REQUIRE(opener);
    CHECK(opener->emitter == 58);
    CHECK(opener->lights == Lit{true, true});
    CHECK(opener->uses_attempt);
    CHECK(lost(*opener) == doctest::Approx(0.4F + 0.5F));
    CHECK(opener->claws_delay == doctest::Approx(1.5F));
    const auto ends_row = claw_light_of({.body_type = 154, .claws = true}, move(0xE, 0.5F));
    REQUIRE(ends_row);
    CHECK(ends_row->emitter == 60);
    CHECK(ends_row->lights == Lit{true, false});
    CHECK(!ends_row->uses_attempt);
    CHECK(ends_row->claws_delay == doctest::Approx(0.75F));

    const auto big_claw_light = claw_light_of({.body_type = 72, .claws = true}, move(0x15, 0.6F));
    REQUIRE(big_claw_light);
    CHECK(big_claw_light->emitter == 58);
    CHECK(big_claw_light->lights == Lit{true, false});
    CHECK(big_claw_light->uses_attempt);
    CHECK(lost(*big_claw_light) == doctest::Approx(0.3F + 0.5F));
    CHECK(!claw_light_of({.body_type = 72, .claws = true}, move(0x16, 0.2F))->uses_attempt);

    const auto small_claw_light = claw_light_of({.body_type = 12, .claws = true}, move(3, 0.45F));
    REQUIRE(small_claw_light);
    CHECK(small_claw_light->emitter == 50);
    CHECK(small_claw_light->lights == Lit{true, false});
    CHECK(small_claw_light->uses_attempt);
    CHECK(lost(*small_claw_light) == doctest::Approx(attack_delay));
    CHECK(small_claw_light->claws_delay == doctest::Approx(0.7F));

    const auto any = claw_light_of({.body_type = 85, .claws = true}, move(2, 0.4F));
    REQUIRE(any);
    CHECK(any->emitter == 74);
    CHECK(any->lights == Lit{true, true});
    CHECK(!any->uses_attempt);
    CHECK(claw_light_of({.body_type = 157, .claws = true}, move(0x15, 0.4F))->uses_attempt);
    CHECK(claw_light_of({.body_type = 157, .claws = true}, move(0x15, 0.4F))->emitter == 85);
    CHECK(claw_light_of({.body_type = 45, .claws = true}, move(0xC, 0.5F))->emitter == 85);
}

TEST_CASE("a thief takes gold by the level of its victim, and a leap rises and comes down by its release") {
    namespace theft = odl::rules::theft;
    const auto rolling = [](std::size_t rolled) {
        return [rolled](std::size_t below) { return std::min(rolled, below - 1); };
    };
    CHECK(theft::chance(1, 1) == 54);
    CHECK(theft::chance(3, 20) == 45);
    CHECK(theft::chance(20, 1) == 90);
    CHECK(theft::gold(3, rolling(0)) == 30);
    CHECK(theft::gold(3, rolling(99)) == 44);
    CHECK(theft::gold(0, rolling(99)) == 14);
    CHECK(theft::pile(1) == 81);
    CHECK(theft::pile(10) == 81);
    CHECK(theft::pile(11) == 110);
    CHECK(theft::pile(500) == 729);
    CHECK(theft::pile(501) == 720);
    CHECK(theft::pile(1001) == 731);
    CHECK(theft::flee_chance(1) == 73);
    CHECK(theft::flee_chance(40) == 20);

    const auto leap = odl::rules::leap_of(20, false);
    CHECK(leap.pace == 4.0F);
    CHECK(leap.height(0.3125F) == doctest::Approx(666.7F).epsilon(0.001));
    CHECK(leap.height(0.5413F) == doctest::Approx(0.0F).epsilon(1.0));
    const auto steam_leap = odl::rules::leap_of(20, true);
    CHECK(steam_leap.height(0.3608F) == doctest::Approx(769.8F).epsilon(0.001));
    CHECK(steam_leap.height(0.625F) == doctest::Approx(0.0F).epsilon(1.0));
    CHECK(odl::rules::leap_of(73, false).pace == 7.0F);
}

TEST_CASE("each body type has its own moves: a goblin's two attacks, an ogre's heavy one, a man's combo of swings") {
    using odl::rules::Attacker;
    using odl::rules::Hit;
    using odl::rules::Move;
    using odl::rules::StyleBonus;
    using odl::rules::every_move;
    using odl::rules::next_move;
    using Actions = std::set<std::size_t>;
    const auto min_roll = [](std::size_t) { return std::size_t{0}; };
    const auto max_roll = [](std::size_t below) { return below - 1; };

    SUBCASE("a body type without moves of its own strikes plainly, and two body types show nothing") {
        const auto plain = next_move({.body_type = 3}, min_roll);
        CHECK(plain.action == 10);
        CHECK(plain.hits == std::vector<Hit>{{0.35F}});
        CHECK(plain.combo_state == 0);
        CHECK(plain.bonus == StyleBonus{});
        CHECK(every_move({.body_type = 3}).size() == 1);
        CHECK(!next_move({.body_type = 4}, min_roll).action);
        CHECK(odl::rules::attack_actions({.body_type = 4}).empty());
    }
    SUBCASE("a goblin") {
        constexpr std::size_t goblin = 20;
        const auto first = next_move({.body_type = goblin}, min_roll);
        CHECK(first.action == 71);
        CHECK(first.hits == std::vector<Hit>{{0.45F}});
        CHECK(first.takes == doctest::Approx(0.6F));
        CHECK(first.extra_time == doctest::Approx(0.1F));
        CHECK(first.window == doctest::Approx(0.2F));
        CHECK(first.combo_state != 0);
        const auto second = next_move({.body_type = goblin, .combo_state = first.combo_state}, min_roll);
        CHECK(second.action == 72);
        CHECK(second.hits == std::vector<Hit>{{0.25F}});
        CHECK(second.combo_state == 0);
        CHECK(odl::rules::attack_actions({.body_type = goblin}) == Actions{71, 72});
    }
    SUBCASE("an ogre") {
        constexpr std::size_t ogre = 25;
        const auto heavy = next_move({.body_type = ogre}, min_roll);
        CHECK(heavy.action == 41);
        CHECK(heavy.busy == doctest::Approx(1.6F));
        CHECK(heavy.bonus == StyleBonus{2, 100, 256.0F});
        const auto moves = every_move({.body_type = ogre});
        REQUIRE(moves.size() == 5);
        CHECK(std::ranges::count(moves, std::optional<std::size_t>(71), &Move::action) == 4);
        CHECK(moves.back().busy == doctest::Approx(1.5F));
        CHECK(odl::rules::attack_actions({.body_type = ogre}) == Actions{41, 71, 72});
        // One kind of ogre rests for three seconds after one swing in eight.
        const auto rests =
            next_move({.body_type = ogre, .kind = 416, .combo_state = moves.back().combo_state}, min_roll);
        CHECK(rests.action == 72);
        CHECK(rests.min_wait == doctest::Approx(3.0F));
        CHECK(every_move({.body_type = ogre, .kind = 416}).size() == 1 + 4 * 8);
    }
    SUBCASE("a man with a weapon in one hand") {
        constexpr std::size_t man = 62;
        Attacker who{.body_type = man};
        Actions standing;
        for (int i = 0; i < 4; ++i) {
            const auto move = next_move(who, min_roll);
            REQUIRE(move.action);
            standing.insert(*move.action);
            who.combo_state = move.combo_state;
        }
        CHECK(standing == Actions{101, 102, 103, 121});
        CHECK(who.combo_state == 0);
        // The swing that ends the other combo sweeps round the man, then strikes ahead.
        Move last;
        for (int i = 0; i < 4; ++i) {
            last = next_move(who, max_roll);
            who.combo_state = last.combo_state;
        }
        CHECK(last.action == 122);
        REQUIRE(last.hits.size() == 2);
        CHECK(last.hits[0].sweep == Hit::Sweep{1023.0F, 0.0F, 0.43F});
        CHECK(!last.hits[1].sweep);
        CHECK(last.bonus == StyleBonus{4, 100, 256.0F});
        CHECK(odl::rules::attack_actions({.body_type = man}) == Actions{101, 102, 103, 106, 107, 108, 121, 122});
    }
    SUBCASE("a sweep meets whoever is inside its arc, the later the further along") {
        using odl::rules::arc_position;
        const Hit::Sweep round{0.0F, 1023.0F, 0.58F};
        CHECK(arc_position(round, 0.0F) == doctest::Approx(0.0F));
        CHECK(arc_position(round, -512.0F) == doctest::Approx(512.0F / 1023.0F));
        const Hit::Sweep back_round{1023.0F, 0.0F, 0.43F};
        CHECK(arc_position(back_round, 0.0F) == doctest::Approx(1.0F));
        CHECK(arc_position(back_round, 256.0F) == doctest::Approx(767.0F / 1023.0F));
        // A quarter of a turn to the one side, and to the other.
        const Hit::Sweep quarter{0.0F, 256.0F, 0.16F};
        CHECK(arc_position(quarter, 128.0F) == doctest::Approx(0.5F));
        CHECK(!arc_position(quarter, -128.0F));
        CHECK(!arc_position(quarter, 300.0F));
        const Hit::Sweep other_quarter{1024.0F, 768.0F, 0.16F};
        CHECK(arc_position(other_quarter, -128.0F) == doctest::Approx(0.5F));
        CHECK(arc_position(other_quarter, 896.0F) == doctest::Approx(0.5F));
        CHECK(!arc_position(other_quarter, 128.0F));
        // The half in front, from one side to the other.
        const Hit::Sweep front{768.0F, 1280.0F, 0.23F};
        CHECK(arc_position(front, 0.0F) == doctest::Approx(0.5F));
        CHECK(arc_position(front, 2048.0F - 256.0F) == doctest::Approx(0.0F));
        CHECK(!arc_position(front, 512.0F));
    }
    SUBCASE("what it holds and how far its target is change the moves of some body types") {
        CHECK(next_move({.body_type = 10}, min_roll).action == 10);
        CHECK(next_move({.body_type = 10, .claws = true}, min_roll).action == 28);
        CHECK(next_move({.body_type = 0x26, .stance = 5}, min_roll).action == 41);
        CHECK(next_move({.body_type = 0x46, .distance = 1000.0F}, min_roll).action == 67);
        CHECK(next_move({.body_type = 0x46, .distance = 3000.0F}, min_roll).action == 27);
        CHECK(odl::rules::attack_actions({.body_type = 0x46}) == Actions{27, 67, 73, 74, 75});
    }
}

TEST_CASE("a player opens a combo by how it moves, and ends it by its skill or, in the Steam release, on a held "
          "button") {
    using odl::rules::Footing;
    using odl::rules::Hit;
    using odl::rules::next_move;
    using odl::rules::PlayerAttacker;
    using odl::rules::StyleBonus;
    using Styles = std::vector<int>;
    using Actions = std::set<std::size_t>;
    const auto min_roll = [](std::size_t) { return std::size_t{0}; };
    // The styles of the moves that a click after each move gives, up to a move that nothing follows.
    const auto clicked = [&](PlayerAttacker who) {
        Styles styles;
        do {
            const auto move = next_move(who, min_roll);
            styles.push_back(move.style);
            who.combo_state = move.combo_state;
        } while (who.combo_state != 0 && styles.size() < 10);
        return styles;
    };

    SUBCASE("it opens by where it steps") {
        CHECK(next_move({.weapon_stance = 1}, min_roll).style == 0x15);
        CHECK(next_move({.weapon_stance = 1, .footing = Footing::Left}, min_roll).style == 0x1B);
        CHECK(next_move({.weapon_stance = 1, .footing = Footing::Right}, min_roll).style == 0x1B);
        const auto back = next_move({.weapon_stance = 1, .footing = Footing::Back}, min_roll);
        CHECK(back.action == 26);
        CHECK(back.hits == std::vector<Hit>{{0.525F}});
        CHECK(back.combo_state == 0);
        CHECK(back.bonus == StyleBonus{.strike = 1});
        // Of the two stances with a pair, only the first swings both weapons back.
        CHECK(next_move({.weapon_stance = 3, .footing = Footing::Back}, min_roll).hits ==
              std::vector<Hit>{{0.4F}, {0.9F, std::nullopt, true}});
        CHECK(next_move({.weapon_stance = 4, .footing = Footing::Back}, min_roll).hits == std::vector<Hit>{{0.525F}});
        CHECK(next_move({.weapon_stance = 6}, min_roll).style == 0x2F);
        CHECK(next_move({.weapon_stance = 6, .footing = Footing::Left}, min_roll).style == 0x37);
        CHECK(next_move({.weapon_stance = 6, .footing = Footing::Right}, min_roll).style == 0x33);
        CHECK(next_move({.weapon_stance = 6, .footing = Footing::Back}, min_roll).hits ==
              std::vector<Hit>{{0.2F}, {0.53F, std::nullopt, true}});
        CHECK(next_move({.weapon_stance = 1, .footing = Footing::Jump}, min_roll) == back);
        const auto kick = next_move({.weapon_stance = 6, .footing = Footing::Jump}, min_roll);
        CHECK(kick.style == 0x3B);
        CHECK(kick.hits == std::vector<Hit>{{0.23F}});
        CHECK(kick.combo_state == 0);
        // A combo that can still go on does so in the air.
        CHECK(next_move({.weapon_stance = 1, .combo_state = 0x3D, .footing = Footing::Jump}, min_roll).style == 0x16);
    }
    SUBCASE("in the Collector's Edition the last move of a combo with a weapon asks for skill") {
        CHECK(clicked({.weapon_stance = 1}) == Styles{0x15, 0x16, 0x17});
        CHECK(clicked({.weapon_stance = 1, .skilled = true}) == Styles{0x15, 0x16, 0x17, 0x1A});
        CHECK(clicked({.weapon_stance = 2}) == Styles{0x15, 0x16, 0x17, 0x18});
        CHECK(clicked({.weapon_stance = 2, .skilled = true}) == Styles{0x15, 0x16, 0x17, 0x18, 0x1A});
        CHECK(clicked({.weapon_stance = 5, .skilled = true}) == Styles{0x15, 0x16, 0x17, 0x18, 0x1A});
        CHECK(clicked({.weapon_stance = 1, .footing = Footing::Left}) == Styles{0x1B, 0x1C, 0x1D});
        CHECK(clicked({.weapon_stance = 1, .footing = Footing::Left, .skilled = true}) ==
              Styles{0x1B, 0x1C, 0x1D, 0x20});
        CHECK(clicked({.weapon_stance = 2, .footing = Footing::Left, .skilled = true}) ==
              Styles{0x1B, 0x1C, 0x1D, 0x1E, 0x20});
        // Both stances with a pair have the same combo.
        CHECK(clicked({.weapon_stance = 4, .skilled = true}) == clicked({.weapon_stance = 3, .skilled = true}));
        CHECK(clicked({.weapon_stance = 3, .skilled = true}) == Styles{0x15, 0x16, 0x17, 0x1A});

        // The last move of one weapon: two hits, and no walking for 1.4 seconds.
        const auto last = next_move({.weapon_stance = 1, .combo_state = 0x3F, .skilled = true}, min_roll);
        CHECK(last.action == 121);
        CHECK(last.hits == std::vector<Hit>{{0.33F}, {0.95F, std::nullopt, true}});
        CHECK(last.busy == doctest::Approx(1.4F));
        CHECK(last.bonus == StyleBonus{4, 100, 256.0F});
        // That of a pair: a hit of each weapon, then a sweep of each to its side.
        const auto pair_move = next_move({.weapon_stance = 3, .combo_state = 0x3F, .skilled = true}, min_roll);
        CHECK(pair_move.hits == std::vector<Hit>{{0.73F},
                                                 {0.76F, std::nullopt, true},
                                                 {1.1F, Hit::Sweep{0, 256, 0.16F}},
                                                 {1.1F, Hit::Sweep{1024, 768, 0.16F}, true}});
    }
    SUBCASE("bare hands strike twice, and Kung Fu has combos that ask for no skill in the Collector's Edition") {
        const auto punch = next_move({.weapon_stance = 0}, min_roll);
        CHECK(punch.action == 101);
        CHECK(punch.hits == std::vector<Hit>{{0.65F}});
        CHECK(punch.takes == doctest::Approx(0.8F));
        CHECK(punch.window == doctest::Approx(0.3F));
        CHECK(punch.bonus == StyleBonus{.more_reach = 256.0F});
        CHECK(clicked({.weapon_stance = 0, .skilled = true}) == Styles{0x15, 0x16});
        CHECK(clicked({.weapon_stance = 0, .footing = Footing::Left}) == Styles{0x1B, 0x1C});

        CHECK(clicked({.weapon_stance = 6}) == Styles{0x2F, 0x30, 0x31, 0x2B});
        CHECK(clicked({.weapon_stance = 6, .footing = Footing::Left}) == Styles{0x37, 0x38, 0x39, 0x2D});
        CHECK(clicked({.weapon_stance = 6, .footing = Footing::Right}) == Styles{0x33, 0x34, 0x35, 0x2C});
        CHECK(next_move({.weapon_stance = 6, .combo_state = 0x21}, min_roll).bonus == StyleBonus{2, 400, 256.0F});
        for (const int style : {0x15, 0x16, 0x1A, 0x1B, 0x20, 1}) {
            CHECK(!odl::rules::counts_kung_fu(static_cast<std::uint8_t>(style)));
        }
        for (const int style : {0x2B, 0x2C, 0x2D, 0x2F, 0x30, 0x31, 0x33, 0x37, 0x3B}) {
            CHECK(odl::rules::counts_kung_fu(static_cast<std::uint8_t>(style)));
        }
    }
    SUBCASE("in the Steam release no click gives the last move, and a held button does after any move") {
        CHECK(clicked({.steam_version = true, .weapon_stance = 1, .skilled = true}) == Styles{0x15, 0x16, 0x17});
        CHECK(clicked({.steam_version = true, .weapon_stance = 2, .skilled = true}) == Styles{0x15, 0x16, 0x17, 0x18});
        CHECK(clicked({.steam_version = true, .weapon_stance = 6, .skilled = true}) == Styles{0x2F, 0x30, 0x31});
        CHECK(next_move({.steam_version = true, .weapon_stance = 1}, min_roll).combo_state_if_held == 0);

        struct Held {
            std::uint8_t weapon_stance;
            Footing footing;
            std::uint8_t combo_state;
            float seconds;
            std::uint8_t style;
        };
        for (const auto& held : {Held{1, Footing::Ahead, 0x40, 0.4F, 0x1A}, Held{2, Footing::Ahead, 0x40, 0.7F, 0x1A},
                                 Held{5, Footing::Ahead, 0x40, 1.0F, 0x1A}, Held{1, Footing::Left, 0x4A, 0.4F, 0x20},
                                 Held{3, Footing::Right, 0x4A, 0.8F, 0x20}, Held{6, Footing::Ahead, 0x22, 0.8F, 0x2B},
                                 Held{6, Footing::Right, 0x2C, 1.2F, 0x2C}, Held{6, Footing::Left, 0x36, 1.2F, 0x2D}}) {
            CAPTURE(held.weapon_stance);
            CAPTURE(held.combo_state);
            const auto move = next_move(
                {.steam_version = true, .weapon_stance = held.weapon_stance, .footing = held.footing, .skilled = true},
                min_roll);
            CHECK(move.combo_state_if_held == held.combo_state);
            CHECK(move.held_for == doctest::Approx(held.seconds));
            const auto last = next_move({.steam_version = true,
                                         .weapon_stance = held.weapon_stance,
                                         .combo_state = held.combo_state,
                                         .skilled = true},
                                        min_roll);
            CHECK(last.style == held.style);
            CHECK(last.combo_state == 0);
            CHECK(last.combo_state_if_held == 0);
        }
    }
    SUBCASE("the actions of a weapon stance are those of every move that it can make") {
        CHECK(odl::rules::attack_actions(PlayerAttacker{.weapon_stance = 0}) == Actions{26, 101, 102, 106, 107});
        const Actions with_one_weapon{26, 101, 102, 103, 106, 107, 108, 121, 122};
        CHECK(odl::rules::attack_actions(PlayerAttacker{.weapon_stance = 1}) == with_one_weapon);
        CHECK(odl::rules::attack_actions(PlayerAttacker{.steam_version = true, .weapon_stance = 1}) == with_one_weapon);
        CHECK(odl::rules::attack_actions(PlayerAttacker{.weapon_stance = 6}) ==
              Actions{10, 26, 111, 112, 113, 114, 115, 134, 135, 136, 160});
    }
}

TEST_CASE("a player strikes with its skill in the weapon that deals the hit, or with Kung Fu, by the rule of each "
          "release") {
    using odl::data::ItemRecord;
    using odl::rules::CombatRules;
    // 1 the empty hand, 2 a sword, 3 a dagger and 4 a sword for two hands.
    odl::data::ItemTable items;
    items.items.resize(4);
    const auto item = [&](std::size_t number) -> ItemRecord& { return items.items[number - 1]; };
    for (std::size_t number = 2; number <= 4; ++number) {
        item(number).category = ItemRecord::Weapon;
    }
    item(2).skill = 3;
    item(3).skill = 2;
    item(4).skill = 4;
    item(4).flags = ItemRecord::TwoHanded;
    odl::data::Character character;
    character.level = 9;
    character.attributes[Attribute::Dexterity] = 20;
    constexpr std::uint8_t swing = 0x15;
    constexpr std::uint8_t punch = 0x2F;

    SUBCASE("the Collector's Edition") {
        const CombatRules combat_rules(false);
        character.skills = {{1, 5}, {2, 7}, {3, 6}, {7, 2}, {8, 4}};
        const int strike = combat_rules.player_fighter(character, items).strike;
        const auto with_sword = combat_rules.attacker(character, items, item(2), swing, false);
        CHECK(with_sword.strike == strike + 12);
        CHECK(with_sword.weapon_skill == 6);
        CHECK(with_sword.kung_fu == 0);
        // The second hit: half the skill, 10 less, and the 4 of the skill of two such weapons.
        const auto second = combat_rules.attacker(character, items, item(2), swing, true);
        CHECK(second.strike == strike + 6 - 10 + 4);
        CHECK(second.weapon_skill == 3);
        CHECK(combat_rules.attacker(character, items, item(3), swing, true).strike == strike + 6 - 10 + 2);
        // A weapon of another skill has no skill of two weapons, and the empty hand has no skill at all.
        CHECK(combat_rules.attacker(character, items, item(4), swing, true).strike == strike - 10);
        CHECK(combat_rules.attacker(character, items, item(1), swing, false).strike == strike);
        const auto kick = combat_rules.attacker(character, items, item(1), punch, false);
        CHECK(kick.strike == strike + 10);
        CHECK(kick.weapon_skill == 5);
        CHECK(kick.kung_fu == 5);
    }
    SUBCASE("the Steam release") {
        const CombatRules combat_rules(true);
        character.skills = {{3, 6}, {4, 8}, {7, 2}, {8, 4}, {46, 5}, {49, 1}};
        const int skill = combat_rules.player_fighter(character, items).skill;
        CHECK(combat_rules.attacker(character, items, item(2), swing, false).skill == skill + 6);
        // No higher than halfway to the skill of two weapons, and to that of a weapon for two hands.
        CHECK(combat_rules.attacker(character, items, item(2), swing, true).skill == skill + 5);
        CHECK(combat_rules.attacker(character, items, item(4), swing, false).skill == skill + 5);
        CHECK(combat_rules.attacker(character, items, item(4), swing, true).skill == skill + 3);
        // A weapon without a skill counts the level of the player.
        CHECK(combat_rules.attacker(character, items, item(1), swing, false).skill == skill + 9);
        const auto kick = combat_rules.attacker(character, items, item(1), punch, false);
        CHECK(kick.skill == skill + 10);
        CHECK(kick.kung_fu == 5);
        CHECK(kick.weapon_skill == 0);
    }
    SUBCASE("without Kung Fu a player holds its fists as anybody, and with it in a way of its own") {
        CHECK(odl::rules::weapon_stance(character, items, 46) == 0);
        character.skills[46] = 1;
        CHECK(odl::rules::weapon_stance(character, items, 46) == 6);
        CHECK(odl::rules::weapon_stance(character, items, 1) == 0);
        character.carried.push_back({2, 1, true});
        CHECK(odl::rules::weapon_stance(character, items, 46) != 6);
    }
}

TEST_CASE("the combat skills count in an attack: Parry against it, and the weapon's or Kung Fu for it") {
    using Outcome = odl::rules::AttackResult::Outcome;
    using odl::rules::CombatRules;
    using odl::rules::Fighter;
    const auto same = [](const Tally& one, const Tally& other) {
        return one.outcomes == other.outcomes && one.min == other.min && one.max == other.max;
    };

    SUBCASE("the Collector's Edition") {
        const CombatRules combat_rules(false);
        const odl::rules::Weapon sword{{1, 4, 1}, 0, 1};
        Fighter creature;
        creature.strike = 20;
        Fighter player;
        player.is_player = true;
        player.parry = 20;
        auto skilled = player;
        skilled.parry = 0;
        skilled.parry_skill = 10;
        // The Parry skill counts twice against a melee attack, and once against a missile.
        CHECK(same(tally(combat_rules, creature, sword, skilled), tally(combat_rules, creature, sword, player)));
        std::minstd_rand random(1);
        std::minstd_rand same_random(1);
        skilled.parry_skill = 20;
        for (int i = 0; i < 1000; ++i) {
            CHECK(combat_rules.resolve_missile(creature, sword, skilled, 0.0F, random).outcome ==
                  combat_rules.resolve_missile(creature, sword, player, 0.0F, same_random).outcome);
        }

        // The skill of the attacker in its weapon comes off the armour of its target.
        Fighter attacker;
        attacker.is_player = true;
        attacker.strike = 20;
        Fighter armoured;
        armoured.armour = 40;
        auto more_armoured = armoured;
        more_armoured.armour = 45;
        auto with_skill = attacker;
        with_skill.weapon_skill = 5;
        CHECK(same(tally(combat_rules, with_skill, sword, more_armoured),
                   tally(combat_rules, attacker, sword, armoured)));

        // Kung Fu of 4 adds 3 to 7 to the damage of a kick.
        const odl::rules::Weapon fist{{0, 0, 10}, 0, 1};
        auto kicks = attacker;
        kicks.kung_fu = 4;
        const auto kicked = tally(combat_rules, kicks, fist, Fighter{});
        CHECK(kicked.min == 13);
        CHECK(kicked.max == 17);
        // Half of it counts as accuracy against the armour, which stops 28 of a hundred hits without it.
        CHECK(about(tally(combat_rules, attacker, fist, armoured).of(Outcome::Absorbed), 2800));
        kicks.kung_fu = 20;
        CHECK(about(tally(combat_rules, kicks, fist, armoured).of(Outcome::Absorbed), 1800));
    }
    SUBCASE("the Steam release") {
        const CombatRules combat_rules(true);
        const odl::rules::Weapon club{{0, 0, 100}, 0, 1};
        Fighter creature;
        creature.level = 2;
        creature.dexterity = 11;
        creature.skill = 1;
        Fighter player;
        player.is_player = true;
        player.agility = 50;
        player.parry_skill = 20;
        player.weapon_skill = 10;
        // Parry of 20 and half the 10 in its weapon, over 1.1 for its level, less 0.2 for the level above it: 22.5
        // in a hundred. The same roll then dodges in 9.8 of a hundred.
        const auto warded = tally(combat_rules, creature, club, player);
        CHECK(about(warded.of(Outcome::Parried), 2250));
        CHECK(about(warded.of(Outcome::Dodged), 980));

        // Kung Fu of 4 adds 3 to 7 to the damage, before a hit of a player does twice the damage. Without armour up to
        // 1 is subtracted.
        Fighter kicks;
        kicks.is_player = true;
        kicks.strength = 10;
        kicks.kung_fu = 4;
        const auto kicked = tally(combat_rules, kicks, club, Fighter{});
        CHECK(kicked.min == 102);
        CHECK(kicked.max == 214);
    }
}

TEST_CASE("Iron Will takes off the damage that staggers, and in the Steam release a twentieth for each level") {
    using odl::rules::CombatRules;
    using Severity = odl::rules::Stagger::Severity;
    constexpr std::size_t human = 30;
    std::minstd_rand random(1);
    const auto staggers = [&](bool steam, const odl::rules::DamageTaken& damage, int iron_will) {
        std::set<std::optional<Severity>> seen;
        for (int i = 0; i < 200; ++i) {
            const auto stagger = CombatRules(steam).stagger(damage, false, human, random, iron_will);
            seen.insert(stagger ? std::optional(stagger->severity) : std::nullopt);
        }
        return seen;
    };
    // The Collector's Edition takes a roll below the level plus 2 off the 27 that are lost.
    CHECK(staggers(false, {27, 1000, 1000}, 0) == std::set<std::optional<Severity>>{Severity::Heavy});
    CHECK(staggers(false, {27, 1000, 1000}, 7) == std::set<std::optional<Severity>>{Severity::Medium, Severity::Heavy});
    CHECK(staggers(false, {27, 1000, 1000}, 40).contains(std::nullopt));
    // The Steam release takes all of it off at 20.
    CHECK(!staggers(true, {25, 50, 100}, 0).contains(std::nullopt));
    CHECK(staggers(true, {25, 50, 100}, 20) == std::set<std::optional<Severity>>{std::nullopt});
}

TEST_CASE("collectors rules: a spell scales with the skill over its level and shrinks below it") {
    using namespace odl::rules::collectors;
    CHECK(scaled(60, 30, 0, 1.0F) == doctest::Approx(60));
    CHECK(scaled(60, 30, 5, 1.0F) == doctest::Approx(75));
    CHECK(scaled(60, 30, 5, 1.2F) == doctest::Approx(90));
    CHECK(scaled(60, 30, -5, 1.0F) == doctest::Approx(30));
    CHECK(scaled(60, 30, -20, 2.0F) == doctest::Approx(12));
}

TEST_CASE("steam rules: experience and levels") {
    using namespace odl::rules::steam;
    const std::vector<int> totals{0, 1000, 2500, 4750, 8125, 13187, 20780, 32017, 48423, 72047};
    const std::vector<int> shown{0, 1000, 2600, 5160, 9256, 15809, 26293, 42857, 68696, 108488};
    for (std::size_t i = 0; i < totals.size(); ++i) {
        const int level = static_cast<int>(i) + 1;
        CHECK(experience_of_level(level) == totals[i]);
        CHECK(shown_experience_of_level(level) == shown[i]);
        CHECK(level_of(totals[i]) == level);
        if (level > 1) {
            CHECK(level_of(totals[i] - 1) == level - 1);
        }
    }
    CHECK(experience_of_level(30) == 10410008);
    CHECK(experience_of_level(31) - experience_of_level(30) == 1022000);
}

TEST_CASE("steam rules: hit points and mana by the first two classes") {
    using namespace odl::rules::steam;
    constexpr std::uint8_t fighter = 1;
    constexpr std::uint8_t mage = 2;
    constexpr std::uint8_t adept = 3;
    constexpr std::uint8_t rogue = 4;
    constexpr std::uint8_t knight = 5;
    CHECK(max_hit_points({fighter}, 1, 14) == 48);
    CHECK(max_hit_points({mage}, 1, 14) == 46);
    CHECK(max_hit_points({mage, fighter}, 1, 14) == 47);
    CHECK(max_hit_points({mage, rogue}, 1, 14) == 47);
    CHECK(max_hit_points({rogue, fighter}, 1, 14) == 48);
    CHECK(max_hit_points({adept, knight}, 1, 14) == 47);
    // Levels 6 to 10 add half of the vitality each, level 11 all of it.
    CHECK(max_hit_points({fighter}, 11, 15) == 10 + 30 + 110 + 5 * 7 + 2 * 7);
    CHECK(max_hit_points({fighter}, 1000, 500) == 0xFFFF);

    CHECK(max_mana({mage}, 1, 12) == 74);
    CHECK(max_mana({fighter}, 1, 12) == 47);
    CHECK(max_mana({mage, adept}, 1, 12) == 111);
    CHECK(max_mana({fighter, mage}, 1, 12) == 79);
    CHECK(max_mana({mage, rogue}, 1, 12) == 79);
    CHECK(max_mana({fighter, rogue}, 1, 12) == 57);
    CHECK(max_mana({mage}, 6, 13) == 26 - 2 + 72 + 40 + 6);
}

TEST_CASE("steam rules: what a skill and a spell cost") {
    using namespace odl::rules::steam;
    using odl::data::SkillGroup;
    auto rules = test_character_rules(true);
    rules.skills[1].group = SkillGroup::Weapons;
    rules.skills[2].group = SkillGroup::General;
    rules.skills[3].group = SkillGroup::Thief;
    CHECK(skill_price(rules, {1}, 1, 0, 0) == 100);
    CHECK(skill_price(rules, {1}, 1, 4, 0) == 400);
    CHECK(skill_price(rules, {1}, 1, 4, 13) == 390);
    CHECK(skill_price(rules, {1}, 1, 4, 300) == 320);
    CHECK(skill_price(rules, {1}, 2, 0, 0) == 100);
    CHECK(skill_price(rules, {1}, 2, 3, 0) == 450);
    CHECK(skill_price(rules, {1}, 3, 3, 0) == 450);
    CHECK(skill_price(rules, {1, 4}, 3, 3, 0) == 300);

    CHECK(mana_cost(0, 5, 1) == 0);
    CHECK(mana_cost(10, 1, 1) == 8);
    CHECK(mana_cost(10, 1, 9) == 8);
    CHECK(mana_cost(10, 11, 1) == 15);
}

TEST_CASE("a new character of the Collector's Edition has its race's attributes and 10,000 points to spend") {
    auto rules = test_character_rules();
    rules.races[4].attributes = {20, 8, 9, 9, 20, 10};
    std::minstd_rand random;
    const odl::data::ItemTable no_items;
    const auto urgoth =
        odl::rules::new_character(rules, no_items, false, {"Grak", 4, false, 3, 3, {2, 0, 1}, true}, random);
    CHECK(urgoth.name == "Grak");
    CHECK(urgoth.race == 4);
    CHECK(!urgoth.is_female);
    CHECK(urgoth.look == odl::data::Look{2, 0, 1});
    CHECK(urgoth.is_right_handed);
    CHECK(urgoth.classes == std::array<std::int8_t, 5>{3, 0, 0, 0, 0});
    CHECK(urgoth.heraldries == 8);
    CHECK(urgoth.attributes == std::array<std::int16_t, 6>{20, 8, 9, 9, 20, 10});
    CHECK(urgoth.skills.empty());
    CHECK(urgoth.level == 1);
    CHECK(urgoth.experience == 0);
    CHECK(urgoth.points == 10000);
    CHECK(urgoth.attribute_points == 0);
    CHECK(urgoth.hit_points == 60);
    CHECK(urgoth.mana == 0);
    CHECK(urgoth.gold == 0);
    CHECK(urgoth.quests == decltype(urgoth.quests){});
    CHECK(urgoth.dialogue_states.empty());

    // A female is weaker and less hardy, cleverer and nimbler.
    const auto female = odl::rules::new_character(rules, no_items, false, {"Mara", 4, true}, random);
    CHECK(female.is_female);
    CHECK(female.attributes == std::array<std::int16_t, 6>{18, 10, 9, 10, 19, 10});
    CHECK(female.hit_points == 58);
    CHECK(female.classes[0] == 1);
    CHECK(female.heraldries == 1);

    CHECK_THROWS_AS(odl::rules::new_character(rules, no_items, false, {"", 8}, random), std::out_of_range);
}

TEST_CASE("in the Collector's Edition a new character keeps what it has bought, and the class kit comes last") {
    const auto rules = test_character_rules();
    std::minstd_rand random;
    const odl::data::ItemTable no_items;
    odl::rules::Choice choice{"Bran"};
    const auto before = odl::rules::new_character(rules, no_items, false, choice, random);
    choice.points = 1234;
    choice.put_in[odl::data::Vitality] = 3;
    choice.skills = {{2, 4}};
    const auto hero = odl::rules::new_character(rules, no_items, false, choice, random);
    CHECK(hero.points == 1234);
    CHECK(hero.skills == choice.skills);
    CHECK(hero.attributes[odl::data::Vitality] == before.attributes[odl::data::Vitality] + 3);
    // It has to heal up to the maximum that it has bought.
    CHECK(hero.hit_points == before.hit_points);

    const auto unfinished = odl::rules::unfinished_character(rules, no_items, false, choice, random);
    REQUIRE(unfinished.carried.size() == rules.kit.size());
    CHECK(hero.carried.size() == rules.kit.size() + rules.classes[1].kit.size());
    CHECK(unfinished.skills == hero.skills);
}

TEST_CASE("the hair that a new character can choose, and the look it starts with, go by its race and sex") {
    using odl::data::Look;
    using odl::rules::first_look;
    using odl::rules::hair_styles_of;
    for (const auto race : std::array<std::uint8_t, 2>{0, 1}) {
        CHECK(hair_styles_of(race, false) == 7);
        CHECK(hair_styles_of(race, true) == 3);
    }
    CHECK(hair_styles_of(2, false) == 3);
    for (const auto race : std::array<std::uint8_t, 4>{3, 4, 5, 6}) {
        CHECK(hair_styles_of(race, false) == 0);
        CHECK(first_look(race, false) == Look{});
    }
    CHECK(first_look(0, false) == Look{0, 0, 0});
    CHECK(first_look(0, true) == Look{0, 0, 1});
    CHECK(first_look(1, false) == Look{0, 0, 1});
    CHECK(first_look(1, true) == Look{0, 0, 2});
    CHECK(first_look(2, false) == Look{0, 0, 2});
}

TEST_CASE("the quests and the rank decide which heraldries a character can choose from, without those it has") {
    using Numbers = std::vector<std::uint8_t>;
    using odl::rules::offered_heraldries;
    odl::data::Character character;
    character.quests[22] = 1;
    CHECK(offered_heraldries(character, 0) == Numbers{0, 1, 2, 3, 4});
    CHECK(offered_heraldries(character, 1) == Numbers{0, 6, 9, 11});
    character.quests[9] = -1;
    character.quests[23] = 2;
    character.quests[57] = 1;
    character.quests[46] = 1;
    character.quests[18] = 4;
    CHECK(offered_heraldries(character, 1) == Numbers{0, 2, 6, 7, 8, 9, 11, 12});
    CHECK(offered_heraldries(character, 2) == Numbers{0, 2, 6, 7, 8, 9, 11, 12, 14});
    character.heraldries = 1 << 0 | 1 << 11;
    CHECK(offered_heraldries(character, 0) == Numbers{1, 2, 3, 4});
    CHECK(offered_heraldries(character, 2) == Numbers{2, 6, 7, 8, 9, 12, 14});
}

TEST_CASE("a new character is given the kit of everyone and that of its class, and wears what can be worn") {
    using odl::data::Character;
    using odl::data::ItemRecord;
    // The items in the test's kits: 12 is a potion, 14 a second sword without the `ShownOnCharacter` flag,
    // 15 a crystal, 21 to 23 armour, 30 a sword, 31 a staff, 32 a dagger and 33 a throwing knife. The potion and
    // the crystal are stackable; the kit names 50 for the knife, which is not.
    odl::data::ItemTable items;
    items.items.resize(33);
    const auto item = [&](std::size_t number) -> ItemRecord& { return items.items[number - 1]; };
    item(12).category = ItemRecord::Potion;
    item(15).category = ItemRecord::Crystal;
    item(12).flags = item(15).flags = ItemRecord::Stackable;
    for (const std::size_t armour : {21, 22, 23}) {
        item(armour).category = ItemRecord::Armour;
    }
    for (const std::size_t weapon : {14, 30, 31, 32, 33}) {
        item(weapon).category = ItemRecord::Weapon;
        item(weapon).stance = 1;
    }
    item(31).stance = 5;
    item(32).flags = ItemRecord::ShownOnCharacter;
    item(33).kind = 1;
    std::minstd_rand random;
    using Carried = std::vector<Character::Carried>;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto rules = test_character_rules(steam);
        const auto class_member = [&](std::uint8_t number) {
            return odl::rules::new_character(rules, items, steam, {"", 0, false, number}, random);
        };
        // The fighter takes off the first armour to wear that of its class. In the Steam release the second sword is
        // not worn at all.
        const auto fighter = class_member(1);
        CHECK(fighter.carried ==
              Carried{{21, 1, false}, {22, 1, true}, {12, 3, false}, {30, 1, true}, {23, 1, true}, {14, 1, !steam}});
        CHECK(odl::rules::weapon_in_hand(fighter, items) == &item(30));
        CHECK(odl::rules::weapon_stance(fighter, items, kung_fu) == 1);

        const auto mage = class_member(2);
        CHECK(mage.carried == Carried{{21, 1, true}, {22, 1, true}, {12, 3, false}, {31, 1, true}, {15, 200, false}});
        CHECK(odl::rules::weapon_stance(mage, items, kung_fu) == 5);

        // A class without its own kit has only the common kit, and fights with its fists.
        const auto adept = class_member(3);
        CHECK(adept.carried == Carried{{21, 1, true}, {22, 1, true}, {12, 3, false}});
        CHECK(odl::rules::weapon_in_hand(adept, items) == nullptr);
        CHECK(odl::rules::weapon_stance(adept, items, kung_fu) == 0);

        // A second visible melee weapon is in the other hand. A throwing weapon is in neither.
        auto rogue = class_member(4);
        CHECK(rogue.carried == Carried{{21, 1, true}, {22, 1, true}, {12, 3, false}, {32, 1, true}, {32, 1, true},
                                       {33, 1, true}});
        CHECK(odl::rules::weapon_in_hand(rogue, items) == &item(32));
        CHECK(odl::rules::weapon_stance(rogue, items, kung_fu) == 3);
        rogue.carried[4].worn = false;
        CHECK(odl::rules::weapon_stance(rogue, items, kung_fu) == 1);
        // A weapon whose stance no body type has is ignored.
        item(32).stance = 7;
        CHECK(odl::rules::weapon_stance(rogue, items, kung_fu) == 0);
        item(32).stance = 1;

        // An item that the table does not have is carried and no more.
        auto fewer = items;
        fewer.items.resize(22);
        CHECK(odl::rules::new_character(rules, fewer, steam, {"", 0, false, 1}, random).carried ==
              Carried{{21, 1, false}, {22, 1, true}, {12, 3, false}, {30, 1, false}, {23, 1, false}, {14, 1, !steam}});
    }
}

TEST_CASE("in the Steam version the spells, potions and scrolls of a kit go on the quick slots that it names") {
    using odl::data::Character;
    using odl::data::ItemRecord;
    odl::data::ItemTable items;
    items.items.resize(3);
    items.items[0].category = ItemRecord::Potion;
    items.items[1].category = ItemRecord::ArcaneSpell;
    items.items[2].category = ItemRecord::Tool;
    odl::data::CharacterRules rules = test_character_rules(true);
    rules.kit = {{1, 3, 10}, {2, 1, 0}, {3, 1, 0}, {3, 1, 1}, {1, 1, -1}, {1, 1, 24}, {1, 1, -2}, {4, 1, 2}};
    rules.classes[1].kit = {{2, 1, 23}};
    std::minstd_rand random;
    std::array<std::int32_t, Character::quick_slot_count> expected{2};
    expected[10] = 1;
    expected[23] = 2;
    CHECK(odl::rules::new_character(rules, items, true, {}, random).quick_slots == expected);
    CHECK(odl::rules::new_character(rules, items, false, {}, random).quick_slots == decltype(expected){});
}

TEST_CASE("a new character of the Steam release has rolled points, the skills of its class and the first quest") {
    auto rules = test_character_rules(true);
    rules.races[0].attributes = {15, 12, 13, 12, 14, 10};
    // Skills 1, 5, 9, 13 and 17 are for classes alone; class 1 has 1 and 8, class 4 has 4 and 11.
    using odl::data::SkillGroup;
    rules.skills[1].group = SkillGroup::Weapons;
    rules.skills[2].group = SkillGroup::Magic;
    rules.skills[3].group = SkillGroup::General;
    rules.skills[4].group = SkillGroup::Thief;
    rules.skills[5].group = SkillGroup::Weapons;
    for (std::size_t skill = 6; skill < rules.skills.size(); ++skill) {
        rules.skills[skill].group = skill == 11 ? SkillGroup::Thief : SkillGroup::General;
    }
    std::minstd_rand random;
    const odl::data::ItemTable no_items;
    const auto fighter = odl::rules::new_character(rules, no_items, true, {"Bran", 0, false, 1, 0}, random);
    CHECK(fighter.skills == std::map<std::uint8_t, std::int32_t>{{1, 1}, {2, 1}});
    CHECK(fighter.points == 0);
    CHECK(fighter.hit_points == 10 + 2 * 14 + 10);
    CHECK(fighter.mana == 12 - 2 + 7 + 30);
    CHECK(fighter.quests[82] == 1);
    CHECK(std::ranges::count(fighter.quests, 0) == 255);
    const auto rogue = odl::rules::new_character(rules, no_items, true, {"Nim", 0, false, 4, 0}, random);
    CHECK(rogue.skills == std::map<std::uint8_t, std::int32_t>{{2, 1}, {4, 1}, {11, 1}});
    CHECK(rogue.hit_points == 10 + 2 * 14 + 9);

    // The points that the player has put in are spent, and count for what is worked out of the attributes.
    odl::rules::Choice raised{"Bran"};
    raised.points = 5;
    raised.put_in[odl::data::Vitality] = 3;
    const auto hardy = odl::rules::new_character(rules, no_items, true, raised, random);
    CHECK(hardy.attribute_points == 5);
    CHECK(hardy.attributes[odl::data::Vitality] == fighter.attributes[odl::data::Vitality] + 3);
    CHECK(hardy.hit_points == fighter.hit_points + 2 * 3);

    // Two rolls of 3 to 6, and rarely a third.
    int thrice = 0;
    for (int i = 0; i < 2000; ++i) {
        const int points = odl::rules::new_character(rules, no_items, true, {}, random).attribute_points;
        CHECK(points >= 6);
        CHECK(points <= 18);
        thrice += points > 12;
    }
    CHECK(thrice > 20);
    CHECK(thrice < 120);
}

TEST_CASE("a player character has the body type of its race and sex") {
    using odl::data::player_body_type;
    CHECK(player_body_type(0, false) == 30);
    CHECK(player_body_type(0, true) == 32);
    CHECK(player_body_type(1, false) == 65);
    CHECK(player_body_type(1, true) == 66);
    CHECK(player_body_type(2, true) == 49);
    CHECK(player_body_type(3, false) == 64);
    CHECK(player_body_type(4, false) == 33);
    CHECK(player_body_type(5, false) == 76);
    CHECK(player_body_type(6, true) == 75);
    CHECK(player_body_type(7, true) == 66);
}

namespace {

using odl::data::ItemRecord;
using odl::formats::TreasureRecord;
using Numbers = std::vector<std::uint16_t>;

// One of each kind that the rules of treasure tell apart, each worth ten times its number.
enum : std::uint16_t {
    sword = 1,
    amulet,
    key,
    potion,
    arrows,
    knife,
    tail,
    altar,
    relic,
    letter,
    spear,
    items_of_treasure = spear,
};

odl::data::ItemTable treasure_items() {
    odl::data::ItemTable items;
    items.items.resize(items_of_treasure);
    const auto item = [&](std::uint16_t number) -> ItemRecord& { return items.items[number - 1U]; };
    for (std::uint16_t number = 1; number <= items_of_treasure; ++number) {
        item(number).value = number * 10U;
        item(number).category = ItemRecord::Weapon;
    }
    item(amulet).category = ItemRecord::Jewellery;
    item(key).category = ItemRecord::Key;
    item(key).flags = ItemRecord::QuestItem;
    item(potion).category = ItemRecord::Potion;
    item(potion).use_effect = ItemRecord::RestoreHealth;
    item(arrows).category = ItemRecord::Ammunition;
    item(knife).kind = 1;
    item(tail).flags = ItemRecord::BoundToOwner;
    item(altar).flags = ItemRecord::NotPickable;
    item(relic).pickup_trigger = 0x8007;
    item(letter).pickup_text = 12;
    item(spear).flags = ItemRecord::EndlessShopStock;
    return items;
}

} // namespace

TEST_CASE("a treasure record yields what each of its entries rolls by its chance") {
    const auto items = treasure_items();
    const auto lists = treasure_lists_of({{amulet, amulet, potion, knife}});
    const auto records = treasures_of({{{TreasureRecord::Item, sword},
                                        {TreasureRecord::Empty, amulet},
                                        {TreasureRecord::Gold, key},
                                        {TreasureRecord::Item, amulet, 0},
                                        {TreasureRecord::Experience, 70},
                                        {TreasureRecord::Item, 900}},
                                       {{TreasureRecord::List, 1}},
                                       {{TreasureRecord::Item, sword, 25}},
                                       {{TreasureRecord::List, 9}}});
    const odl::rules::TreasureTables tables{records, lists, items};
    std::minstd_rand random;
    const auto first = odl::rules::rolled_treasure(1, tables, false, random);
    CHECK(first.items == Numbers{sword, key});
    CHECK(first.experience == 70);
    for (const std::size_t none : {0, 4, 5}) {
        CHECK(odl::rules::rolled_treasure(none, tables, false, random).items.empty());
    }

    // One of the two pairs of the list, then any item from the pair's first to its second.
    std::map<std::uint16_t, int> drawn;
    std::map<std::uint16_t, int> lucky_draws;
    std::size_t by_chance = 0;
    constexpr int rolls = 6000;
    for (int i = 0; i < rolls; ++i) {
        ++drawn[odl::rules::rolled_treasure(2, tables, false, random).items.at(0)];
        ++lucky_draws[odl::rules::rolled_treasure(2, tables, true, random).items.at(0)];
        by_chance += odl::rules::rolled_treasure(3, tables, false, random).items.size();
    }
    CHECK(drawn.size() == 4);
    CHECK(drawn[amulet] == doctest::Approx(rolls / 2.0).epsilon(0.1));
    CHECK(drawn[knife] == doctest::Approx(rolls / 6.0).epsilon(0.15));
    CHECK(static_cast<double>(by_chance) == doctest::Approx(rolls / 4.0).epsilon(0.1));
    // The amulet, which is worth the least, is kept unless a second roll has another: 1/2 x (1 - 1/3 x 1/2).
    CHECK(lucky_draws[amulet] == doctest::Approx(rolls * 5.0 / 12.0).epsilon(0.1));

    odl::data::Character character;
    CHECK(!odl::rules::has_treasure_luck(character));
    character.heraldries = 0x10;
    CHECK(odl::rules::has_treasure_luck(character));
}

TEST_CASE("a prop that breaks has one of three treasures, and often a better one in the last segments") {
    std::minstd_rand random;
    const auto shares = [&](std::size_t kind, std::size_t segment) {
        std::map<std::size_t, double> found;
        for (int i = 0; i < 10000; ++i) {
            found[odl::rules::broken_prop_treasure(kind, segment, random)] += 0.0001;
        }
        return found;
    };
    auto usual = shares(1, 7);
    CHECK(usual[282] == doctest::Approx(0.6).epsilon(0.05));
    CHECK(usual[283] == doctest::Approx(0.3).epsilon(0.05));
    CHECK(usual[284] == doctest::Approx(0.1).epsilon(0.15));
    CHECK(shares(33, 7)[282] == doctest::Approx(0.55).epsilon(0.05));
    auto late = shares(1, 45);
    CHECK(late[282] == doctest::Approx(0.2).epsilon(0.1));
    CHECK(late[285] == doctest::Approx(0.2 / 3.0).epsilon(0.2));
    CHECK(shares(1, 49).size() == 3);
}

TEST_CASE("the dead leave what they had: about them in the Collector's Edition, and most on the body in the Steam "
          "Edition") {
    const auto items = treasure_items();
    const auto lists = treasure_lists_of({});
    const auto records = treasures_of({{{TreasureRecord::Item, potion}, {TreasureRecord::Item, altar}}});
    const odl::rules::TreasureTables tables{records, lists, items};
    std::minstd_rand random;
    const Numbers worn{sword, amulet, key, arrows, knife, tail, relic, letter};
    const Numbers attached{sword, arrows, knife, tail, relic, letter};
    const odl::rules::LootSource had{1, 20, worn, attached};

    const auto collectors = odl::rules::roll_loot(had, tables, false, random);
    CHECK(collectors.dropped == Numbers{sword, arrows, knife, relic, letter, potion, altar});
    CHECK(collectors.on_corpse.empty());
    CHECK(odl::rules::loot_left_on_corpse(had, items, false) == Numbers{key});

    const auto steam = odl::rules::roll_loot(had, tables, true, random);
    CHECK(steam.on_corpse == Numbers{key, sword, potion});
    CHECK(steam.dropped == Numbers{relic, letter});
    CHECK(odl::rules::loot_left_on_corpse(had, items, true).empty());

    SUBCASE("some body types hold nothing") {
        const auto one_loot = odl::rules::roll_loot({1, 85, worn, attached}, tables, true, random);
        CHECK(one_loot.on_corpse.empty());
        CHECK(one_loot.dropped == Numbers{key, sword, relic, letter});
        CHECK(one_loot.unidentified == Numbers{potion});
    }
    SUBCASE("what a shop never runs out of is left one time in three") {
        int left = 0;
        const Numbers one{spear};
        for (int i = 0; i < 3000; ++i) {
            left += static_cast<int>(odl::rules::roll_loot({0, 20, one, one}, tables, true, random).on_corpse.size());
        }
        CHECK(left == doctest::Approx(1000.0).epsilon(0.1));
    }
    SUBCASE("a pack has room for ten with what is worn") {
        const Numbers nine(9, amulet);
        CHECK(odl::rules::roll_loot({1, 20, nine, {}}, tables, false, random).dropped == Numbers{potion});
        const Numbers eleven(11, amulet);
        CHECK(odl::rules::roll_loot({1, 20, eleven, {}}, tables, false, random).dropped.empty());
    }
    SUBCASE("what it carried besides falls as its treasure does, and took room in the pack") {
        const Numbers carried{sword};
        CHECK(odl::rules::roll_loot({1, 20, {}, {}, carried}, tables, false, random).dropped ==
              Numbers{potion, altar, sword});
        const auto steam_thief = odl::rules::roll_loot({1, 20, {}, {}, carried}, tables, true, random);
        CHECK(steam_thief.on_corpse == Numbers{potion, sword});
        CHECK(steam_thief.dropped.empty());
        const Numbers nine(9, amulet);
        CHECK(odl::rules::roll_loot({1, 20, nine, {}, carried}, tables, false, random).dropped == Numbers{sword});
    }
    SUBCASE("two body types without a treasure of their own have one all the same") {
        std::vector<TreasureEntries> many(210);
        for (std::size_t record = 168; record <= 175; ++record) {
            many[record - 1] = {{TreasureRecord::Item, amulet}};
        }
        for (std::size_t record = 202; record <= 210; ++record) {
            many[record - 1] = {{TreasureRecord::Item, sword}};
        }
        const auto theirs = treasures_of(many);
        const odl::rules::TreasureTables many_tables{theirs, lists, items};
        for (int i = 0; i < 50; ++i) {
            CHECK(odl::rules::roll_loot({0, 88, {}, {}}, many_tables, false, random).dropped == Numbers{amulet});
            CHECK(odl::rules::roll_loot({0, 90, {}, {}}, many_tables, false, random).dropped == Numbers{sword});
            CHECK(odl::rules::roll_loot({0, 91, {}, {}}, many_tables, false, random).dropped.empty());
        }
    }
}

TEST_CASE("what the dead leave lies there for a time by what it is, and a quest item for ever") {
    const auto items = treasure_items();
    CHECK(odl::rules::ground_lifetime(items.item(key)) == std::nullopt);
    CHECK(odl::rules::ground_lifetime(items.item(arrows)) == 0.0F);
    CHECK(odl::rules::ground_lifetime(items.item(knife)) == 5.0F);
    CHECK(odl::rules::ground_lifetime(items.item(potion)) == 120.0F);
    CHECK(odl::rules::ground_lifetime(items.item(sword)) == 60.0F);
}

TEST_CASE("a few items set a flag of a segment as they are picked up") {
    ItemRecord item;
    CHECK(!odl::rules::pickup_flag(item, 0, 0));
    item.pickup_trigger = 7;
    CHECK(!odl::rules::pickup_flag(item, 0, 0));
    item.pickup_trigger = 0x8007;
    CHECK(odl::rules::pickup_flag(item, 3, 0) == odl::rules::PickupFlag{0, 37});
    // This pickup trigger counts only for an item that the game has placed.
    item.pickup_trigger = 0x8003;
    CHECK(odl::rules::pickup_flag(item, 45, 100139) == odl::rules::PickupFlag{45, 130});
    CHECK(!odl::rules::pickup_flag(item, 45, 100140));
    CHECK(!odl::rules::pickup_flag(item, 44, 100139));
}

TEST_CASE("the death of a few monsters settles quests, some of them others in the Steam version") {
    const auto quests_of = [](std::uint16_t monster, bool steam) {
        const auto quests = odl::rules::kill_quests_of(monster, steam).quests;
        return std::vector<int>(quests.begin(), quests.end());
    };
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        CHECK(quests_of(1, steam).empty());
        CHECK(!odl::rules::kill_quests_of(1, steam).flag);
        CHECK(quests_of(647, steam) == std::vector{24});
        CHECK(odl::rules::kill_quests_of(647, steam).flag == 70);
        CHECK(quests_of(807, steam) == std::vector{81});
        CHECK(!odl::rules::kill_quests_of(807, steam).flag);
    }
    CHECK(quests_of(673, false) == std::vector{63});
    CHECK(quests_of(673, true) == std::vector{63, 86, 87});
}

TEST_CASE("a few creatures are kept from attacks, and two of them are weak to one item") {
    using odl::rules::attack_exception;
    using Exception = odl::rules::AttackException;
    using enum Exception::Outcome;
    const Exception usual{};
    CHECK(attack_exception({.script = 45, .monster = 658, .item = 214, .is_by_player = true}) == usual);
    // Monster 659 is kept from players alone.
    CHECK(attack_exception({.monster = 659, .is_by_player = true}).outcome == Ignored);
    CHECK(attack_exception({.monster = 659, .is_by_player = true, .is_missile = true}).outcome == Ignored);
    CHECK(attack_exception({.monster = 659}) == usual);
    for (const bool is_by_player : {false, true}) {
        for (const bool is_missile : {false, true}) {
            CAPTURE(is_by_player);
            CAPTURE(is_missile);
            const auto on = [&](std::int32_t script, std::size_t item = 0) {
                return attack_exception(
                    {.script = script, .item = item, .is_by_player = is_by_player, .is_missile = is_missile});
            };
            CHECK(on(15).outcome == Ignored);
            CHECK(on(43).outcome == (is_missile ? Ignored : is_by_player ? Noticed : Usual));
            CHECK(on(52, 214).outcome == (is_missile ? Ignored : Noticed));
            CHECK(on(44, 215).outcome == (is_missile ? Ignored : Noticed));
            CHECK(on(44, 214) == (is_missile ? Exception{.outcome = Ignored}
                                             : Exception{.is_empowered = true, .hurts_protected = true}));
            CHECK(on(46, 214) == usual);
            CHECK(on(46, 215) == (is_missile ? usual : Exception{.is_empowered = true, .flag = 125}));
        }
    }
}

TEST_CASE("the one item that a creature is weak to strikes better and does twice the damage") {
    using Outcome = odl::rules::AttackResult::Outcome;
    odl::rules::Fighter player;
    player.is_player = true;
    const odl::rules::Fighter creature;
    const odl::rules::Weapon club{{0, 0, 100}, 0, 1};
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const odl::rules::CombatRules combat_rules(steam);
        auto empowered = player;
        auto doubled = club;
        combat_rules.empower(empowered, doubled);
        // Each version reads its own.
        CHECK((steam ? empowered.skill - player.skill : empowered.strike - player.strike) == 10);
        int hits = 0;
        for (unsigned seed = 1; seed <= 200; ++seed) {
            std::minstd_rand random(seed);
            std::minstd_rand same_random(seed);
            const auto plain = combat_rules.resolve_attack(player, club, creature, random);
            const auto twice = combat_rules.resolve_attack(player, doubled, creature, same_random);
            REQUIRE(twice.outcome == plain.outcome);
            if (plain.outcome == Outcome::Hit) {
                ++hits;
                CHECK(twice.force == 2 * plain.force);
            }
        }
        CHECK(hits > 0);
    }
}

TEST_CASE("monster 611 takes from a half of a strike or a missile up to all of it, in the Collector's Edition alone") {
    using Outcome = odl::rules::AttackResult::Outcome;
    odl::rules::Fighter player;
    player.is_player = true;
    player.strike = 20;
    odl::rules::Fighter other;
    other.kind = 610;
    odl::rules::Fighter shaduroth;
    shaduroth.kind = 611;
    const odl::rules::Weapon club{{0, 0, 100}, 0, 1};
    for (const bool steam : {false, true}) {
        for (const bool missile : {false, true}) {
            CAPTURE(steam);
            CAPTURE(missile);
            const odl::rules::CombatRules combat_rules(steam);
            const auto resolve = [&](const odl::rules::Fighter& target, unsigned seed) {
                std::minstd_rand random(seed);
                return missile ? combat_rules.resolve_missile(player, club, target, 0.0F, random)
                               : combat_rules.resolve_attack(player, club, target, random);
            };
            int least = 100;
            int most = 0;
            for (unsigned seed = 1; seed <= 300; ++seed) {
                const auto whole = resolve(other, seed);
                const auto taken = resolve(shaduroth, seed);
                REQUIRE(taken.outcome == whole.outcome);
                if (steam) {
                    CHECK(taken.damage == whole.damage);
                } else if (whole.outcome == Outcome::Hit) {
                    CHECK(whole.damage == 100);
                    least = std::min(least, taken.damage);
                    most = std::max(most, taken.damage);
                }
            }
            if (!steam) {
                CHECK(least >= 50);
                CHECK(least < 55);
                CHECK(most > 95);
                CHECK(most < 100);
            }
        }
    }
}

TEST_CASE("a player gets a whole stack or a whole purse, and with Alchemy more of a reagent where the release has it") {
    std::minstd_rand random;
    odl::data::Character character;
    ItemRecord item;
    item.category = ItemRecord::Weapon;
    item.quantity = 20;
    CHECK(odl::rules::amount_picked_up(item, character, false, random) == 1);
    item.flags = ItemRecord::Stackable;
    CHECK(odl::rules::amount_picked_up(item, character, false, random) == 20);
    item.quantity = 0;
    CHECK(odl::rules::amount_picked_up(item, character, false, random) == 1);
    // What a crystal can hold is no amount.
    item.category = ItemRecord::Crystal;
    item.quantity = 100;
    CHECK(odl::rules::amount_picked_up(item, character, false, random) == 1);

    const auto min_and_max = [&](bool steam) {
        std::pair<int, int> found{1 << 30, 0};
        for (int i = 0; i < 3000; ++i) {
            const int amount = odl::rules::amount_picked_up(item, character, steam, random);
            found = {std::min(found.first, amount), std::max(found.second, amount)};
        }
        return found;
    };
    item.category = ItemRecord::Gold;
    item.value = 10;
    item.quantity = 20;
    CHECK(min_and_max(false) == std::pair(10, 19));
    character.heraldries = 0x10;
    CHECK(min_and_max(false) == std::pair(10, 22));
    item.value = item.quantity = 0;
    CHECK(min_and_max(false) == std::pair(1, 1));

    item.category = ItemRecord::Reagent;
    item.quantity = 1;
    item.value = 5;
    CHECK(min_and_max(false) == std::pair(1, 1));
    character.skills[37] = 4;
    CHECK(min_and_max(false).first == 1);
    CHECK(min_and_max(false).second > 2);
    CHECK(min_and_max(true) == std::pair(1, 1));
}

TEST_CASE("an item that somebody finds is made the better the higher the level of what held it") {
    using odl::data::ItemMake;
    using odl::data::ItemRecord;
    std::minstd_rand random(1);
    ItemRecord item;
    item.category = ItemRecord::Weapon;
    CHECK(!odl::rules::rolled_make(item, 5, 1.0F, random));
    item.quality = ItemRecord::rolled_quality;
    const auto rolled = [&](int level, float difficulty = 1.0F) {
        std::map<int, int> qualities;
        for (int i = 0; i < 10000; ++i) {
            const auto make = odl::rules::rolled_make(item, level, difficulty, random);
            REQUIRE(make);
            ++qualities[make->quality];
        }
        return qualities;
    };
    auto low = rolled(1);
    CHECK(about(low[1], 9500));
    CHECK(about(low[2], 500));
    CHECK(low.size() == 2);
    auto next = rolled(2);
    CHECK(about(next[2], 900));
    CHECK(about(next[3], 100));
    // 10% keep grade 10 and get quality 3 or better. The others drop to a grade g of 7, 8 or 9, and 2g - 5 in 100
    // still get quality 3 or better.
    auto high = rolled(99);
    CHECK(about(high[1], 7110));
    CHECK(about(high[2], 790));
    CHECK(about(high[3], 1932));
    CHECK(about(high[4], 155));
    CHECK(high[5] > 0);
    // The chance of better than quality 3 is 5% and 3% times the difficulty, without its fraction.
    const auto better_than_3 = [&](float difficulty) {
        int better = 0;
        int all = 0;
        for (int i = 0; i < 10; ++i) {
            auto qualities = rolled(99, difficulty);
            better += qualities[4] + qualities[5];
            all += qualities[3] + qualities[4] + qualities[5];
        }
        return static_cast<double>(better) / all;
    };
    CHECK(better_than_3(0.65F) == doctest::Approx(0.06).epsilon(0.15));
    CHECK(better_than_3(3.0F) == doctest::Approx(0.14).epsilon(0.1));

    item.min_rolled_quality = 2;
    CHECK(rolled(1).contains(1) == false);
    item.min_rolled_quality = 0;

    const auto is_attribute = [](const ItemMake::Bonus& bonus) { return bonus.kind >= 1 && bonus.kind <= 5; };
    const auto is_of_gear = [](const ItemMake::Bonus& bonus) {
        return bonus.kind >= 8 && bonus.kind <= 14 && bonus.kind != 12;
    };
    const auto is_resistance = [](const ItemMake::Bonus& bonus) { return bonus.kind >= 15 && bonus.kind <= 20; };
    for (const auto category : {ItemRecord::Weapon, ItemRecord::Armour}) {
        CAPTURE(category);
        item.category = category;
        const bool weapon = category == ItemRecord::Weapon;
        std::set<std::vector<int>> mixes;
        for (int i = 0; i < 20000; ++i) {
            const int level = 1 + i % 10;
            const auto make = *odl::rules::rolled_make(item, level, 1.0F, random);
            const auto& bonuses = make.bonuses;
            if (make.quality == 1) {
                CHECK(make == ItemMake{});
                continue;
            }
            CHECK(make.grade >= 1);
            CHECK(make.grade <= level);
            const int times = std::max(make.quality - 2, 1);
            REQUIRE(!bonuses.empty());
            CHECK(bonuses[0].kind == (weapon ? 12 : 7));
            CHECK(bonuses[0].amount == (weapon              ? (make.grade + 1) * times
                                        : make.quality == 2 ? 3 * make.grade
                                                            : 5 * make.grade * times));
            CHECK((bonuses.size() == 1) == (make.quality == 2));
            std::vector<int> mix(3);
            std::set<int> kinds;
            for (const auto& bonus : bonuses) {
                kinds.insert(bonus.kind);
                mix[0] += is_attribute(bonus) ? 1 : 0;
                mix[1] += is_of_gear(bonus) ? 1 : 0;
                mix[2] += is_resistance(bonus) ? 1 : 0;
                CHECK((&bonus == bonuses.data() || bonus.amount == make.grade * times));
            }
            CHECK(kinds.size() == bonuses.size());
            CHECK(mix[0] + mix[1] + mix[2] + 1 == static_cast<int>(bonuses.size()));
            if (make.quality > 2) {
                mixes.insert(mix);
                CHECK((make.grade > 3 || mix == std::vector{1, 0, 0}));
                CHECK((make.grade != 4 || mix == std::vector{1, 1, 0}));
            }
        }
        auto all = std::set<std::vector<int>>{{1, 0, 0}, {1, 1, 0}, {2, 1, 0}};
        if (!weapon) {
            all.insert({2, 0, 1});
        }
        CHECK(mixes == all);
    }

    std::set<int> levels;
    for (int i = 0; i < 100; ++i) {
        levels.insert(odl::rules::loot_level(24, random));
        CHECK(odl::rules::loot_level(1, random) == 1);
    }
    CHECK(levels == std::set{3, 4, 5});
}

TEST_CASE("the kit of a player is made as its records say, and the grade of an item counts in a fight") {
    using odl::data::ItemMake;
    odl::data::ItemRecord item;
    CHECK(!odl::rules::kit_item_make(item));
    item.quality = odl::data::ItemRecord::rolled_quality;
    CHECK(odl::rules::kit_item_make(item) == ItemMake{0, 1, {}});
    item.min_rolled_quality = 2;
    CHECK(odl::rules::kit_item_make(item) == ItemMake{2, 1, {}});
    item.min_rolled_quality = 3;
    CHECK(odl::rules::kit_item_make(item) == ItemMake{3, 2, {}});

    CHECK(odl::rules::grade_of(item, std::nullopt) == 3);
    CHECK(odl::rules::grade_of(item, ItemMake{1, 0, {}}) == 1);
    CHECK(odl::rules::CombatRules(true).weapon(item, ItemMake{4, 7, {}}).quality == 7);
    CHECK(odl::rules::CombatRules(false).weapon(item, ItemMake{4, 7, {}}).quality == 1);
}

TEST_CASE("what is left of an item takes its share of the rating") {
    odl::data::ItemRecord item;
    CHECK(odl::rules::percent_left(item, 0) == 100.0F);
    item.durability = 40;
    CHECK(odl::rules::percent_left(item, std::nullopt) == 100.0F);
    CHECK(odl::rules::percent_left(item, 10) == 25.0F);
    CHECK(odl::rules::percent_left(item, 90) == 100.0F);
    CHECK(odl::rules::percent_left(item, -3) == 0.0F);
    item.flags = odl::data::ItemRecord::NeverWears;
    CHECK(odl::rules::percent_left(item, 10) == 100.0F);

    CHECK(odl::rules::worn_rating(8, 100.0F) == 8);
    CHECK(odl::rules::worn_rating(8, 50.0F) == 5);
    CHECK(odl::rules::worn_rating(8, 1.0F) == 1);
    CHECK(odl::rules::worn_rating(8, 0.0F) == 0);
    CHECK(odl::rules::worn_rating(0, 100.0F) == 0);
}

TEST_CASE("a shield wears from the hits on it that are harder than it is, and breaks in the Collector's Edition") {
    using odl::rules::AttackResult;
    using odl::rules::CombatRules;
    odl::data::ItemRecord shield;
    shield.category = odl::data::ItemRecord::Shield;
    shield.armour = 4;
    shield.durability = 100;
    std::minstd_rand random(1);
    struct Left {
        std::int32_t min = 1000;
        std::int32_t max = 0;
        int untouched = 0;
        int broken = 0;
    };
    const auto after = [&](bool steam, int damage, std::int32_t condition, std::optional<int> skill = std::nullopt) {
        Left left;
        for (int i = 0; i < 10000; ++i) {
            const auto now = CombatRules(steam).condition_after({AttackResult::Outcome::Blocked, 0, damage, damage},
                                                                {shield, condition, skill}, random);
            left.min = std::min(left.min, now);
            left.max = std::max(left.max, now);
            left.untouched += now == condition ? 1 : 0;
            left.broken += now == 0 ? 1 : 0;
        }
        return left;
    };
    // Collector's Edition: damage up to the rating does not wear the shield. Otherwise a rating of 4 takes 0 to 10
    // off the damage, and the shield loses a random number of points below the remaining damage, or below 2.
    CHECK(after(false, 4, 100).untouched == 10000);
    CHECK(about(after(false, 5, 100).untouched, 4767));
    const auto hard = after(false, 20, 100);
    CHECK(hard.min == 100 - 19);
    CHECK(hard.max == 100);
    CHECK(hard.broken == 0);
    // With 20 of 100 points left, a shield that loses points breaks unless a roll below 100 is under 70 minus the
    // loss.
    const auto weak = after(false, 5, 20);
    CHECK(weak.untouched > 4500);
    CHECK(about(weak.broken, (10000 - weak.untouched) * 31 / 100));
    CHECK(after(false, 200, 20).broken > 9000);

    // Steam release: the shield stays at 0 points instead of breaking, and wears less with a higher Shield skill.
    const auto worn = after(true, 200, 20);
    CHECK(worn.broken > 8000);
    CHECK(worn.min == 0);
    CHECK(after(true, 1, 100).untouched == 10000);
    CHECK(after(true, 20, 100, 0).untouched < after(true, 20, 100, 60).untouched);
    CHECK(after(true, 20, 100).max == 100);

    CHECK(CombatRules(true).condition_after({AttackResult::Outcome::Hit, 9, 9}, {shield, 50}, random) == 50);
    shield.flags = odl::data::ItemRecord::NeverWears;
    CHECK(after(false, 200, 20).untouched == 10000);
    CHECK(odl::rules::has_shield_wear(30));
    CHECK(!odl::rules::has_shield_wear(63));
}

TEST_CASE("a critical hit of a player in the Steam release does twice the damage") {
    using odl::rules::CombatRules;
    odl::rules::Fighter player;
    player.is_player = true;
    player.dexterity = 700;
    odl::rules::Fighter creature;
    creature.dexterity = 700;
    const odl::rules::Weapon club{{0, 0, 100}, 0, 1};
    int critical = 0;
    std::minstd_rand random(1);
    for (int i = 0; i < 1000; ++i) {
        const auto result = CombatRules(true).resolve_attack(player, club, creature, random);
        critical += result.critical ? 1 : 0;
        CHECK(result.critical == (result.force > 150));
        CHECK(!CombatRules(false).resolve_attack(player, club, creature, random).critical);
        CHECK(!CombatRules(true).resolve_attack(creature, club, player, random).critical);
    }
    // 103% of the attacks that hit, which 95% at the least do.
    CHECK(critical > 900);
}

TEST_CASE("the Steam release says that a shield blocked only for a counter and for what came through as nothing") {
    using Outcome = odl::rules::AttackResult::Outcome;
    const odl::rules::CombatRules combat_rules(true);
    std::minstd_rand random(1);
    odl::rules::Fighter attacker;
    attacker.dexterity = 1000;
    odl::rules::Fighter guard;
    guard.guards = true;
    guard.shield = 2;
    const auto said = [&](std::uint32_t damage, auto expected) {
        int blocked = 0;
        int says = 0;
        for (int i = 0; i < 10000; ++i) {
            const auto result = combat_rules.resolve_attack(attacker, {{0, 0, damage}, 0, 1}, guard, random);
            blocked += result.outcome == Outcome::Blocked ? 1 : 0;
            says += result.says_block ? 1 : 0;
            CHECK((!result.says_block || result.outcome == Outcome::Blocked));
            CHECK((!result.countered || result.says_block));
        }
        CHECK(blocked > 0);
        CHECK(about(says, expected(blocked)));
    };
    attacker.is_player = true;
    said(100, [](int blocked) { return blocked / 2; });
    attacker.is_player = false;
    guard.is_player = true;
    said(100, [](int) { return 0; });
    guard.shield_left = 50.0F;
    said(100, [](int) { return 0; });
    attacker.weakened = true;
    said(1, [](int blocked) { return blocked * 16 / 100; });
}

TEST_CASE("a worn shield of the Steam release lets a share of some attacks through, and is less armour") {
    using Outcome = odl::rules::AttackResult::Outcome;
    const odl::rules::CombatRules combat_rules(true);
    odl::rules::Fighter creature;
    creature.dexterity = 1000;
    creature.level = 1;
    odl::rules::Fighter player;
    player.is_player = true;
    player.shield = 2;
    player.guards = true;
    const odl::rules::Weapon club{{0, 0, 1000}, 0, 1};
    CHECK(tally(combat_rules, creature, club, player).of(Outcome::Hit) == 0);
    // At half condition the shield blocks 60% of the attacks completely, and then 60% of the others. The rest lose 30
    // to 59% of their damage.
    player.shield_left = 50.0F;
    const auto half = tally(combat_rules, creature, club, player);
    const int met = half.of(Outcome::Hit) + half.of(Outcome::Blocked);
    CHECK(about(half.of(Outcome::Hit), met * 16 / 100));
    CHECK(half.min >= 400);
    CHECK(half.max <= 1750 * 7 / 10);
    // At condition 0 it still blocks 10% of the attacks completely, and takes no damage off the others.
    player.shield_left = 0.0F;
    const auto none = tally(combat_rules, creature, club, player);
    CHECK(about(none.of(Outcome::Hit), (none.of(Outcome::Hit) + none.of(Outcome::Blocked)) * 9 / 10));
    CHECK(none.min == static_cast<int>((1000 - 1) * 1.25) - 1);
    std::minstd_rand random(1);
    for (int i = 0; i < 100; ++i) {
        const auto result = combat_rules.resolve_attack(creature, club, player, random);
        CHECK(result.has_hit_shield() == (result.outcome == Outcome::Hit || result.outcome == Outcome::Blocked));
        CHECK(result.has_sparks() == result.has_hit_shield());
    }
}

TEST_CASE("the shield of a player wears on its arm, and is gone once it breaks") {
    using odl::data::Character;
    using odl::data::ItemRecord;
    odl::data::ItemTable items;
    items.items.resize(2);
    for (auto& item : items.items) {
        item.category = ItemRecord::Shield;
        item.armour = 3;
        item.durability = 30;
    }
    items.items[0].category = ItemRecord::Armour;
    const odl::rules::AttackResult result{odl::rules::AttackResult::Outcome::Blocked, 0, 40, 40};
    const std::vector<Character::Carried> one_carried{{2, 1, false}, {1, 1, true}, {2, 1, true}};
    std::minstd_rand random(1);
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const odl::rules::CombatRules combat_rules(steam);
        Character character;
        character.carried = one_carried;
        combat_rules.wear_shield(character, items, {odl::rules::AttackResult::Outcome::Hit, 40, 40}, random);
        CHECK(character.carried == one_carried);
        int attacks = 0;
        while (character.carried.size() == 3 && character.carried[2].condition != 0 && attacks < 1000) {
            combat_rules.wear_shield(character, items, result, random);
            ++attacks;
        }
        CHECK(attacks > 1);
        CHECK(attacks < 1000);
        CHECK(character.carried[0] == one_carried[0]);
        CHECK(character.carried[1] == one_carried[1]);
        CHECK(character.wears(2) == steam);
        CHECK(combat_rules.player_fighter(character, items).shield == (steam ? 3 : 0));
        CHECK(combat_rules.player_fighter(character, items).armour == 3);
        CHECK(combat_rules.player_fighter(character, items).shield_left == (steam ? 0.0F : 100.0F));
    }
}

TEST_CASE("a hit that reaches the armour of a player wears one piece of it") {
    using odl::data::Character;
    using odl::data::ItemRecord;
    using odl::rules::AttackResult;
    using odl::rules::CombatRules;
    odl::data::ItemTable items;
    // Torso, legs, helmet and a belt, then robes, which never wear.
    constexpr std::array<std::uint16_t, 5> kinds{0, 1, 5, 2, 2};
    for (const auto kind : kinds) {
        ItemRecord item;
        item.category = ItemRecord::Armour;
        item.kind = kind;
        item.armour = 2;
        item.durability = 10000;
        items.items.push_back(item);
    }
    items.items[3].category = ItemRecord::Jewellery;
    std::minstd_rand random(1);
    const auto worn_by = [&](const CombatRules& combat_rules, const AttackResult& result, int level) {
        std::array<int, kinds.size()> times{};
        for (int i = 0; i < 10000; ++i) {
            Character character;
            character.level = level;
            for (std::int32_t item = 1; item <= std::int32_t{kinds.size()}; ++item) {
                character.carried.push_back({item, 1, true});
            }
            combat_rules.wear_armour(character, items, result, random);
            for (std::size_t place = 0; place < kinds.size(); ++place) {
                times[place] += character.carried[place].condition ? 1 : 0;
            }
        }
        return times;
    };
    // Of 1000 points of damage nearly every hit wears something: half the hits in the Collector's Edition, and every
    // hit in the Steam release from level 5 on. A roll for shoulders that are not worn goes to the helmet, and one for
    // gloves or boots to the belt.
    const AttackResult hard{AttackResult::Outcome::Hit, 1000, 1000, 0, 1000};
    const auto collectors = worn_by(CombatRules(false), hard, 1);
    const auto steam = worn_by(CombatRules(true), hard, 5);
    constexpr std::array<int, kinds.size()> shares{3500, 1500, 3000, 2000, 0};
    for (std::size_t place = 0; place < kinds.size(); ++place) {
        CAPTURE(place);
        CHECK(about(collectors[place], shares[place] / 2));
        CHECK(about(steam[place], shares[place]));
    }
    CHECK(worn_by(CombatRules(true), hard, 4) == std::array<int, kinds.size()>{});
    // Armour that absorbs the hit wears too. An attack that a shield blocks never reaches it.
    CHECK(about(worn_by(CombatRules(false), {AttackResult::Outcome::Absorbed, 0, 1000, 0, 1000}, 1)[0], 1750));
    CHECK(worn_by(CombatRules(false), {AttackResult::Outcome::Blocked, 0, 1000, 1000}, 1) ==
          std::array<int, kinds.size()>{});

    // A worn piece breaks in the Collector's Edition. In the Steam release it stays and gives no armour.
    items.items.front().durability = 40;
    for (const bool release : {false, true}) {
        CAPTURE(release);
        const CombatRules combat_rules(release);
        Character character;
        character.level = 5;
        character.carried = {{1, 1, false}, {1, 1, true}};
        for (int attacks = 0; attacks < 1000; ++attacks) {
            combat_rules.wear_armour(character, items, {AttackResult::Outcome::Hit, 20, 20, 0, 20}, random);
        }
        CHECK(character.carried.front() == Character::Carried{1, 1, false});
        CHECK(character.wears(1) == release);
        CHECK(combat_rules.player_fighter(character, items).armour == 0);
    }

    // The weapon of the attacker wears by the rating of the piece that was hit.
    items.items[3].durability = 0;
    Character character;
    character.level = 5;
    character.carried = {{4, 1, true}};
    CHECK(CombatRules(true).wear_armour(character, items, hard, random) == 2);
    character.level = 4;
    CHECK(CombatRules(true).wear_armour(character, items, hard, random) == 0);
}

TEST_CASE("the weapon of a player wears in the Steam release, and does less damage") {
    using odl::data::Character;
    using odl::data::ItemRecord;
    using odl::rules::AttackResult;
    using odl::rules::CombatRules;
    odl::data::ItemTable items;
    ItemRecord sword;
    sword.category = ItemRecord::Weapon;
    sword.durability = 100;
    sword.damage = {0, 0, 40};
    items.items = {sword};
    std::minstd_rand random(1);
    odl::rules::Fighter target;
    target.armour = 40;
    target.shield = 6;
    const auto max_lost = [&](const CombatRules& combat_rules, const AttackResult& result, int level) {
        std::int32_t min_condition = 100;
        for (int i = 0; i < 10000; ++i) {
            Character character;
            character.level = level;
            character.carried = {{1, 1, true}};
            combat_rules.wear_weapon(character, items, result, target, random);
            min_condition = std::min(min_condition, character.carried.front().condition.value_or(100));
        }
        return 100 - min_condition;
    };
    // It loses less than half the armour of the target or than the rating of its shield, and at most half the damage.
    const AttackResult hit{AttackResult::Outcome::Hit, 60, 60, 0, 60};
    CHECK(max_lost(CombatRules(true), hit, 5) == 19);
    CHECK(max_lost(CombatRules(true), {AttackResult::Outcome::Hit, 9, 9, 0, 9}, 5) == 4);
    CHECK(max_lost(CombatRules(true), {AttackResult::Outcome::Blocked, 0, 60, 60}, 5) == 5);
    CHECK(max_lost(CombatRules(true), {AttackResult::Outcome::Hit, 1, 1, 0, 1}, 5) == 0);
    CHECK(max_lost(CombatRules(true), {AttackResult::Outcome::Missed}, 5) == 0);
    CHECK(max_lost(CombatRules(true), hit, 4) == 0);
    CHECK(max_lost(CombatRules(false), hit, 5) == 0);

    const CombatRules combat_rules(true);
    // A hit of the weapon in the second hand wears that one.
    Character two_class_character;
    two_class_character.level = 5;
    two_class_character.carried = {{1, 1, true}, {1, 1, true}};
    for (int i = 0; i < 100; ++i) {
        combat_rules.wear_weapon(two_class_character, items, hit, target, random, true);
    }
    CHECK(!two_class_character.carried.front().condition);
    CHECK(two_class_character.carried.back().condition.value_or(100) < 100);

    odl::rules::Fighter attacker;
    attacker.is_player = true;
    attacker.dexterity = 1000;
    const odl::rules::Fighter bare;
    const auto undamaged = tally(combat_rules, attacker, combat_rules.weapon(sword), bare);
    const auto half = tally(combat_rules, attacker, combat_rules.weapon(sword, std::nullopt, 50), bare);
    const auto broken = tally(combat_rules, attacker, combat_rules.weapon(sword, std::nullopt, 0), bare);
    CHECK(undamaged.max == 2 * (40 - 1));
    CHECK(half.max == 2 * (21 - 1));
    CHECK(broken.max == 0);
}

TEST_CASE("a missile is rolled as an attack with the dice of the item that flies, and worse from past its range") {
    using Outcome = odl::rules::AttackResult::Outcome;
    using odl::rules::CombatRules;
    using odl::rules::Fighter;
    ItemRecord arrow;
    arrow.category = ItemRecord::Ammunition;
    arrow.damage = {0, 0, 10};
    const auto shots = [&](const CombatRules& combat_rules, const Fighter& archer, const Fighter& target,
                           float beyond) {
        std::minstd_rand random(1);
        Tally all;
        for (int i = 0; i < 10000; ++i) {
            const auto result =
                combat_rules.resolve_missile(archer, combat_rules.weapon(arrow), target, beyond, random);
            ++all.outcomes[result.outcome];
            if (result.damage > 0) {
                all.min = std::min(all.min, result.damage);
                all.max = std::max(all.max, result.damage);
            }
        }
        return all;
    };

    SUBCASE("in the Collector's Edition without the archer's damage bonus, and a creature avoids fewer of them") {
        const CombatRules combat_rules(false);
        Fighter archer;
        archer.strike = 10;
        archer.damage_bonus_percent = 300;
        Fighter target;
        target.parry = 10;
        target.armour = 10;
        const auto near = shots(combat_rules, archer, target, 0.0F);
        CHECK(near.min == 10);
        CHECK(near.max == 10);
        CHECK(near.of(Outcome::Parried) > 0);
        // Nothing is lost within 3,072 past the range, and two points of the strike value for each 3,072 after.
        CHECK(shots(combat_rules, archer, target, 3071.0F).outcomes == near.outcomes);
        CHECK(shots(combat_rules, archer, target, -5000.0F).outcomes == near.outcomes);
        archer.strike = 4;
        const auto weaker = shots(combat_rules, archer, target, 0.0F);
        archer.strike = 10;
        CHECK(shots(combat_rules, archer, target, 3.0F * 3072.0F).outcomes == weaker.outcomes);
        CHECK(weaker.of(Outcome::Hit) < near.of(Outcome::Hit));

        auto player = target;
        player.is_player = true;
        player.parry = 0;
        player.armour = 0;
        CHECK(about(shots(combat_rules, archer, player, 0.0F).of(Outcome::Hit), near.of(Outcome::Hit)));
    }
    SUBCASE("in the Steam release with a tenth more damage for each level, of the player if that is lower") {
        const CombatRules combat_rules(true);
        Fighter archer;
        archer.level = 5;
        archer.dexterity = 1000;
        archer.strength = 500;
        const Fighter bare;
        CHECK(shots(combat_rules, archer, bare, 0.0F).max == 15);
        Fighter player;
        player.is_player = true;
        player.level = 2;
        const auto on_player = shots(combat_rules, archer, player, 0.0F);
        CHECK(on_player.max >= 12);
        CHECK(on_player.max < 15 * 2);
        // A raised shield that is whole stops all of it.
        player.guards = true;
        player.shield = 5;
        const auto guarded = shots(combat_rules, archer, player, 0.0F);
        CHECK(guarded.max == 0);
        CHECK(guarded.of(Outcome::Blocked) > 9000);
    }
}

TEST_CASE("a creature waits longer after a shot than after a melee attack, and each body type shoots in its own time") {
    using odl::rules::Shot;
    using odl::rules::shot_of;
    odl::formats::MonsterRecord kind;
    kind.delay = 1000;
    CHECK(odl::rules::CombatRules(false).shot_delay(kind, 1.0F) == doctest::Approx(2.166F));
    CHECK(odl::rules::CombatRules(true).shot_delay(kind, 1.25F) == doctest::Approx(1.966F));
    kind.flags = odl::formats::MonsterRecord::Unscaled;
    CHECK(odl::rules::CombatRules(true).shot_delay(kind, 1.25F) == doctest::Approx(2.166F));

    CHECK(shot_of(20, false) == Shot{.action = 61, .appears = 0.5F, .leaves = 0.933F});
    CHECK(shot_of(14, false) == Shot{.action = 61, .appears = 0.3F, .leaves = 0.6F});
    CHECK(shot_of(57, false) == Shot{.action = 61, .appears = 0.3F, .leaves = 1.0F});
    CHECK(shot_of(20, true) ==
          Shot{.action = 60, .ready = true, .appears = 0.01F, .leaves = 0.6F, .reappear_delay = 1.0F,
               .is_drawn_silently = 0.1F});
    CHECK(shot_of(77, true).leaves == 0.43F);
    // The ballista loads its next spear late, and stands still meanwhile.
    CHECK(shot_of(61, true) == Shot{.action = 60, .ready = true, .appears = 0.01F, .leaves = 1.73F,
                                    .reappear_delay = 2.75F, .busy = 3.0F, .is_drawn_silently = 0.06F});
    // This body type takes its weapon out for each throw.
    CHECK(shot_of(79, true) == Shot{.action = 60, .appears = 0.43F, .leaves = 1.36F, .is_drawn_silently = 0.06F});
}

TEST_CASE("a player shoots and throws in its own time, and waits 700 and 600 ms longer than its gear has it wait") {
    using odl::rules::Shot;
    CHECK(odl::rules::player_shot(false) == Shot{.action = 61, .appears = 0.3F, .leaves = 0.6F});
    CHECK(odl::rules::player_shot(true) ==
          Shot{.action = 60, .ready = true, .appears = 0.01F, .leaves = 0.43F, .reappear_delay = 1.0F,
               .is_drawn_silently = 0.05F});

    odl::data::ItemTable items;
    auto& bow = items.items.emplace_back();
    bow.category = odl::data::ItemRecord::Weapon;
    bow.kind = 2;
    bow.attack_delay = 150;
    odl::data::Character character;
    character.attributes[Attribute::Agility] = 20;
    for (const bool steam : {false, true}) {
        const odl::rules::CombatRules combat_rules(steam);
        const float bare = combat_rules.attack_delay(character, items);
        CHECK(combat_rules.shot_delay(character, items, false) == doctest::Approx(bare + 0.7F));
        CHECK(combat_rules.shot_delay(character, items, true) == doctest::Approx(bare + 0.6F));
        character.carried = {{1, 1, true}};
        character.ranged_in_hand = true;
        CHECK(combat_rules.shot_delay(character, items, false) == doctest::Approx(bare + 0.85F));
        character.carried.clear();
    }
    // A delay below 0 counts as none.
    bow.attack_delay = -5000;
    character.carried = {{1, 1, true}};
    CHECK(odl::rules::CombatRules(false).shot_delay(character, items, false) == doctest::Approx(0.7F));
}
