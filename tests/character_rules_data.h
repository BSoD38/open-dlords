#pragma once

#include "byte_builder.h"
#include "x86_assembly.h"

#include "engine/data/character_rules.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

// The Steam release has no skill prices, no favoured skills and no class requirements. Only the Steam release says
// where a kit item is put.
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
    rules.female_affinities = {2, 0, -1, 0, -2, 1};

    constexpr std::uint8_t skills = 18;
    for (std::uint8_t number = 0; number < skills; ++number) {
        Skill skill;
        if (number != 0) {
            skill.group = static_cast<SkillGroup>(1 + number % 6);
            skill.is_class_only = number % 4 == 1;
        }
        if (!steam && number > 2) {
            skill.price_factor = number % 3 == 0 ? 2.5F : 1.0F;
            skill.required_skill = number % 3 == 0 ? static_cast<std::uint8_t>(number - 1) : std::uint8_t{0};
            skill.required_level = number % 3 == 0 ? 4 : 0;
        }
        if (!steam && number > 0) {
            skill.description = static_cast<std::int16_t>(5 * ((number * 7) % (skills - 1)));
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
            each.min_attributes = {20, 5, static_cast<std::uint8_t>(5 * number), 0, 15, 45};
            each.min_skills = {{1, 3}, {2, number}, {4, 7}, {number, 2}};
        }
        each.description = static_cast<std::int16_t>(4 * (number - 1) + (number > 6 ? number - 6 : 0));
    }
    rules.classes[0].description = steam ? -1 : 0;
    const auto placed = [&](std::int16_t placement) { return steam ? placement : std::int16_t{0}; };
    rules.kit = {{21, 0, placed(123)}, {22, 0, placed(125)}, {12, 3, placed(10)}};
    rules.classes[1].kit = {{30, 0, placed(131)}, {23, 0, placed(123)}, {14, 1, placed(-1)}};
    rules.classes[1].removed_items = {21};
    rules.classes[2].kit = {{31, 0, placed(131)}, {15, 200, placed(2)}};
    rules.classes[4].kit = {{32, 0, placed(131)}, {32, 0, placed(132)}, {33, 50, placed(133)}};
    return rules;
}

// A caller and a routine shaped like the game's, which gives the player in ECX the common kit when EDX is 0, and
// otherwise the kit of its class, the byte at 0x2E of the player. Then come the routine that gives an item, the one
// that looks for an item and the one that computes the player's stats. The code can lie at any address.
inline std::vector<std::byte> build_kit_code(const odl::data::CharacterRules& rules, bool steam) {
    Assembler code(0);
    const auto give = [&](const std::vector<odl::data::KitItem>& kit) {
        for (const auto& given : kit) {
            if (steam) {
                code.u8(0x68).u32(static_cast<std::uint32_t>(std::int32_t{given.placement}));
            }
            code.u8(0x68).u32(static_cast<std::uint32_t>(given.amount));
            // MOV EDX, item; MOV ECX, ESI
            code.u8(0xBA).u32(given.item).hex("8B CE").call("gives");
        }
    };
    code.call("kit").hex("C3");
    // PUSH ESI; MOV ESI, ECX; TEST EDX, EDX; JNE
    code.label("kit").hex("56  8B F1  85 D2  0F 85").relative("classes");
    give(rules.kit);
    code.hex("5E C3");
    // MOVSX EAX, BYTE [ESI + 0x2E]
    code.label("classes").hex("0F BE 46 2E");
    for (std::size_t number = 0; number < rules.classes.size(); ++number) {
        const auto& each = rules.classes[number];
        if (each.kit.empty()) {
            continue;
        }
        const auto next = "after class " + std::to_string(number);
        // CMP EAX, number; JNE
        code.hex("83 F8").u8(static_cast<std::uint8_t>(number)).hex("0F 85").relative(next);
        for (const auto item : each.removed_items) {
            code.u8(0xBA).u32(item).hex("8B CE").call("looks");
        }
        give(each.kit);
        code.jump("counted").label(next);
    }
    code.label("counted").hex("8B CE").call("counts").hex("5E C3");
    code.label("gives").hex(steam ? "C2 08 00" : "C2 04 00");
    code.label("looks").hex("31 C0 C3");
    code.label("counts").hex("C3");
    return code.build();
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
    numbers(rules.female_affinities);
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
        data.i16(number).i16(number).i16(0).i16(skill.is_class_only ? 1 : 0).i16(static_cast<std::int16_t>(group - 1));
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
            numbers(each.min_attributes);
        }
        for (std::size_t number = 0; number < rules.classes.size(); ++number) {
            for (const auto& required : rules.classes[number].min_skills) {
                data.i32(static_cast<std::int32_t>(number)).i32(required.skill).i32(required.level);
            }
        }
        data.fill(12, 0);

        start_table();
        for (const auto& skill : rules.skills) {
            data.i32(skill.description);
        }
        start_table();
        for (const auto& each : rules.classes) {
            data.i32(each.description);
        }
    }
    data.fill(16, 0xEE);
    code.u8(0xC3);
    if (!rules.kit.empty()) {
        const auto kit = build_kit_code(rules, steam);
        code.bytes.insert(code.bytes.end(), kit.begin(), kit.end());
    }
    return {code.bytes, data.bytes};
}
