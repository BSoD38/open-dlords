#pragma once

#include "byte_builder.h"

#include "engine/data/character_rules.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

// The Steam release has no prices for its skills, no favoured ones and nothing that a class asks for.
inline odl::data::CharacterRules test_character_rules(bool steam = false) {
    using namespace odl::data;
    CharacterRules rules;
    for (std::size_t number = 0; number < rules.races.size(); ++number) {
        for (std::size_t at = 0; at < attribute_count; ++at) {
            rules.races[number].attributes[at] = static_cast<std::uint8_t>(11 + (number * 5 + at * 3) % 13);
            rules.races[number].affinities[at] = static_cast<std::int8_t>(static_cast<int>((number + at * 2) % 9) - 4);
            rules.races[number].resistances[at] = static_cast<std::uint8_t>((number * 7 + at * 11) % 60);
        }
    }
    rules.woman_affinities = {2, 0, -1, 0, -2, 1};

    constexpr std::uint8_t skills = 18;
    for (std::uint8_t number = 0; number < skills; ++number) {
        Skill skill;
        if (number != 0) {
            skill.group = static_cast<SkillGroup>(1 + number % 6);
            skill.of_classes = number % 4 == 1;
        }
        if (!steam && number > 2) {
            skill.price_factor = number % 3 == 0 ? 2.5F : 1.0F;
            skill.required_skill = number % 3 == 0 ? static_cast<std::uint8_t>(number - 1) : std::uint8_t{0};
            skill.required_level = number % 3 == 0 ? 4 : 0;
        }
        rules.skills.push_back(skill);
        rules.skill_order.push_back(number);
    }
    std::swap(rules.skill_order[4], rules.skill_order[9]);

    rules.classes.resize(9);
    for (std::uint8_t number = 1; number < rules.classes.size(); ++number) {
        auto& each = rules.classes[number];
        each.skills = {number, static_cast<std::uint8_t>(number + 7), 0};
        if (steam) {
            continue;
        }
        each.favoured_skills = {{number, 0.5F}, {static_cast<std::uint8_t>(number + 3), 0.8F}};
        if (number >= 5) {
            each.least_attributes = {20, 5, static_cast<std::uint8_t>(5 * number), 0, 15, 45};
            each.least_skills = {{1, 3}, {2, number}, {4, 7}, {number, 2}};
        }
    }
    return rules;
}

struct TestTables {
    std::vector<std::byte> code;
    std::vector<std::byte> data;
};

inline TestTables build_character_rules(std::uint32_t data_address, const odl::data::CharacterRules& rules,
                                        bool steam = false) {
    using odl::data::SkillGroup;
    ByteBuilder data;
    ByteBuilder code;
    const auto start_table = [&](std::uint32_t named_at = 0) {
        data.fill(4, 0xEE);
        // MOV EAX, address
        code.u8(0xB8).u32(data_address + static_cast<std::uint32_t>(data.bytes.size()) + named_at);
    };
    const auto numbers = [&](const auto& row) {
        for (const auto number : row) {
            data.i32(number);
        }
    };

    start_table();
    for (const auto& race : rules.races) {
        numbers(race.attributes);
    }
    for (const auto& race : rules.races) {
        numbers(race.affinities);
    }
    numbers(rules.woman_affinities);
    for (const auto& race : rules.races) {
        numbers(race.resistances);
    }

    start_table(8);
    for (const auto& skill : rules.skills) {
        data.f32(skill.price_factor).i32(skill.required_skill).i32(skill.required_level);
    }
    data.fill(12, 0);

    start_table();
    for (std::size_t number = 0; number < rules.classes.size(); ++number) {
        for (const auto skill : rules.classes[number].skills) {
            data.i32(static_cast<std::int32_t>(number)).i32(skill);
        }
    }
    data.fill(8, 0);

    start_table(4);
    using enum SkillGroup;
    const std::vector<SkillGroup> groups = steam ? std::vector{Hidden, Weapons, Defence, Magic, Thief, General, Special}
                                                 : std::vector{Hidden, Weapons, Defence, General, Magic, Thief, Special};
    for (const auto number : rules.skill_order) {
        const auto& skill = rules.skills[number];
        const auto group = std::distance(groups.begin(), std::find(groups.begin(), groups.end(), skill.group));
        data.i16(number).i16(number).i16(0).i16(skill.of_classes ? 1 : 0).i16(static_cast<std::int16_t>(group - 1));
        if (steam) {
            data.i16(0);
        }
    }

    if (!steam) {
        start_table();
        for (std::size_t number = 0; number < rules.classes.size(); ++number) {
            for (const auto& favoured : rules.classes[number].favoured_skills) {
                data.i32(static_cast<std::int32_t>(number)).i32(favoured.skill).f32(favoured.price_factor);
            }
        }
        data.fill(12, 0);

        start_table();
        for (const auto& each : rules.classes) {
            numbers(each.least_attributes);
        }
        for (std::size_t number = 0; number < rules.classes.size(); ++number) {
            for (const auto& least : rules.classes[number].least_skills) {
                data.i32(static_cast<std::int32_t>(number)).i32(least.skill).i32(least.level);
            }
        }
        data.fill(12, 0);
    }
    data.fill(16, 0xEE);
    code.u8(0xC3);
    return {code.bytes, data.bytes};
}
