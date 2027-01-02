#include <doctest/doctest.h>

#include "engine/rules/spell_description.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using odl::data::Character;
using odl::data::ItemRecord;
using odl::data::SpellSchool;
using odl::rules::DescriptionLine;
using odl::rules::ItemDescriptions;
using odl::rules::SpellDescriptions;
using Kind = DescriptionLine::Kind;
using On = SpellDescriptions::On;

namespace {

constexpr std::uint8_t arcane_skill = 18;
constexpr std::uint8_t nether_skill = 20;
constexpr std::int32_t page = 1;
constexpr std::int32_t mixture = 2;
constexpr std::int32_t herb = 3;
constexpr std::int32_t lamp = 4;
constexpr std::uint16_t missile = 2;
constexpr std::uint16_t summons = 6;

// Invented words, with the places for numbers that the strings of the game have.
const ItemDescriptions::Names strings{
    {2600, "bolt %d-%d %s in %.1f"},
    {2601, "cold %d-%d %s for %.1f"},
    {2616, "haste %.1f for %d"},
    {2624, "cure %d-%d"},
    {2648, "sparks %d %s in %.1f"},
    {2652, "%d-%d mice for %.1f"},
    {2655, "%d cat for %.1f"},
    {2677, "run %d-%d %s in %.1f for %.1f"},
    {2681, "edge %d%c and %d%c for %d"},
    {2683, "hero %d%c %d%c %d%c %d%c %d%c %d%c for %d"},
    {2693, "edges in %.1f: %d%c and %d%c for %d"},
    {2950, "spark"},
    {2954, "frost"},
    {2962, "storm"},
    {2964, "sign"},
    {5239, "Pool"},
    {5240, "At Once"},
    {5241, "Takes"},
    {5242, "s"},
    {5243, "m"},
    {5244, "Rests"},
    {5252, "Missing"},
    {5274, "Still Rests"},
    {5275, "Wear It First"},
    {9203, "HERB"},
};
const ItemDescriptions::Names item_names{{1, "bolt page"}, {2, "mouse brew"}, {3, "herb"}, {4, "lamp"}};

const odl::data::ItemTable items{{},
                                 {{.category = ItemRecord::ArcaneSpell,
                                   .use_effect = ItemRecord::AttackSpell,
                                   .use_parameter = missile,
                                   .use_time_ms = 1000,
                                   .cooldown_ms = 2500,
                                   .mana_cost = 4,
                                   .quality = 3},
                                  {.category = ItemRecord::NetherSpell,
                                   .use_effect = ItemRecord::AttackSpell,
                                   .use_parameter = summons,
                                   .use_time_ms = 1500,
                                   .cooldown_ms = 120'000},
                                  {.category = ItemRecord::Reagent, .kind = 3},
                                  {.category = ItemRecord::Jewellery,
                                   .invoke = ItemRecord::by_charges,
                                   .use_effect = ItemRecord::AttackSpell,
                                   .use_parameter = missile,
                                   .use_time_ms = 500,
                                   .mana_cost = 4}}};

odl::data::SpellTable table() {
    odl::data::SpellTable spells;
    for (std::uint16_t number = 1; number < 146; ++number) {
        spells.spells.push_back({.number = number, .school = SpellSchool::Arcane, .level = 1});
    }
    spells.spells[summons - 1].school = SpellSchool::Nether;
    spells.reagents = {{summons, mixture, {{3, 100}}}};
    return spells;
}
const odl::data::SpellTable spells = table();

const ItemDescriptions item_descriptions(true, items, spells, strings, item_names);
const SpellDescriptions descriptions(items, spells, strings, item_descriptions);

Character player(std::uint8_t skill, std::int32_t level_of_skill, std::uint64_t heraldries = 0) {
    Character character;
    character.hit_points = 10;
    character.skills[skill] = level_of_skill;
    character.heraldries = heraldries;
    return character;
}

std::string sentence(const Character& character, std::uint16_t spell) {
    return descriptions.sentence(character, *spells.find(spell));
}

} // namespace

TEST_CASE("the text of a spell has the numbers of its cast by the player") {
    const auto novice = player(arcane_skill, 1);
    const auto adept = player(arcane_skill, 6);
    CHECK(sentence(novice, missile) == "bolt 8-14 spark in 4.0");
    CHECK(sentence(adept, missile) == "bolt 15-21 spark in 4.0");
    // A strike grows by its roll, not by the highest.
    CHECK(sentence(novice, 39) == "cold 7-12 frost for 5.0");
    CHECK(sentence(adept, 39) == "cold 11-18 frost for 6.0");
    CHECK(sentence(novice, 36) == "sparks 58 storm in 2.4");
    CHECK(sentence(novice, 4) == "cure 26-34");
    constexpr std::uint64_t healer = std::uint64_t{1} << 16U;
    CHECK(sentence(player(arcane_skill, 1, healer), 4) == "cure 31-41");
    CHECK(sentence(novice, 50) == "1 cat for 3.0");
    CHECK(sentence(novice, 143) == "haste 0.5 for 10");
    CHECK(sentence(novice, 142) == "run 3-6 sign in 5.0 for 2.0");
    CHECK(sentence(novice, 107) == "edge 10% and 25% for 30");
    CHECK(sentence(novice, 117) == "edges in 20.0: 10% and 25% for 30");
    CHECK(sentence(novice, 116) == "hero 35% 25% 5% 5% 5% 30% for 30");
    CHECK(sentence(novice, 8).empty());
}

TEST_CASE("a spell is described by its name, its cost, its times and what it does") {
    const auto mage = player(arcane_skill, 1);
    std::vector<DescriptionLine> lines{{"bolt page", Kind::NameOfQuality3}, {"Pool 3"}, {"Takes 1 s"},
                                       {"Rests 2.50 s"}, {}, {"bolt 8-14 spark in 4.0", Kind::Sentence}};
    CHECK(descriptions.lines(mage, {.item = page}, On::SpellBook) == lines);
    CHECK(descriptions.lines(mage, {.item = page, .cooldown = 1.2F}, On::SpellBook) == lines);
    lines[3].text = "Still Rests 2 s";
    CHECK(descriptions.lines(mage, {.item = page, .cooldown = 1.2F}, On::ActionBar) == lines);

    auto summoner = player(nether_skill, 6);
    lines = {{"mouse brew"}, {"HERB Missing", Kind::Warning}, {"Takes 1.50 s"}, {"Rests 2 m"}, {},
             {"2-4 mice for 3.5", Kind::Sentence}};
    lines.front().kind = Kind::Name;
    CHECK(descriptions.lines(summoner, {.item = mixture}, On::SpellBook) == lines);
    summoner.carried = {{.item = herb, .amount = 7}};
    lines[1] = {"HERB (7)"};
    CHECK(descriptions.lines(summoner, {.item = mixture}, On::SpellBook) == lines);

    // An item of the pack takes no mana.
    lines = {{"lamp", Kind::Name}, {"Wear It First", Kind::Warning}, {"At Once"}, {},
             {"bolt 8-14 spark in 4.0", Kind::Sentence}};
    CHECK(descriptions.lines(mage, {.item = lamp}, On::ActionBar) == lines);
    CHECK(descriptions.lines(mage, {.item = herb}, On::ActionBar).empty());
}
