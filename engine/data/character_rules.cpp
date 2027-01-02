#include "engine/data/character_rules.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'H'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 3;

template <typename Numbers>
void read_bytes_into(ByteReader& reader, Numbers& numbers) {
    for (auto& number : numbers) {
        number = reader.read<typename Numbers::value_type>();
    }
}

template <typename Numbers>
void append_bytes(std::vector<std::byte>& file, const Numbers& numbers) {
    for (const auto number : numbers) {
        append(file, static_cast<std::uint8_t>(number), 1);
    }
}

std::vector<KitItem> read_kit(ByteReader& reader) {
    std::vector<KitItem> kit(reader.read<std::uint8_t>());
    for (auto& given : kit) {
        given.item = reader.read<std::uint16_t>();
        given.amount = reader.read<std::int32_t>();
        given.placement = reader.read<std::int16_t>();
    }
    return kit;
}

bool is_valid_factor(float factor) {
    return std::isfinite(factor) && factor > 0;
}

} // namespace

void CharacterRules::require_sense() const {
    if (skills.size() > max_skills || classes.size() > max_classes) {
        throw FormatError("character rules: too many skills or classes");
    }
    const auto is_valid_skill = [&](std::uint8_t skill) { return skill < skills.size(); };
    if (!std::all_of(skills.begin(), skills.end(), [&](const Skill& skill) {
            return is_valid_factor(skill.price_factor) && skill.group < SkillGroup::count &&
                   is_valid_skill(skill.required_skill) && skill.description >= -1;
        })) {
        throw FormatError("character rules: a skill that makes no sense");
    }
    for (std::size_t number = 0; number < skills.size(); ++number) {
        std::size_t steps = 0;
        for (auto at = number; skills[at].required_level != 0; at = skills[at].required_skill) {
            if (++steps > skills.size()) {
                throw FormatError("character rules: skills that build on each other in a ring");
            }
        }
    }
    auto order = skill_order;
    std::sort(order.begin(), order.end());
    if (order.size() != skills.size() || std::adjacent_find(order.begin(), order.end()) != order.end() ||
        !std::all_of(order.begin(), order.end(), is_valid_skill)) {
        throw FormatError("character rules: a list of skills that does not name each once");
    }
    for (const auto& each : classes) {
        if (!std::all_of(each.skills.begin(), each.skills.end(), is_valid_skill) ||
            !std::all_of(each.min_skills.begin(), each.min_skills.end(),
                         [&](const auto& required) { return is_valid_skill(required.skill); }) ||
            !std::all_of(each.favoured_skills.begin(), each.favoured_skills.end(), [&](const auto& favoured) {
                return is_valid_skill(favoured.skill) && is_valid_factor(favoured.price_factor);
            })) {
            throw FormatError("character rules: a class with a skill that makes no sense");
        }
        if (each.description < -1) {
            throw FormatError("character rules: a class with a description that makes no sense");
        }
    }
}

CharacterRules CharacterRules::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    CharacterRules rules;
    rules.source = read_imported_file_start(reader, magic, format_version, "character rules");
    for (auto& race : rules.races) {
        read_bytes_into(reader, race.attributes);
        read_bytes_into(reader, race.affinities);
        read_bytes_into(reader, race.resistances);
    }
    read_bytes_into(reader, rules.female_affinities);
    rules.skills.resize(reader.read<std::uint8_t>());
    for (auto& skill : rules.skills) {
        skill.price_factor = reader.read<float>();
        skill.required_skill = reader.read<std::uint8_t>();
        skill.required_level = reader.read<std::uint8_t>();
        skill.group = static_cast<SkillGroup>(reader.read<std::uint8_t>());
        skill.is_class_only = reader.read<std::uint8_t>() != 0;
        skill.description = reader.read<std::int16_t>();
    }
    rules.skill_order.resize(rules.skills.size());
    read_bytes_into(reader, rules.skill_order);
    rules.classes.resize(reader.read<std::uint8_t>());
    for (auto& each : rules.classes) {
        read_bytes_into(reader, each.min_attributes);
        each.min_skills.resize(reader.read<std::uint8_t>());
        for (auto& required : each.min_skills) {
            required.skill = reader.read<std::uint8_t>();
            required.level = reader.read<std::uint8_t>();
        }
        each.favoured_skills.resize(reader.read<std::uint8_t>());
        for (auto& favoured : each.favoured_skills) {
            favoured.skill = reader.read<std::uint8_t>();
            favoured.price_factor = reader.read<float>();
        }
        each.skills.resize(reader.read<std::uint8_t>());
        read_bytes_into(reader, each.skills);
        each.kit = read_kit(reader);
        each.removed_items.resize(reader.read<std::uint8_t>());
        for (auto& item : each.removed_items) {
            item = reader.read<std::uint16_t>();
        }
        each.description = reader.read<std::int16_t>();
    }
    rules.kit = read_kit(reader);
    if (!reader.at_end()) {
        throw FormatError("character rules: more data than the tables take");
    }
    rules.require_sense();
    return rules;
}

std::vector<std::byte> CharacterRules::serialize() const {
    require_sense();
    auto file = start_imported_file(magic, format_version, source);
    for (const auto& race : races) {
        append_bytes(file, race.attributes);
        append_bytes(file, race.affinities);
        append_bytes(file, race.resistances);
    }
    append_bytes(file, female_affinities);
    append(file, skills.size(), 1);
    for (const auto& skill : skills) {
        append_float(file, skill.price_factor);
        append(file, skill.required_skill, 1);
        append(file, skill.required_level, 1);
        append(file, static_cast<std::uint8_t>(skill.group), 1);
        append(file, skill.is_class_only ? 1 : 0, 1);
        append(file, static_cast<std::uint16_t>(skill.description), 2);
    }
    append_bytes(file, skill_order);
    append(file, classes.size(), 1);
    const auto append_count = [&](std::size_t count) {
        if (count > std::numeric_limits<std::uint8_t>::max()) {
            throw FormatError("character rules: a class with too many skills or a kit of too many items");
        }
        append(file, count, 1);
    };
    const auto append_kit = [&](const std::vector<KitItem>& items) {
        append_count(items.size());
        for (const auto& given : items) {
            append(file, given.item, 2);
            append(file, static_cast<std::uint32_t>(given.amount), 4);
            append(file, static_cast<std::uint16_t>(given.placement), 2);
        }
    };
    for (const auto& each : classes) {
        append_bytes(file, each.min_attributes);
        append_count(each.min_skills.size());
        for (const auto& required : each.min_skills) {
            append(file, required.skill, 1);
            append(file, required.level, 1);
        }
        append_count(each.favoured_skills.size());
        for (const auto& favoured : each.favoured_skills) {
            append(file, favoured.skill, 1);
            append_float(file, favoured.price_factor);
        }
        append_count(each.skills.size());
        append_bytes(file, each.skills);
        append_kit(each.kit);
        append_count(each.removed_items.size());
        for (const auto item : each.removed_items) {
            append(file, item, 2);
        }
        append(file, static_cast<std::uint16_t>(each.description), 2);
    }
    append_kit(kit);
    return file;
}

} // namespace odl::data
