#include "engine/importer/character_rules_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code.h"
#include "engine/importer/code_search.h"
#include "engine/importer/table_search.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace odl::importer {

using data::attribute_count;
using data::CharacterClass;
using data::CharacterRules;
using data::KitItem;
using data::Race;
using data::Skill;
using data::SkillGroup;
using formats::ByteReader;
using formats::FormatError;

namespace {

const std::string file = "character rules";

constexpr std::int32_t max_attribute = 30;
constexpr std::int32_t max_affinity = 9;
constexpr std::int32_t max_level = 20;
constexpr std::int32_t attribute_step = 5;
constexpr float max_price_factor = 8;
constexpr std::size_t min_skills = 16;
constexpr std::size_t min_rows = 16;
constexpr std::size_t classes_without_requirements = 5;

// Each of these reads a table and reports failure if the data is not such a table.

template <typename Numbers>
bool read_numbers(ByteReader& reader, Numbers& numbers, std::int32_t min, std::int32_t max) {
    for (auto& number : numbers) {
        const auto value = reader.read<std::int32_t>();
        if (value < min || value > max) {
            return false;
        }
        number = static_cast<typename Numbers::value_type>(value);
    }
    return true;
}

struct Races {
    decltype(CharacterRules::races) races;
    decltype(CharacterRules::female_affinities) female_affinities;
};

std::optional<Races> read_races(ByteReader& reader) {
    Races found;
    const auto read_all = [&](auto field, std::int32_t min, std::int32_t max) {
        return std::all_of(found.races.begin(), found.races.end(),
                           [&](Race& race) { return read_numbers(reader, race.*field, min, max); });
    };
    const bool fits = read_all(&Race::attributes, 1, max_attribute) &&
                      read_all(&Race::affinities, -max_affinity, max_affinity) &&
                      read_numbers(reader, found.female_affinities, -max_affinity, max_affinity) &&
                      read_all(&Race::resistances, 0, 100);
    return fits ? std::optional(found) : std::nullopt;
}

struct SkillPrice {
    float factor = 0;
    std::uint8_t required_skill = 0;
    std::uint8_t required_level = 0;
};

std::optional<std::vector<SkillPrice>> read_prices(ByteReader& reader) {
    std::vector<SkillPrice> prices;
    while (prices.size() <= CharacterRules::max_skills) {
        const auto factor = reader.read<float>();
        const auto skill = reader.read<std::int32_t>();
        const auto level = reader.read<std::int32_t>();
        if (factor == 0) {
            return prices.size() < min_skills ? std::nullopt : std::optional(prices);
        }
        if (!(factor >= 0.25F && factor <= max_price_factor) || skill < 0 ||
            skill >= static_cast<std::int32_t>(CharacterRules::max_skills) || level < 0 || level > max_level) {
            return std::nullopt;
        }
        prices.push_back({factor, static_cast<std::uint8_t>(skill), static_cast<std::uint8_t>(level)});
    }
    return std::nullopt;
}

enum class Release { Collectors, Steam };

struct ListedSkill {
    std::uint8_t number = 0;
    SkillGroup group = SkillGroup::Hidden;
    bool of_classes = false;
};

struct SkillList {
    Release release = Release::Collectors;
    std::vector<ListedSkill> skills;
};

std::optional<std::vector<ListedSkill>> read_listed_skills(ByteReader& reader, Release release) {
    // Indexed by each release's number for the group. The hidden group, -1, is not listed.
    using enum SkillGroup;
    constexpr std::array collectors_groups{Weapons, Defence, General, Magic, Thief, Special};
    constexpr std::array steam_groups{Weapons, Defence, Magic, Thief, General, Special};
    const auto& groups = release == Release::Steam ? steam_groups : collectors_groups;

    std::vector<ListedSkill> skills;
    std::array<bool, CharacterRules::max_skills> listed{};
    while (skills.size() < CharacterRules::max_skills) {
        const auto number = reader.read<std::int16_t>();
        const auto icon = reader.read<std::int16_t>();
        const auto state = reader.read<std::int16_t>();
        const auto of_classes = reader.read<std::int16_t>();
        const auto group = reader.read<std::int16_t>();
        const auto padding = release == Release::Steam ? reader.read<std::int16_t>() : std::int16_t{0};
        const bool is_first = skills.empty();
        if (number < 0 || number >= static_cast<std::int16_t>(listed.size()) || icon != number || state != 0 ||
            of_classes < 0 || of_classes > 1 || padding != 0 || listed[static_cast<std::size_t>(number)] ||
            (is_first ? number != 0 || group != -1 : group < 0 || group >= static_cast<std::int16_t>(groups.size()))) {
            break;
        }
        listed[static_cast<std::size_t>(number)] = true;
        skills.push_back({static_cast<std::uint8_t>(number), is_first ? Hidden : groups[static_cast<std::size_t>(group)],
                          of_classes != 0});
    }
    // The list has no end marker. The skill numbers have no gaps.
    const bool complete = std::all_of(listed.begin(), listed.begin() + static_cast<std::ptrdiff_t>(skills.size()),
                                      [](bool is) { return is; });
    return skills.size() < min_skills || !complete ? std::nullopt : std::optional(skills);
}

std::optional<SkillList> read_skill_list(ByteReader& reader) {
    for (const auto release : {Release::Collectors, Release::Steam}) {
        reader.seek(0);
        if (auto skills = read_listed_skills(reader, release)) {
            return SkillList{release, std::move(*skills)};
        }
    }
    return std::nullopt;
}

bool is_a_class(std::int32_t number) {
    return number > 0 && number < static_cast<std::int32_t>(CharacterRules::max_classes);
}

bool is_a_skill(std::int32_t number) {
    return number >= 0 && number < static_cast<std::int32_t>(CharacterRules::max_skills);
}

template <typename Value>
struct ClassRow {
    std::uint8_t of_class = 0;
    std::uint8_t skill = 0;
    Value value{};
};

// Rows of a class and one of its skills. The rows of a class are together, and a class of 0 ends the list.
template <typename Value, typename Accept>
std::optional<std::vector<ClassRow<Value>>> read_class_rows(ByteReader& reader, Accept accept) {
    std::vector<ClassRow<Value>> rows;
    constexpr std::size_t max_rows = CharacterRules::max_classes * CharacterRules::max_skills;
    std::array<bool, CharacterRules::max_classes> seen{};
    while (rows.size() < max_rows) {
        const auto of_class = reader.read<std::int32_t>();
        if (of_class == 0) {
            return rows.size() < min_rows ? std::nullopt : std::optional(rows);
        }
        const auto skill = reader.read<std::int32_t>();
        const auto value = accept(reader);
        if (!is_a_class(of_class) || !is_a_skill(skill) || !value) {
            return std::nullopt;
        }
        auto& seen_before = seen[static_cast<std::size_t>(of_class)];
        if (seen_before && rows.back().of_class != of_class) {
            return std::nullopt;
        }
        seen_before = true;
        rows.push_back({static_cast<std::uint8_t>(of_class), static_cast<std::uint8_t>(skill), *value});
    }
    return std::nullopt;
}

struct Nothing {};

std::optional<std::vector<ClassRow<Nothing>>> read_class_skills(ByteReader& reader) {
    return read_class_rows<Nothing>(reader, [](ByteReader&) { return std::optional(Nothing{}); });
}

std::optional<std::vector<ClassRow<float>>> read_favoured_skills(ByteReader& reader) {
    return read_class_rows<float>(reader, [](ByteReader& row) {
        const auto factor = row.read<float>();
        return factor > 0.1F && factor < 1.0F ? std::optional(factor) : std::nullopt;
    });
}

struct Requirements {
    std::vector<std::array<std::uint8_t, attribute_count>> attributes;
    std::vector<ClassRow<std::uint8_t>> skills;
};

std::optional<Requirements> read_requirements(ByteReader& reader) {
    Requirements found;
    while (found.attributes.size() < CharacterRules::max_classes) {
        const auto start = reader.position();
        std::array<std::uint8_t, attribute_count> min_values{};
        const bool is_a_row =
            read_numbers(reader, min_values, 0, 100) &&
            std::all_of(min_values.begin(), min_values.end(), [](auto of) { return of % attribute_step == 0; });
        const bool asks = min_values != decltype(min_values){};
        if (is_a_row && asks != (found.attributes.size() < classes_without_requirements)) {
            found.attributes.push_back(min_values);
            continue;
        }
        reader.seek(start);
        break;
    }
    if (found.attributes.size() <= classes_without_requirements) {
        return std::nullopt;
    }
    auto skills = read_class_rows<std::uint8_t>(reader, [](ByteReader& row) {
        const auto level = row.read<std::int32_t>();
        return level > 0 && level <= max_level ? std::optional(static_cast<std::uint8_t>(level)) : std::nullopt;
    });
    if (!skills) {
        return std::nullopt;
    }
    found.skills = std::move(*skills);
    return found;
}

// Where the description of each skill starts among their strings: skill 0 has none, and each other one has five
// strings.
std::optional<std::vector<std::int16_t>> read_skill_descriptions(ByteReader& reader, std::size_t skills) {
    constexpr std::int32_t strings_of_each = 5;
    std::vector<std::int16_t> firsts;
    std::vector<bool> taken(skills);
    while (firsts.size() < skills) {
        const auto first = reader.read<std::int32_t>();
        if (firsts.empty() ? first != -1 : first < 0 || first % strings_of_each != 0) {
            return std::nullopt;
        }
        if (first >= 0) {
            const auto place = static_cast<std::size_t>(first / strings_of_each);
            if (place + 1 >= skills || taken[place]) {
                return std::nullopt;
            }
            taken[place] = true;
        }
        firsts.push_back(static_cast<std::int16_t>(first));
    }
    return firsts;
}

// The same for the classes, by class number from 0 on. Each has four or five strings, and class 0 shares those of
// class 1.
std::optional<std::vector<std::int16_t>> read_class_descriptions(ByteReader& reader, std::size_t classes) {
    std::vector<std::int16_t> firsts;
    while (firsts.size() < classes) {
        const auto first = reader.read<std::int32_t>();
        const auto after = first - (firsts.empty() ? 0 : firsts.back());
        if (firsts.size() < 2 ? first != 0 : after < 4 || after > 5) {
            return std::nullopt;
        }
        firsts.push_back(static_cast<std::int16_t>(first));
    }
    return firsts;
}

// The address and size of the fake player that a routine is run on.
constexpr std::uint32_t player_at = 0x70000000;
constexpr std::uint32_t player_size = 0x2000;
constexpr std::uint64_t kit_step_limit = 4096;
constexpr std::uint32_t max_item = 0xFFFF;
// A value, not an item, that tells the routine to give the starting items of the player's class.
constexpr std::uint32_t of_its_class = 0x80000000;

struct Kit {
    std::vector<KitItem> items;
    std::vector<std::uint16_t> takes_off;
    // The routine that gives an item: it takes the player in ECX, the item in EDX, and on the stack the amount and, in
    // the Steam release, the placement.
    std::uint32_t giver = 0;

    bool operator==(const Kit&) const = default;
};

// The items that the routine at `entry` gives a player through `giver`. If `giver` is 0, the first routine that it
// calls to give an item becomes the giver. With `of_class` 0 these are the items that every player gets. Otherwise they
// are the items of the class: every byte of the fake player is set to the class number, which the routine reads as the
// class. A class may first look for an item that the player has, to remove it. Any other call works out the player's
// stats and ends the list. Returns nothing if the routine does anything else.
std::optional<Kit> kit_given_by(Code& code, std::uint32_t entry, std::uint8_t of_class, std::uint32_t giver,
                                const std::vector<KitItem>& had) {
    X86Machine machine(code.image());
    machine.map(player_at, player_size);
    for (std::uint32_t at = 0; of_class != 0 && at < player_size; at += 4) {
        machine.write_u32(player_at + at, of_class * 0x01010101U);
    }
    Kit kit{{}, {}, giver};
    bool astray = false;
    machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
        const auto item = m.reg(X86Machine::EDX);
        const auto stack = m.reg(X86Machine::ESP);
        const auto release = code.stack_release_of(target);
        const bool names_an_item = m.reg(X86Machine::ECX) == player_at && item != 0 && item <= max_item;
        const auto is_it = [&](const KitItem& given) { return given.item == item; };
        if (names_an_item && release >= 4 && (kit.giver == 0 || kit.giver == target)) {
            kit.giver = target;
            kit.items.push_back(
                {static_cast<std::uint16_t>(item), static_cast<std::int32_t>(m.read_u32(stack)),
                 release >= 8 ? static_cast<std::int16_t>(static_cast<std::int32_t>(m.read_u32(stack + 4)))
                              : std::int16_t{0}});
        } else if (of_class != 0 && names_an_item &&
                   (std::ranges::any_of(had, is_it) || std::ranges::any_of(kit.items, is_it))) {
            kit.takes_off.push_back(static_cast<std::uint16_t>(item));
        } else {
            astray = of_class == 0;
            m.stop();
            return true;
        }
        // A callee preserves none of these registers. 0 in EAX is also the answer to a search for an item:
        // the item's position.
        m.set_reg(X86Machine::ESP, stack + release);
        m.set_reg(X86Machine::EAX, 0);
        m.set_reg(X86Machine::ECX, 0);
        m.set_reg(X86Machine::EDX, 0);
        return true;
    });
    machine.set_reg(X86Machine::ECX, player_at);
    machine.set_reg(X86Machine::EDX, of_class != 0 ? of_its_class : 0);
    try {
        machine.call(entry, kit_step_limit);
    } catch (const FormatError&) {
        return std::nullopt;
    }
    return astray ? std::nullopt : std::optional(kit);
}

struct StartingKit {
    Kit of_everyone;
    // Indexed by class number.
    std::vector<Kit> of_classes;

    bool operator==(const StartingKit&) const = default;
};

// Returns nothing if the routine gives every class the same items.
std::optional<StartingKit> starting_kit_given_by(Code& code, std::uint32_t entry) {
    const auto of_everyone = kit_given_by(code, entry, 0, 0, {});
    if (!of_everyone || of_everyone->items.empty()) {
        return std::nullopt;
    }
    StartingKit kit{*of_everyone, {}};
    std::optional<Kit> of_the_first;
    bool goes_by_the_class = false;
    for (std::size_t number = 1; number < CharacterRules::max_classes; ++number) {
        const auto of_class =
            kit_given_by(code, entry, static_cast<std::uint8_t>(number), of_everyone->giver, of_everyone->items);
        if (!of_class) {
            return std::nullopt;
        }
        goes_by_the_class = goes_by_the_class || (of_the_first && *of_class != *of_the_first);
        of_the_first = of_the_first ? of_the_first : of_class;
        if (!of_class->items.empty()) {
            kit.of_classes.resize(number + 1);
            kit.of_classes[number] = *of_class;
        }
    }
    return goes_by_the_class ? std::optional(kit) : std::nullopt;
}

// The starting items from the only routine that gives items to everyone and other items to some classes.
StartingKit find_starting_kit(const PeImage& image) {
    Code code(image);
    std::optional<StartingKit> found;
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto entry : call_targets_in(image, section)) {
            const auto kit = starting_kit_given_by(code, entry);
            if (kit && found && *kit != *found) {
                throw FormatError(
                    "character rules: more than one routine in the executable gives a new character a kit");
            }
            if (kit) {
                found = kit;
            }
        }
    }
    if (!found) {
        throw FormatError("character rules: no routine in the executable gives a new character a kit");
    }
    return *found;
}

} // namespace

CharacterRules extract_character_rules(const PeImage& image) {
    CharacterRules rules;
    const auto races = find_table(image, file, "the races", read_races);
    rules.races = races.races;
    rules.female_affinities = races.female_affinities;

    // The code holds the addresses of a skill's state and required level, not of the start of a row.
    const auto list = find_table(image, file, "the list of skills", read_skill_list, 4);
    const auto prices = find_table(image, file, "the prices of the skills", read_prices, 8);
    if (prices.size() != list.skills.size()) {
        throw FormatError("character rules: not a price for each skill");
    }
    for (const auto& price : prices) {
        rules.skills.push_back({price.factor, price.required_skill, price.required_level});
    }
    for (const auto& listed : list.skills) {
        rules.skills[listed.number].group = listed.group;
        rules.skills[listed.number].of_classes = listed.of_classes;
        rules.skill_order.push_back(listed.number);
    }

    const auto class_at = [&](std::size_t number) -> CharacterClass& {
        rules.classes.resize(std::max(rules.classes.size(), number + 1));
        return rules.classes[number];
    };
    for (const auto& row : find_table(image, file, "the skills of the classes", read_class_skills)) {
        class_at(row.of_class).skills.push_back(row.skill);
    }
    if (list.release == Release::Collectors) {
        for (const auto& row : find_table(image, file, "the skills that a class favours", read_favoured_skills)) {
            class_at(row.of_class).favoured_skills.push_back({row.skill, row.value});
        }
        const auto requirements = find_table(image, file, "what a class asks for", read_requirements);
        for (std::size_t number = 0; number < requirements.attributes.size(); ++number) {
            class_at(number).min_attributes = requirements.attributes[number];
        }
        for (const auto& row : requirements.skills) {
            class_at(row.of_class).min_skills.push_back({row.skill, row.value});
        }
        const auto of_skills =
            find_table(image, file, "the descriptions of the skills",
                       [&](ByteReader& reader) { return read_skill_descriptions(reader, rules.skills.size()); });
        for (std::size_t number = 0; number < of_skills.size(); ++number) {
            rules.skills[number].description = of_skills[number];
        }
        const auto of_classes =
            find_table(image, file, "the descriptions of the classes",
                       [&](ByteReader& reader) { return read_class_descriptions(reader, rules.classes.size()); });
        for (std::size_t number = 0; number < of_classes.size(); ++number) {
            rules.classes[number].description = of_classes[number];
        }
    }
    const auto kit = find_starting_kit(image);
    rules.kit = kit.of_everyone.items;
    for (std::size_t number = 0; number < kit.of_classes.size(); ++number) {
        class_at(number).kit = kit.of_classes[number].items;
        class_at(number).takes_off = kit.of_classes[number].takes_off;
    }
    rules.require_sense();
    return rules;
}

} // namespace odl::importer
