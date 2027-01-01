#include "engine/rules/making.h"

#include "engine/rules/collectors_rules.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/steam_rules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <utility>

namespace odl::rules {

namespace {

using data::SkillGroup;

enum Race : std::uint8_t { Human, Elf, Dwarf };

constexpr std::array<std::int16_t, data::attribute_count> female_adjustments{-2, 2, 0, 1, -1, 0};
constexpr std::int32_t points_of_the_collectors_edition = 10000;
constexpr std::uint8_t rogue = 4;
// The messenger quest of the Steam release, which is open from the start.
constexpr std::size_t messenger_quest = 82;

// Steam `004fe0b0`.
bool starts_with(const data::CharacterRules& rules, std::uint8_t first_class, std::size_t skill) {
    const auto group = rules.skills[skill].group;
    const bool of_its_class = first_class < rules.classes.size() &&
                              std::ranges::count(rules.classes[first_class].skills, skill) != 0;
    return group != SkillGroup::Hidden && group != SkillGroup::General &&
           (group != SkillGroup::Thief || first_class == rogue) &&
           (!rules.skills[skill].of_classes || of_its_class);
}

bool goes_on_a_quick_slot(const data::ItemRecord& item) {
    using data::ItemRecord;
    constexpr std::array categories{ItemRecord::ArcaneSpell, ItemRecord::Potion,      ItemRecord::Scroll,
                                    ItemRecord::Crystal,     ItemRecord::NetherSpell, ItemRecord::RuneSpell,
                                    ItemRecord::ClassAbility};
    return std::ranges::find(categories, item.category) != categories.end();
}

// 1.5C `00509fe0`, Steam `0052cf40`: equips armour, weapons, shields and belts, except items that the kit gives no
// placement, which only the Steam release has. There it also puts spells, potions and scrolls on the quick slots.
void give(data::Character& character, const std::vector<data::KitItem>& kit, const data::ItemTable& items,
          bool steam_version) {
    using data::ItemRecord;
    constexpr std::uint16_t belt = 2;
    for (const auto& given : kit) {
        const bool known = given.item != 0 && given.item <= items.count();
        bool worn = false;
        if (given.placement != -1 && known) {
            const auto& item = items.item(given.item);
            worn = item.category == ItemRecord::Armour || item.category == ItemRecord::Weapon ||
                   item.category == ItemRecord::Shield || (item.category == ItemRecord::Jewellery && item.kind == belt);
        }
        // The game counts an item whose record is not stackable as one, whatever amount the kit names for it (1.5C
        // `004dd550`, `004e3480` and `004e55c0`).
        const bool stackable = known && items.item(given.item).has(ItemRecord::Stackable);
        int amount = stackable ? given.amount : 1;
        if (known && (items.item(given.item).category == ItemRecord::Crystal ||
                      items.item(given.item).category == ItemRecord::Rune)) {
            // The kit names the charges.
            amount /= std::max(static_cast<int>(items.item(given.item).quantity), 1);
        }
        character.carried.push_back({given.item, std::max(amount, 1), worn, std::nullopt,
                                     known ? make_in_a_kit(items.item(given.item)) : std::nullopt});
        if (steam_version && known && given.placement >= 0 &&
            std::cmp_less(given.placement, character.quick_slots.size()) &&
            goes_on_a_quick_slot(items.item(given.item))) {
            character.quick_slots[static_cast<std::size_t>(given.placement)] = given.item;
        }
    }
}

} // namespace

std::int32_t rolled_attribute_points(std::minstd_rand& random) {
    const auto below = [&](std::uint32_t count) { return static_cast<std::int32_t>((random() >> 8) % count); };
    const auto roll = [&] { return 3 + below(4); };
    const auto points = roll() + roll();
    return below(20) == 0 ? points + roll() : points;
}

std::uint8_t hair_styles_of(std::uint8_t race, bool is_female) {
    if (race > Dwarf) {
        return 0;
    }
    return race != Dwarf && !is_female ? 7 : 3;
}

data::Look first_look(std::uint8_t race, bool is_female) {
    data::Look look;
    if (race == Human) {
        look.hair_colour = is_female ? 1 : 0;
    } else if (race == Elf) {
        look.hair_colour = is_female ? 2 : 1;
    } else if (race == Dwarf) {
        look.hair_colour = 2;
    }
    return look;
}

std::vector<std::uint8_t> offered_heraldries(const data::Character& character, int rank) {
    std::uint64_t offered = 0;
    const auto offer = [&](bool open, std::initializer_list<int> heraldries) {
        for (const int heraldry : heraldries) {
            offered |= open ? std::uint64_t{1} << heraldry : 0;
        }
    };
    if (rank == 0) {
        offer(true, {0, 1, 2, 3, 4});
    } else {
        const auto& quests = character.quests;
        offer(true, {11});
        offer(quests[22] != 0, {0, 6, 9});
        offer(quests[2] != 0, {1, 7, 10});
        offer(quests[9] != 0, {2, 7, 8});
        offer(quests[39] != 0, {3, 4, 9});
        offer(quests[60] > 0, {13});
        offer(quests[57] > 0 && quests[46] > 1, {5});
        offer(quests[57] > 0 && quests[18] > 3, {12});
        offer(rank > 1 && quests[23] > 1, {14});
        offer(rank > 1 && quests[28] > 1, {15});
        offer(rank > 1 && quests[33] > 1, {16});
        offer(rank > 1 && quests[40] > 1, {17});
    }
    offered &= ~character.heraldries;
    std::vector<std::uint8_t> numbers;
    for (std::uint8_t heraldry = 0; heraldry < data::Character::heraldry_count; ++heraldry) {
        if ((offered >> heraldry & 1) != 0) {
            numbers.push_back(heraldry);
        }
    }
    return numbers;
}

data::Character new_character(const data::CharacterRules& rules, const data::ItemTable& items, bool steam_version,
                              const Choice& choice, std::minstd_rand& random) {
    auto character = unfinished_character(rules, items, steam_version, choice, random);
    if (choice.first_class < rules.classes.size()) {
        const auto& of_its_class = rules.classes[choice.first_class];
        for (auto& carried : character.carried) {
            carried.worn = carried.worn && std::ranges::count(of_its_class.takes_off, carried.item) == 0;
        }
        give(character, of_its_class.kit, items, steam_version);
    }
    return character;
}

data::Character unfinished_character(const data::CharacterRules& rules, const data::ItemTable& items,
                                     bool steam_version, const Choice& choice, std::minstd_rand& random) {
    data::Character character;
    character.name = choice.name;
    character.race = choice.race;
    character.is_female = choice.is_female;
    character.look = choice.look;
    character.is_right_handed = choice.is_right_handed;
    character.classes[0] = static_cast<std::int8_t>(choice.first_class);
    character.heraldries = std::uint64_t{1} << (choice.heraldry % data::Character::heraldry_count);
    const auto& race = rules.races.at(choice.race);
    for (std::size_t i = 0; i < data::attribute_count; ++i) {
        character.attributes[i] = static_cast<std::int16_t>(
            race.attributes[i] + (choice.is_female ? female_adjustments[i] : 0) + choice.put_in[i]);
    }
    give(character, rules.kit, items, steam_version);
    const int vitality = character.attributes[data::Vitality];
    if (!steam_version) {
        character.points = choice.points.value_or(points_of_the_collectors_edition);
        character.skills = choice.skills;
        // 1.5C `004eb090`: what the player buys raises the maximum alone.
        character.hit_points = collectors::max_hit_points(vitality - choice.put_in[data::Vitality]);
        return character;
    }
    character.attribute_points = choice.points ? *choice.points : rolled_attribute_points(random);
    for (std::size_t skill = 0; skill < rules.skills.size(); ++skill) {
        if (starts_with(rules, choice.first_class, skill)) {
            character.skills[static_cast<std::uint8_t>(skill)] = 1;
        }
    }
    const steam::Classes classes{choice.first_class, 0};
    character.hit_points = steam::max_hit_points(classes, character.level, vitality);
    character.mana = steam::max_mana(classes, character.level, character.attributes[data::Intellect]);
    character.quests[messenger_quest] = 1;
    return character;
}

} // namespace odl::rules
