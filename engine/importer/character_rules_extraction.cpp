#include "engine/importer/character_rules_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/table_search.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace odl::importer {

using data::attribute_count;
using data::CharacterClass;
using data::CharacterRules;
using data::Race;
using data::Skill;
using data::SkillGroup;
using formats::ByteReader;
using formats::FormatError;

namespace {

const std::string file = "character rules";

constexpr std::int32_t most_attribute = 30;
constexpr std::int32_t most_affinity = 9;
constexpr std::int32_t most_level = 20;
constexpr std::int32_t attribute_step = 5;
constexpr float most_price_factor = 8;
constexpr std::size_t fewest_skills = 16;
constexpr std::size_t fewest_rows = 16;
constexpr std::size_t classes_without_requirements = 5;

// Each of these reads a table, or answers nothing where there is none.

template <typename Numbers>
bool read_numbers(ByteReader& reader, Numbers& numbers, std::int32_t least, std::int32_t most) {
    for (auto& number : numbers) {
        const auto value = reader.read<std::int32_t>();
        if (value < least || value > most) {
            return false;
        }
        number = static_cast<typename Numbers::value_type>(value);
    }
    return true;
}

struct Races {
    decltype(CharacterRules::races) races;
    decltype(CharacterRules::woman_affinities) woman_affinities;
};

std::optional<Races> read_races(ByteReader& reader) {
    Races found;
    const auto read_all = [&](auto field, std::int32_t least, std::int32_t most) {
        return std::all_of(found.races.begin(), found.races.end(),
                           [&](Race& race) { return read_numbers(reader, race.*field, least, most); });
    };
    const bool fits = read_all(&Race::attributes, 1, most_attribute) &&
                      read_all(&Race::affinities, -most_affinity, most_affinity) &&
                      read_numbers(reader, found.woman_affinities, -most_affinity, most_affinity) &&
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
            return prices.size() < fewest_skills ? std::nullopt : std::optional(prices);
        }
        if (!(factor >= 0.25F && factor <= most_price_factor) || skill < 0 ||
            skill >= static_cast<std::int32_t>(CharacterRules::max_skills) || level < 0 || level > most_level) {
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
    // By the number that the release has for the group, after the hidden one of -1.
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
    // Nothing marks the end. The numbers have no gap.
    const bool complete = std::all_of(listed.begin(), listed.begin() + static_cast<std::ptrdiff_t>(skills.size()),
                                      [](bool is) { return is; });
    return skills.size() < fewest_skills || !complete ? std::nullopt : std::optional(skills);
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

// Rows of a class and a skill of it, those of a class together, which end with a class of 0.
template <typename Value, typename Accept>
std::optional<std::vector<ClassRow<Value>>> read_class_rows(ByteReader& reader, Accept accept) {
    std::vector<ClassRow<Value>> rows;
    constexpr std::size_t most_rows = CharacterRules::max_classes * CharacterRules::max_skills;
    std::array<bool, CharacterRules::max_classes> seen{};
    while (rows.size() < most_rows) {
        const auto of_class = reader.read<std::int32_t>();
        if (of_class == 0) {
            return rows.size() < fewest_rows ? std::nullopt : std::optional(rows);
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
        std::array<std::uint8_t, attribute_count> least{};
        const bool is_a_row = read_numbers(reader, least, 0, 100) &&
                              std::all_of(least.begin(), least.end(), [](auto of) { return of % attribute_step == 0; });
        const bool asks = least != decltype(least){};
        if (is_a_row && asks != (found.attributes.size() < classes_without_requirements)) {
            found.attributes.push_back(least);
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
        return level > 0 && level <= most_level ? std::optional(static_cast<std::uint8_t>(level)) : std::nullopt;
    });
    if (!skills) {
        return std::nullopt;
    }
    found.skills = std::move(*skills);
    return found;
}

} // namespace

CharacterRules extract_character_rules(const PeImage& image) {
    CharacterRules rules;
    const auto races = find_table(image, file, "the races", read_races);
    rules.races = races.races;
    rules.woman_affinities = races.woman_affinities;

    // The code names the state of a skill and the level that is asked for, not the start of a row.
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
            class_at(number).least_attributes = requirements.attributes[number];
        }
        for (const auto& row : requirements.skills) {
            class_at(row.of_class).least_skills.push_back({row.skill, row.value});
        }
    }
    rules.require_sense();
    return rules;
}

} // namespace odl::importer
