#include <doctest/doctest.h>

#include "engine/rules/item_description.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using odl::data::Character;
using odl::data::ItemMake;
using odl::data::ItemRecord;
using odl::data::SpellSchool;
using odl::rules::DescriptionLine;
using odl::rules::ItemDescriptions;
using Kind = DescriptionLine::Kind;
using Lines = std::vector<DescriptionLine>;
using Texts = std::vector<std::string>;

namespace {

// Invented words, with the places for numbers that the strings of the game have.
ItemDescriptions::Names strings(bool steam_version) {
    ItemDescriptions::Names names{
        {5017, "USES"},
        {5018, "PAGE"},
        {5019, "GEM"},
        {5020, "BREW"},
        {5021, "COUNT"},
        {5022, "HERB"},
        {5023, "SIGN"},
        {5024, "PEBBLE"},
        {5025, "POOL: %d%c%d"},
        {5026, "HURTS: %d to %d"},
        {5028, "FAR: %s"},
        {5029, "CRAFT: %s"},
        {5030, "GOOD AT"},
        {5031, "GUARD: %s%d"},
        {5032, "COVER: %s%d"},
        {5033, "GIRDLE: %s%d"},
        {5034, "+GUARD: %s%d"},
        {5035, "RARE THING"},
        {5036, "RANK: %d"},
        {5037, "RARE TOOL"},
        {5038, "LEFT: %d"},
        {5039, "A NOTE"},
        {5040, "+AIM: %s%d"},
        {5041, "+HURT: %s%d%c"},
        {5042, "+DODGE: %s%d"},
        {5043, steam_version ? "+HURRY: %s%d%c" : "+QUICK: %s%d"},
        {5044, "+CHARM: %s%d"},
        {5045, "BRAWN: %d"},
        {5046, "BURDEN: %d"},
        {5047, "WEAR: %d%c%d (%d%c)"},
        {5048, "WORTH: %d"},
        {5152, "+HEAL"},
        {5159, "RANK %d %s"},
        {5163, "HURTS: ?"},
        {5164, "FAR: ?"},
        {5165, "RANK ? %s"},
        {5166, "GUARD: ?"},
        {5167, "COVER: ?"},
        {5173, "USE"},
        {5174, "A SECRET"},
        {5175, "END VENOM"},
        {5176, "OF"},
        {5177, "WEAR: ?%c? (%d%c)"},
        {5239, "Pool"},
        {5246, "Pages Unknown"},
        {5247, "Gems Unknown"},
        {5248, "Brews Unknown"},
        {5249, "Signs Unknown"},
        {5250, "(Click: Learn)"},
        {5251, "From Rank %d"},
        {5252, "Missing"},
        {5253, "+EDGE: %s%d"},
        {5254, "+FORCE: %s%d"},
        {5275, "Wear It First"},
        {5288, "(Click: Read)"},
    };
    const auto list = [&](std::uint32_t first, std::uint32_t count, const std::string& word) {
        for (std::uint32_t i = 0; i < count; ++i) {
            names[first + i] = word + std::to_string(i);
        }
    };
    list(1100, 6, "TRAIT");
    list(1200, 60, "WORD");
    list(1600, 16, "BEAST");
    list(1800, 50, "CRAFT");
    list(4650, 5, "STRIKE");
    list(4700, 5, "SHOTS");
    list(4750, 10, "HIT");
    list(4800, 5, "ARM");
    list(4850, 5, "MAIL");
    list(4900, 5, "JEWEL");
    list(4950, 30, "SORT");
    list(9000, 99, "SPELL");
    list(9200, 9, "HERB");
    list(9250, 9, "PEBBLE");
    list(9900, 6, "PRO");
    return names;
}

constexpr std::int32_t described = 1;
constexpr std::int32_t other = 2;
// A spell of each school, all of level 4, which the Steam version teaches from level 6.
constexpr std::uint16_t arcane = 10;
constexpr std::uint16_t celestial = 11;
constexpr std::uint16_t nether = 12;
constexpr std::uint16_t rune = 13;

struct Scene {
    bool steam_version;
    // The item with the number `described`.
    ItemRecord item;
    // The one with the number `other`.
    ItemRecord second{};
    Character::Carried carried{described};
    bool identified = true;
    Character character{};

    Scene unidentified() const {
        auto changed = *this;
        changed.identified = false;
        return changed;
    }
    Scene carrying(Character::Carried stack) const {
        auto changed = *this;
        changed.carried = std::move(stack);
        return changed;
    }

    template <typename Use>
    auto with_descriptions(Use use) const {
        const odl::data::ItemTable items{{}, {item, second}};
        const odl::data::SpellTable spells{
            {},
            {{.number = arcane, .school = SpellSchool::Arcane, .level = 4, .learned_at_level = 6},
                       {.number = celestial, .school = SpellSchool::Celestial, .level = 4, .learned_at_level = 6},
                       {.number = nether, .school = SpellSchool::Nether, .level = 4, .learned_at_level = 6},
                       {.number = rune, .school = SpellSchool::Rune, .level = 4, .learned_at_level = 6}},
            {{nether, described, {{3, 100}, {5, 100}}}},
            {{rune, described, {{2, 20}, {4, 50}}}}};
        const auto words = strings(steam_version);
        const ItemDescriptions::Names item_names{{1, "lamp of dawn"}, {2, "plain lamp"}};
        return use(ItemDescriptions(steam_version, items, spells, words, item_names));
    }
    std::string name() const {
        return with_descriptions([&](const auto& descriptions) { return descriptions.name(carried, identified); });
    }
    Lines lines() const {
        return with_descriptions(
            [&](const auto& descriptions) { return descriptions.lines(character, carried, identified); });
    }
    // The lines under the name.
    Texts texts() const {
        Texts texts;
        for (const auto& line : lines()) {
            texts.push_back(line.text);
        }
        REQUIRE(!texts.empty());
        texts.erase(texts.begin());
        return texts;
    }
};

Kind kind_of(const Lines& lines, const std::string& text) {
    for (const auto& line : lines) {
        if (line.text == text) {
            return line.kind;
        }
    }
    FAIL("no line ", text);
    return Kind::Plain;
}

ItemRecord sword() {
    ItemRecord item{.category = ItemRecord::Weapon, .kind = 0, .skill = 2, .reach = 928};
    item.damage = {2, 6, 3};
    return item;
}

} // namespace

TEST_CASE("an item that is not identified has the name of its kind between question marks") {
    const auto name_of = [](bool steam_version, std::uint16_t category, std::uint16_t kind) {
        return Scene{steam_version, {.category = category, .kind = kind, .identify_level = 1}}.unidentified().name();
    };
    CHECK(name_of(false, ItemRecord::Weapon, 2) == "? ARM2 ?");
    CHECK(name_of(false, ItemRecord::Armour, 1) == "? MAIL1 ?");
    CHECK(name_of(false, ItemRecord::Jewellery, 3) == "? JEWEL3 ?");
    CHECK(name_of(false, ItemRecord::Shield, 1) == "? SORT5 ?");
    CHECK(name_of(true, ItemRecord::Weapon, 2) == "? ARM2");
    CHECK(name_of(true, ItemRecord::Key, 0) == "? SORT6");

    SUBCASE("an item with no level to identify it is known, but for the finds of the Steam version") {
        const ItemRecord find{.category = ItemRecord::Armour, .quality = ItemRecord::rolled_quality};
        CHECK(Scene{false, {.category = ItemRecord::Armour}}.unidentified().name() == "lamp of dawn");
        CHECK(Scene{false, find}.unidentified().name() == "lamp of dawn");
        CHECK(Scene{true, find}.unidentified().name() == "? MAIL0");
        CHECK(Scene{true, find}.name() == "lamp of dawn");
    }
}

TEST_CASE("the Steam version names a find by its quality, its grade and its bonuses") {
    const auto name_of = [](std::int16_t quality, std::int16_t grade, std::vector<ItemMake::Bonus> bonuses,
                            std::uint16_t category = ItemRecord::Weapon,
                            std::uint16_t record_quality = ItemRecord::rolled_quality) {
        Scene scene{true, {.category = category, .quality = record_quality}};
        scene.carried.make = ItemMake{quality, grade, std::move(bonuses)};
        return scene.name();
    };
    CHECK(name_of(1, 5, {{1, 2}}) == "lamp of dawn");
    CHECK(name_of(3, 0, {{1, 2}}) == "lamp of dawn");
    CHECK(name_of(4, 8, {{1, 2}}, ItemRecord::Weapon, 4) == "lamp of dawn");

    CHECK(name_of(2, 7, {{1, 2}}) == "WORD0 lamp of dawn +7");
    CHECK(name_of(2, 7, {}, ItemRecord::Ammunition) == "WORD0 lamp of dawn +7");
    CHECK(name_of(2, 7, {}, ItemRecord::Armour) == "WORD23 lamp of dawn +7");
    CHECK(name_of(2, 1, {}, ItemRecord::Shield) == "WORD17 lamp of dawn +1");
    CHECK(name_of(2, 3, {}, ItemRecord::Jewellery) == "WORD19 lamp of dawn +3");

    SUBCASE("the word before the name") {
        CHECK(name_of(3, 5, {}) == "lamp of dawn");
        CHECK(name_of(3, 6, {}) == "WORD2 lamp of dawn");
        CHECK(name_of(3, 10, {}) == "WORD5 lamp of dawn");
        CHECK(name_of(4, 2, {}) == "lamp of dawn");
        CHECK(name_of(4, 3, {}) == "WORD16 lamp of dawn");
        CHECK(name_of(4, 9, {}) == "WORD10 lamp of dawn");
        CHECK(name_of(5, 5, {}) == "lamp of dawn");
        CHECK(name_of(5, 7, {}) == "WORD13 lamp of dawn");
    }
    SUBCASE("the word after it") {
        CHECK(name_of(3, 1, {{4, 2}}) == "lamp of dawn WORD30");
        // Two attributes, in either order.
        CHECK(name_of(3, 1, {{1, 2}, {2, 2}}) == "lamp of dawn WORD41");
        CHECK(name_of(3, 1, {{3, 2}, {2, 2}}) == "lamp of dawn WORD45");
        CHECK(name_of(3, 1, {{4, 2}, {5, 2}, {1, 1}}) == "lamp of dawn WORD50");
        // There is no word for a pair that starts with the fifth, has the sixth, or is of one attribute.
        CHECK(name_of(3, 1, {{5, 2}, {4, 2}}) == "lamp of dawn");
        CHECK(name_of(3, 1, {{1, 2}, {6, 2}}) == "lamp of dawn");
        CHECK(name_of(3, 1, {{2, 2}, {2, 2}}) == "lamp of dawn");
        // Another bonus goes before one attribute, but for armour and damage. The last of them counts.
        CHECK(name_of(3, 1, {{9, 2}, {1, 2}}) == "lamp of dawn WORD35");
        CHECK(name_of(3, 1, {{12, 2}, {1, 2}}) == "lamp of dawn WORD27");
        CHECK(name_of(3, 1, {{7, 2}}) == "lamp of dawn WORD33");
        CHECK(name_of(3, 1, {{8, 2}, {13, 2}}) == "lamp of dawn WORD39");
        CHECK(name_of(3, 1, {{9, 2}, {1, 2}, {3, 2}}) == "lamp of dawn WORD42");
        // A resistance goes before all.
        CHECK(name_of(3, 1, {{15, 2}, {1, 2}, {20, 2}, {3, 2}, {9, 1}}) == "lamp of dawn WORD56");
        CHECK(name_of(5, 6, {{16, 2}}) == "WORD12 lamp of dawn WORD52");
    }
}

TEST_CASE("the kind of the first line of a description says the quality of the item in the Steam version") {
    const auto kind_of_name = [](bool steam_version, std::uint16_t quality, std::optional<ItemMake> make = {}) {
        Scene scene{steam_version, {.category = ItemRecord::Armour, .quality = quality}};
        scene.carried.make = std::move(make);
        return scene.lines().front().kind;
    };
    CHECK(kind_of_name(true, 0) == Kind::Name);
    CHECK(kind_of_name(true, 1) == Kind::NameOfQuality1);
    CHECK(kind_of_name(true, 2) == Kind::Name);
    CHECK(kind_of_name(true, 3) == Kind::NameOfQuality3);
    CHECK(kind_of_name(true, 4) == Kind::NameOfQuality4);
    CHECK(kind_of_name(true, 5) == Kind::NameOfQuality5);
    CHECK(kind_of_name(true, 6) == Kind::Name);
    CHECK(kind_of_name(true, 6, ItemMake{4, 0, {}}) == Kind::NameOfQuality4);
    CHECK(kind_of_name(false, 4) == Kind::Name);
}

TEST_CASE("the description of armour says the skill, the use and the rating") {
    ItemRecord mail{.category = ItemRecord::Armour, .identify_level = 1, .skill = 12, .invoke = 1, .armour = 8};
    SUBCASE("in the Collector's Edition") {
        CHECK(Scene{false, mail}.texts() == Texts{"CRAFT: CRAFT12", "USE: A SECRET", "GUARD: +8"});
        CHECK(Scene{false, mail}.unidentified().texts() == Texts{"CRAFT: CRAFT12", "GUARD: ?"});
        mail.armour = -2;
        mail.skill = 0;
        mail.invoke = 0;
        CHECK(Scene{false, mail}.texts() == Texts{"GUARD: -2"});
        mail.category = ItemRecord::Shield;
        CHECK(Scene{false, mail}.texts() == Texts{"COVER: -2"});
        CHECK(Scene{false, mail}.unidentified().texts() == Texts{"COVER: ?"});
        mail.category = ItemRecord::Jewellery;
        mail.kind = 2;
        CHECK(Scene{false, mail}.texts() == Texts{"GIRDLE: -2"});
        CHECK(Scene{false, mail}.unidentified().texts() == Texts{"GUARD: ?"});
    }
    SUBCASE("in the Steam version") {
        // Worn to half of its rating and one more.
        mail.durability = 40;
        mail.armour_bonus = 3;
        auto scene = Scene{true, mail}.carrying({.item = described, .condition = 20});
        scene.carried.make = ItemMake{.bonuses = {{7, 2}}};
        CHECK(scene.texts() == Texts{"CRAFT: CRAFT12", "USE: A SECRET", "WEAR: 20/40 (50%)", "GUARD: +10"});
        scene.identified = false;
        CHECK(scene.texts() == Texts{"CRAFT: CRAFT12", "WEAR: 20/40 (50%)", "GUARD: ?"});
        // The rating of a shield counts as armour too.
        scene.identified = true;
        scene.item.category = ItemRecord::Shield;
        CHECK(scene.texts() ==
              Texts{"CRAFT: CRAFT12", "USE: A SECRET", "WEAR: 20/40 (50%)", "GUARD: +10", "COVER: +5"});
        scene.identified = false;
        CHECK(scene.texts() == Texts{"CRAFT: CRAFT12", "WEAR: 20/40 (50%)", "COVER: ?"});
        // Bracers have a rating as belts do, and nothing to say of their wear.
        scene.identified = true;
        scene.item.category = ItemRecord::Jewellery;
        scene.item.kind = 4;
        CHECK(scene.texts() == Texts{"CRAFT: CRAFT12", "USE: A SECRET", "GUARD: +10"});
        scene.item.kind = 1;
        CHECK(scene.texts() == Texts{"USE: A SECRET", "GUARD: +5"});
    }
}

TEST_CASE("the Steam version marks the skill that the character lacks") {
    Scene scene{true, {.category = ItemRecord::Armour, .skill = 12}};
    CHECK(kind_of(scene.lines(), "CRAFT: CRAFT12") == Kind::Warning);
    scene.character.skills[12] = 1;
    CHECK(kind_of(scene.lines(), "CRAFT: CRAFT12") == Kind::Plain);
    CHECK(kind_of(Scene{false, scene.item}.lines(), "CRAFT: CRAFT12") == Kind::Plain);
}

TEST_CASE("the wear of an item is in points and in percent") {
    const auto wear = [](bool steam_version, std::int32_t left, bool identified = true) {
        auto scene = Scene{steam_version, {.category = ItemRecord::Armour, .durability = 200, .identify_level = 1}}
                         .carrying({.item = described, .condition = left});
        scene.identified = identified;
        for (const auto& line : scene.lines()) {
            if (line.text.starts_with("WEAR")) {
                return line;
            }
        }
        return DescriptionLine{};
    };
    CHECK(wear(false, 200) == DescriptionLine{"WEAR: 200/200 (0%)"});
    CHECK(wear(false, 50) == DescriptionLine{"WEAR: 50/200 (74%)"});
    CHECK(wear(false, 0) == DescriptionLine{"WEAR: 0/200 (99%)"});
    CHECK(wear(false, 50, false) == DescriptionLine{"WEAR: ?/? (74%)"});
    CHECK(wear(true, 200) == DescriptionLine{"WEAR: 200/200 (0%)"});
    CHECK(wear(true, 181) == DescriptionLine{"WEAR: 181/200 (9%)"});
    CHECK(wear(true, 180) == DescriptionLine{"WEAR: 180/200 (10%)", Kind::Detail});
    CHECK(wear(true, 151) == DescriptionLine{"WEAR: 151/200 (24%)", Kind::Detail});
    CHECK(wear(true, 150) == DescriptionLine{"WEAR: 150/200 (25%)", Kind::Warning});
    // The Steam version shows the points of an item that is not identified.
    CHECK(wear(true, 50, false) == DescriptionLine{"WEAR: 50/200 (75%)", Kind::Warning});

    // The charges of a page are not wear.
    CHECK(Scene{false, {.category = ItemRecord::ArcaneSpell, .durability = 9, .use_parameter = arcane}}.texts() ==
          Texts{"RANK 4 PAGE", "USES: 0"});
}

TEST_CASE("the description of a weapon to strike with says its damage and its reach") {
    auto item = sword();
    CHECK(Scene{false, item}.texts() == Texts{"CRAFT: CRAFT2", "HURTS: 5 to 15", "FAR: 3' 7\""});
    item.identify_level = 1;
    CHECK(Scene{false, item}.unidentified().texts() == Texts{"CRAFT: CRAFT2", "HURTS: ?", "FAR: ?"});

    item.level = 3;
    item.flags = ItemRecord::HasStrikeEffect;
    item.strike_effect = 85;
    item.hit_effects = {{{2, 30, 0}, {}, {7, 25, 4}, {}}};
    item.invoke = ItemRecord::by_charges;
    item.use_effect = ItemRecord::AttackSpell;
    item.use_parameter = arcane;
    item.effective_against = 0b1000'0000'0000'0101;
    CHECK(Scene{false, item}.texts() ==
          Texts{"CRAFT: CRAFT2", "RANK 3 CRAFT34", "STRIKE3", "HIT2 30%", "HIT7 OF4 25%", "USE: SPELL10",
                "HURTS: 5 to 15", "GOOD AT BEAST0 BEAST2 BEAST15", "FAR: 3' 7\""});
    CHECK(Scene{false, item}.unidentified().texts() ==
          Texts{"CRAFT: CRAFT2", "RANK ? CRAFT34", "HURTS: ?", "FAR: ?"});

    SUBCASE("in the Steam version with its wear before the effects, and the rolled bonus in the damage") {
        item.durability = 50;
        Scene scene{true, item};
        scene.carried.make = ItemMake{.bonuses = {{12, 4}}};
        CHECK(scene.texts() ==
              Texts{"CRAFT: CRAFT2", "RANK 3 CRAFT25", "WEAR: 50/50 (0%)", "STRIKE3", "HIT2 30%", "HIT7 OF4 25%",
                    "USE: SPELL10", "Wear It First", "HURTS: 9 to 19", "GOOD AT BEAST0 BEAST2 BEAST15", "FAR: 3' 7\""});
        CHECK(kind_of(scene.lines(), "USE: SPELL10") == Kind::Detail);
        CHECK(kind_of(scene.lines(), "Wear It First") == Kind::Detail);
    }
    SUBCASE("an effect without a word has no line") {
        item.strike_effect = 51;
        item.hit_effects = {};
        item.level = 0;
        CHECK(Scene{false, item}.texts().at(1) == "USE: SPELL10");
    }
}

TEST_CASE("the description of a bow shows what its missile does, and how far the bow shoots") {
    ItemRecord bow{.category = ItemRecord::Weapon, .kind = 2, .reach = 100, .range = 25600, .projectile_item = other};
    bow.damage = {1, 2, 0};
    bow.hit_effects[0] = {1, 10, 0};
    bow.effective_against = 1;
    ItemRecord arrow{.category = ItemRecord::Ammunition, .effective_against = 2};
    arrow.damage = {1, 8, 1};
    arrow.hit_effects[0] = {3, 40, 0};
    const Texts of_the_arrow{"HIT3 40%", "HURTS: 2 to 9", "GOOD AT BEAST1", "FAR: 100' 0\""};
    CHECK(Scene{false, bow, arrow}.texts() == of_the_arrow);
    CHECK(Scene{true, bow, arrow}.texts() == of_the_arrow);
    bow.projectile_item = 0;
    CHECK(Scene{false, bow, arrow}.texts() == Texts{"HIT1 10%", "HURTS: 1 to 2", "GOOD AT BEAST0", "FAR: 100' 0\""});
    // A weapon to throw is its own missile.
    bow.kind = 1;
    bow.projectile_item = other;
    CHECK(Scene{false, bow, arrow}.texts() == Texts{"HIT1 10%", "HURTS: 1 to 2", "GOOD AT BEAST0", "FAR: 100' 0\""});
}

TEST_CASE("the description of a magic weapon counts its charges, and has a damage only when it strikes too") {
    ItemRecord wand{.category = ItemRecord::Weapon, .kind = 3, .quantity = 30, .reach = 512, .range = 9999};
    wand.identify_level = 1;
    wand.charge_type = 2;
    wand.ammunition_kind = 4;
    wand.damage = {1, 4, 0};
    wand.effective_against = 1;
    const Character::Carried carried{.item = described, .spent = 12};
    CHECK(Scene{false, wand}.carrying(carried).texts() == Texts{"SHOTS2 18/30", "GOOD AT BEAST0"});
    CHECK(Scene{false, wand}.carrying(carried).unidentified().texts().empty());
    wand.flags = ItemRecord::MagicWeaponUsableInMelee;
    CHECK(Scene{true, wand}.carrying(carried).texts() ==
          Texts{"SHOTS2 18/30", "HURTS: 1 to 4", "GOOD AT BEAST0", "FAR: 2' 0\""});
    CHECK(Scene{false, wand}.carrying(carried).unidentified().texts() == Texts{"HURTS: ?", "FAR: ?"});
}

TEST_CASE("the description of ammunition, a key, a letter, a tool and a jewel") {
    ItemRecord arrow{.category = ItemRecord::Ammunition, .identify_level = 1};
    arrow.damage = {2, 4, 0};
    for (const bool steam_version : {false, true}) {
        CHECK(Scene{steam_version, arrow}.texts() == Texts{"HURTS: 2 to 8"});
        CHECK(Scene{steam_version, arrow}.unidentified().texts() == Texts{"HURTS: ?"});
        CHECK(Scene{steam_version, {.category = ItemRecord::Key}}.texts() == Texts{"RARE THING"});
        CHECK(Scene{steam_version, {.category = ItemRecord::Special, .identify_level = 1, .invoke = 1}}.unidentified()
                  .texts() == Texts{"RARE THING"});
        CHECK(Scene{steam_version, {.category = ItemRecord::Food}}.texts().empty());
    }
    ItemRecord cure{.category = ItemRecord::Special, .invoke = ItemRecord::by_charges, .use_effect = ItemRecord::Cure,
                    .use_parameter = 3};
    CHECK(Scene{true, cure}.texts() == Texts{"RARE THING", "USE: END VENOM"});
    cure.use_parameter = 4;
    CHECK(Scene{true, cure}.texts() == Texts{"RARE THING"});

    CHECK(Scene{false, {.category = ItemRecord::Letter, .invoke = 1}}.texts() == Texts{"A NOTE", "USE: A SECRET"});
    CHECK(Scene{true, {.category = ItemRecord::Letter}}.lines().at(1) ==
          DescriptionLine{"(Click: Read)", Kind::Hint});

    const auto tool = [](bool steam_version, std::uint16_t kind, std::int32_t amount) {
        return Scene{steam_version, {.category = ItemRecord::Tool, .kind = kind, .level = 5}}
            .carrying({described, amount})
            .texts();
    };
    CHECK(tool(false, 0, 3) == Texts{"RANK: 5", "LEFT: 3"});
    CHECK(tool(false, 1, 0) == Texts{"RARE TOOL"});
    CHECK(tool(true, 1, 3) == Texts{"RANK: 5", "LEFT: 3"});
    CHECK(tool(true, 2, 1) == Texts{"RARE TOOL", "LEFT: 1"});

    ItemRecord ring{.category = ItemRecord::Jewellery, .quantity = 5, .identify_level = 1, .invoke = 2,
                    .use_effect = ItemRecord::OtherSpell, .use_parameter = celestial, .armour_bonus = 4};
    CHECK(Scene{false, ring}.texts() == Texts{"USE: SPELL11", "+GUARD: +4", "USES: 5"});
    CHECK(Scene{false, ring}.unidentified().texts() == Texts{"GUARD: ?", "USES: 5"});
    CHECK(Scene{true, ring}.texts() == Texts{"USE: SPELL11", "Wear It First", "GUARD: +4"});
    ring.armour_bonus = 0;
    CHECK(Scene{false, ring}.unidentified().texts() == Texts{"USES: 5"});
    CHECK(Scene{true, ring}.unidentified().texts().empty());
}

TEST_CASE("the bonuses of an item have their sign, and those that are 0 have no line") {
    ItemRecord ring{.category = ItemRecord::Jewellery, .identify_level = 1, .strike_bonus = 2, .parry_bonus = -3,
                    .damage_bonus_percent = 15, .attack_delay = -40, .influence_bonus = 1, .critical_bonus = 6,
                    .power_bonus = -7, .resistances = {0, 90, 0, 0, 0, 5}, .regeneration_seconds = 2.5F};
    CHECK(Scene{false, ring}.unidentified().texts().empty());
    CHECK(Scene{false, ring}.texts() == Texts{"+HEAL:  2.50", "PRO1: 90%", "PRO5: 5%", "+AIM: +2", "+HURT: +15%",
                                              "+DODGE: -3", "+QUICK: +40", "+CHARM: +1"});
    Scene scene{true, ring};
    CHECK(scene.texts() == Texts{"+FORCE: -7", "+AIM: +2", "+HURT: +15%", "+EDGE: +6", "+DODGE: -3", "+HURRY: -40%",
                                 "+CHARM: +1", "+HEAL:  2.50", "PRO1         : 90%", "PRO5         : 5%"});

    SUBCASE("a find of the Steam version adds what it rolled, but for a resistance that its record lacks") {
        scene.carried.make = ItemMake{.bonuses = {{2, 3}, {2, 4}, {6, -1}, {10, 1}, {16, 20}}};
        CHECK(scene.texts() ==
              Texts{"TRAIT1       : +7", "TRAIT5       : -1", "+FORCE: -7", "+AIM: +2", "+HURT: +15%", "+EDGE: +7",
                    "+DODGE: -3", "+HURRY: -40%", "+CHARM: +1", "+HEAL:  2.50", "PRO1         : 100%",
                    "PRO5         : 5%"});
        scene.carried.make = ItemMake{.bonuses = {{8, 3}, {9, -2}, {11, 5}, {13, 7}, {14, 9}}};
        CHECK(scene.texts() == Texts{"+HURT: +15%", "+EDGE: +6", "+HURRY: -35%", "+CHARM: +10", "+HEAL:  2.50",
                                     "PRO1         : 90%", "PRO5         : 5%"});
        scene.carried.make = ItemMake{.bonuses = {{15, 20}}};
        CHECK(scene.texts().size() == 10);
    }
}

TEST_CASE("the Collector's Edition says what an item asks for and what it costs a character without it") {
    auto item = sword();
    item.required_strength = 14;
    item.required_skill_level = 5;
    Scene scene{false, item};
    scene.character.attributes.fill(10);
    scene.character.skills[2] = 3;
    const auto lines = scene.texts();
    REQUIRE(lines.size() == 5);
    CHECK(lines[3] == "BRAWN: 14");
    CHECK(lines[4] == "BURDEN: -6");
    scene.character.attributes.fill(14);
    scene.character.skills[2] = 5;
    CHECK(scene.texts().back() == "BRAWN: 14");
    scene.steam_version = true;
    CHECK(scene.texts().back() == "FAR: 3' 7\"");
}

TEST_CASE("the Collector's Edition counts the charges of spells, and what they are made of") {
    const auto texts_of = [](const ItemRecord& item, const Character::Carried& carried) {
        return Scene{false, item}.carrying(carried).texts();
    };
    ItemRecord item{.category = ItemRecord::ArcaneSpell, .quantity = 10, .use_effect = ItemRecord::AttackSpell,
                    .use_parameter = arcane};
    CHECK(texts_of(item, {.item = described, .amount = 2, .spent = 3}) == Texts{"RANK 4 PAGE", "USES: 17/20"});
    // Whether it is identified or not.
    item.identify_level = 3;
    CHECK(Scene{false, item}.unidentified().texts() == Texts{"RANK 4 PAGE", "USES: 10/10"});
    item.use_parameter = 99;
    CHECK(texts_of(item, {described}) == Texts{"PAGE", "USES: 10/10"});

    item = {.category = ItemRecord::Crystal, .quantity = 400, .charges_per_use = 100, .use_parameter = celestial};
    CHECK(texts_of(item, {.item = described, .spent = 150}) == Texts{"RANK 4 GEM", "USES: 2/4", "POOL: 250/400"});
    item = {.category = ItemRecord::Rune, .kind = 2, .quantity = 60};
    CHECK(texts_of(item, {.item = described, .spent = 5}) == Texts{"PEBBLE", "POOL: 55/60"});
    item = {.category = ItemRecord::NetherSpell, .use_parameter = nether};
    CHECK(texts_of(item, {described, 7}) == Texts{"RANK 4 BREW", "USES: 7", "HERB3", "HERB5"});
    CHECK(texts_of({.category = ItemRecord::Reagent}, {described, 7}) == Texts{"HERB", "COUNT: 7"});
    CHECK(texts_of({.category = ItemRecord::Potion}, {described, 7}) == Texts{"USES: 7"});
    CHECK(texts_of({.category = ItemRecord::Scroll}, {described, 1}) == Texts{"USES: 1"});

    SUBCASE("a rune spell has the casts that the stones of the character pay for") {
        const Scene scene{false,
                          {.category = ItemRecord::RuneSpell, .use_parameter = rune},
                          {.category = ItemRecord::Rune, .kind = 2, .quantity = 50}};
        CHECK(scene.texts() == Texts{"RANK 4 SIGN", "USES: 0", "PEBBLE2 : 20", "PEBBLE4 : 50"});
        const auto of_two_kinds = [&](std::int32_t amount) {
            const odl::data::ItemTable items{
                {},
                {scene.item, scene.second, {.category = ItemRecord::Rune, .kind = 4, .quantity = 100}}};
            const odl::data::SpellTable spells{
                {}, {{.number = rune, .level = 4}}, {}, {{rune, described, {{2, 20}, {4, 50}}}}};
            const auto words = strings(false);
            Character character;
            character.carried = {{described}, {other, amount}, {3}};
            return ItemDescriptions(false, items, spells, words, words)
                .lines(character, character.carried.front(), true)
                .at(2)
                .text;
        };
        CHECK(of_two_kinds(1) == "USES: 2");
        CHECK(of_two_kinds(0) == "USES: 0");
    }
}

TEST_CASE("the Steam version says why the character cannot learn a spell, and what a cast takes") {
    const auto spell = [](std::uint16_t category, std::uint16_t number) {
        return ItemRecord{.category = category, .use_effect = ItemRecord::AttackSpell, .use_parameter = number,
                          .mana_cost = 10};
    };
    Scene scene{true, spell(ItemRecord::ArcaneSpell, arcane)};
    auto lines = scene.lines();
    REQUIRE(lines.size() == 5);
    CHECK(lines[1] == DescriptionLine{"RANK 4 PAGE"});
    CHECK(lines[2] == DescriptionLine{"Pages Unknown", Kind::Warning});
    CHECK(lines[3] == DescriptionLine{"From Rank 6", Kind::Warning});
    CHECK(lines[4].text.starts_with("Pool "));
    CHECK(Scene{true, spell(ItemRecord::Crystal, celestial)}.lines().at(2).text == "Gems Unknown");
    CHECK(Scene{true, spell(ItemRecord::NetherSpell, nether)}.lines().at(2).text == "Brews Unknown");
    CHECK(Scene{true, spell(ItemRecord::RuneSpell, rune)}.lines().at(2).text == "Signs Unknown");

    scene.character.skills[18] = 1;
    scene.character.level = 6;
    lines = scene.lines();
    REQUIRE(lines.size() == 4);
    CHECK(lines[2].text.starts_with("Pool "));
    CHECK(lines[3] == DescriptionLine{"(Click: Learn)", Kind::Hint});

    SUBCASE("a spell in the book has no need to be learned") {
        scene.carried.learned = true;
        scene.character = {};
        CHECK(scene.texts().size() == 2);
        scene.item.mana_cost = 0;
        CHECK(scene.texts() == Texts{"RANK 4 PAGE"});
    }
    SUBCASE("a nether spell has the count of its first reagent") {
        scene.item = spell(ItemRecord::NetherSpell, nether);
        scene.item.mana_cost = 0;
        scene.character.skills[20] = 1;
        scene.second = {.category = ItemRecord::Reagent, .kind = 3};
        CHECK(scene.lines().at(2) == DescriptionLine{"HERB3 Missing", Kind::Warning});
        scene.character.carried = {{other, 9}};
        CHECK(scene.lines().at(2) == DescriptionLine{"HERB3 (9)"});
        CHECK(scene.texts() == Texts{"RANK 4 BREW", "HERB3 (9)", "(Click: Learn)"});
    }
    SUBCASE("a spell that the game does not have cannot be learned") {
        scene.item.use_parameter = 99;
        CHECK(scene.texts() == Texts{"PAGE", "Pool 10"});
    }
}

TEST_CASE("the Steam version counts potions, scrolls and reagents, and gives the price of all but gold") {
    const auto texts_of = [](std::uint16_t category, std::uint32_t value) {
        return Scene{true, {.category = category, .value = value}}.carrying({described, 3}).texts();
    };
    CHECK(texts_of(ItemRecord::Potion, 0) == Texts{"COUNT: 3"});
    CHECK(texts_of(ItemRecord::Scroll, 0) == Texts{"COUNT: 3"});
    CHECK(texts_of(ItemRecord::Rune, 0) == Texts{"PEBBLE"});
    // The price of one.
    CHECK(texts_of(ItemRecord::Reagent, 12) == Texts{"HERB", "COUNT: 3", "WORTH: 12"});
    CHECK(texts_of(ItemRecord::Gold, 12).empty());
    Scene find{true, {.category = ItemRecord::Food, .value = 12, .quality = ItemRecord::rolled_quality}};
    find.carried.make = ItemMake{1, 4, {}};
    CHECK(find.texts() == Texts{"WORTH: 48"});
    find.steam_version = false;
    CHECK(find.texts().empty());
}

TEST_CASE("a description has numbers for the texts and the items that the game lacks") {
    const odl::data::ItemTable items{{}, {{.category = ItemRecord::Key}}};
    const odl::data::SpellTable spells;
    const ItemDescriptions::Names none;
    const ItemDescriptions descriptions(false, items, spells, none, none);
    CHECK(descriptions.lines({}, {1}, true) == Lines{{"#1", Kind::Name}, {"#5035"}});
    CHECK(descriptions.lines({}, {2}, true) == Lines{{"#2", Kind::Name}});
    CHECK(descriptions.lines({}, {0}, true) == Lines{{"#0", Kind::Name}});
}
