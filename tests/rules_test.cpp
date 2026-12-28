#include <doctest/doctest.h>

#include "character_rules_data.h"

#include "engine/rules/collectors_rules.h"
#include "engine/rules/making.h"
#include "engine/rules/steam_rules.h"

#include <array>
#include <cstdint>
#include <map>
#include <random>
#include <stdexcept>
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
    CHECK(bonus_points_for_reaching(2) == 2500);
    CHECK(bonus_points_for_reaching(5) == 10000);
}

TEST_CASE("collectors rules: what attributes and skills cost") {
    using namespace odl::rules::collectors;
    auto rules = test_character_rules();
    rules.races[2].affinities = {3, 0, -1, 0, 0, 0};
    rules.woman_affinities = {-1, 0, 0, 0, 0, 0};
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
    CHECK(most_hit_points(14) == 48);
    CHECK(parry(13, 12) == 1);
    CHECK(parry(9, 9) == 0);
    CHECK(parry(30, 30) == 10);
    CHECK(blow_interval_ms(5) == 724);
    CHECK(blow_interval_ms(12) == 724);
    CHECK(blow_interval_ms(40) == 455);
    CHECK(blow_interval_ms(99) == 200);

    CHECK(chance_to_hit(20, 20) == 50);
    CHECK(chance_to_hit(0, 40) == 30);
    CHECK(chance_to_hit(0, 200) == 5);
    CHECK(chance_to_hit(40, 20) == 68);
    CHECK(chance_to_hit(120, 40) == 95);
    // Past 100 the second part of the formula takes away.
    CHECK(chance_to_hit(200, 40) == 82);
    CHECK(chance_to_hit(300, 0) == 5);
}

TEST_CASE("collectors rules: a spell grows with the skill over its level and shrinks below it") {
    using namespace odl::rules::collectors;
    CHECK(grown(60, 30, 0, 1.0F) == doctest::Approx(60));
    CHECK(grown(60, 30, 5, 1.0F) == doctest::Approx(75));
    CHECK(grown(60, 30, 5, 1.2F) == doctest::Approx(90));
    CHECK(grown(60, 30, -5, 1.0F) == doctest::Approx(30));
    CHECK(grown(60, 30, -20, 2.0F) == doctest::Approx(12));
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
    CHECK(most_hit_points({fighter}, 1, 14) == 48);
    CHECK(most_hit_points({mage}, 1, 14) == 46);
    CHECK(most_hit_points({mage, fighter}, 1, 14) == 47);
    CHECK(most_hit_points({mage, rogue}, 1, 14) == 47);
    CHECK(most_hit_points({rogue, fighter}, 1, 14) == 48);
    CHECK(most_hit_points({adept, knight}, 1, 14) == 47);
    // Levels 6 to 10 add half of the vitality each, level 11 all of it.
    CHECK(most_hit_points({fighter}, 11, 15) == 10 + 30 + 110 + 5 * 7 + 2 * 7);
    CHECK(most_hit_points({fighter}, 1000, 500) == 0xFFFF);

    CHECK(most_mana({mage}, 1, 12) == 74);
    CHECK(most_mana({fighter}, 1, 12) == 47);
    CHECK(most_mana({mage, adept}, 1, 12) == 111);
    CHECK(most_mana({fighter, mage}, 1, 12) == 79);
    CHECK(most_mana({mage, rogue}, 1, 12) == 79);
    CHECK(most_mana({fighter, rogue}, 1, 12) == 57);
    CHECK(most_mana({mage}, 6, 13) == 26 - 2 + 72 + 40 + 6);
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

TEST_CASE("a new member of the Collector's Edition has its race's attributes and 10,000 points to spend") {
    auto rules = test_character_rules();
    rules.races[4].attributes = {20, 8, 9, 9, 20, 10};
    std::minstd_rand random;
    const auto urgoth = odl::rules::new_character(rules, false, {"Grak", 4, false, 2, 3}, random);
    CHECK(urgoth.name == "Grak");
    CHECK(urgoth.race == 4);
    CHECK(!urgoth.woman);
    CHECK(urgoth.classes == std::array<std::int8_t, 5>{2, 0, 0, 0, 0});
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
    CHECK(urgoth.carried.empty());
    CHECK(urgoth.quests == decltype(urgoth.quests){});
    CHECK(urgoth.acquaintances.empty());

    // A woman is weaker and less hardy, cleverer and nimbler.
    const auto woman = odl::rules::new_character(rules, false, {"Mara", 4, true}, random);
    CHECK(woman.woman);
    CHECK(woman.attributes == std::array<std::int16_t, 6>{18, 10, 9, 10, 19, 10});
    CHECK(woman.hit_points == 58);
    CHECK(woman.classes[0] == 1);
    CHECK(woman.heraldries == 1);

    CHECK_THROWS_AS(odl::rules::new_character(rules, false, {"", 8}, random), std::out_of_range);
}

TEST_CASE("a new member of the Steam release has rolled points, the skills of its class and the first quest") {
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
    const auto fighter = odl::rules::new_character(rules, true, {"Bran", 0, false, 1, 0}, random);
    CHECK(fighter.skills == std::map<std::uint8_t, std::int32_t>{{1, 1}, {2, 1}});
    CHECK(fighter.points == 0);
    CHECK(fighter.hit_points == 10 + 2 * 14 + 10);
    CHECK(fighter.mana == 12 - 2 + 7 + 30);
    CHECK(fighter.quests[82] == 1);
    CHECK(std::ranges::count(fighter.quests, 0) == 255);
    const auto rogue = odl::rules::new_character(rules, true, {"Nim", 0, false, 4, 0}, random);
    CHECK(rogue.skills == std::map<std::uint8_t, std::int32_t>{{2, 1}, {4, 1}, {11, 1}});
    CHECK(rogue.hit_points == 10 + 2 * 14 + 9);

    // Twice 3 to 6, and seldom a third time.
    int thrice = 0;
    for (int i = 0; i < 2000; ++i) {
        const int points = odl::rules::new_character(rules, true, {}, random).attribute_points;
        CHECK(points >= 6);
        CHECK(points <= 18);
        thrice += points > 12;
    }
    CHECK(thrice > 20);
    CHECK(thrice < 120);
}

TEST_CASE("a member of the party has the body of its race and sex") {
    using odl::data::party_body;
    CHECK(party_body(0, false) == 30);
    CHECK(party_body(0, true) == 32);
    CHECK(party_body(1, false) == 65);
    CHECK(party_body(1, true) == 66);
    CHECK(party_body(2, true) == 49);
    CHECK(party_body(3, false) == 64);
    CHECK(party_body(4, false) == 33);
    CHECK(party_body(5, false) == 76);
    CHECK(party_body(6, true) == 75);
    CHECK(party_body(7, true) == 66);
}
