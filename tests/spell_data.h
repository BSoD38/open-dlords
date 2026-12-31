#pragma once

#include "byte_builder.h"
#include "character_rules_data.h"

#include "engine/data/spell_table.h"

#include <cstddef>
#include <cstdint>
#include <vector>

inline odl::data::SpellTable test_spells(bool steam = false) {
    using namespace odl::data;
    SpellTable table;
    for (std::uint16_t row = 0; row < 40; ++row) {
        Spell spell;
        spell.number = static_cast<std::uint16_t>(row % 2 == 0 ? 60 - row : row);
        spell.school = static_cast<SpellSchool>(row / 8);
        spell.level = static_cast<std::uint8_t>(1 + row % 8 / 2);
        spell.place = static_cast<std::uint8_t>(row % 2);
        spell.purpose = row % 5 == 0 ? Spell::Summons : row % 3 == 0 ? Spell::Helps : Spell::Attacks;
        spell.aims_at_an_enemy = spell.purpose == Spell::Attacks;
        spell.needs_a_clear_way = row % 7 == 0;
        spell.cast_time_ms = static_cast<std::uint16_t>(700 + 50 * row);
        spell.learned_at_level = steam ? static_cast<std::uint8_t>(row / 2) : std::uint8_t{0};
        spell.caster_action = static_cast<std::int16_t>(row == 11 ? -1 : 30 + row);
        table.spells.push_back(spell);
    }
    for (std::uint16_t row = 0; row < 10; ++row) {
        const auto kind = static_cast<std::uint8_t>(3 * row);
        SpellRecipe reagents{table.spells[20 + row].number, static_cast<std::uint16_t>(400 + row), {}};
        reagents.parts = steam ? std::vector<SpellRecipe::Part>{{kind, static_cast<std::uint16_t>(5 + row)}}
                               : std::vector<SpellRecipe::Part>{{kind, 100}, {1, 100}, {kind, 100}};
        table.reagents.push_back(reagents);
        if (!steam) {
            table.stones.push_back(
                {table.spells[30 + row % 9].number, static_cast<std::uint16_t>(500 + row), {{2, 300}, {kind, 150}}});
        }
    }
    return table;
}

inline TestTables build_spells(std::uint32_t data_address, const odl::data::SpellTable& table, bool steam = false) {
    using odl::data::SpellRecipe;
    ByteBuilder data;
    ByteBuilder code;
    const auto start_table = [&] {
        data.fill(4, 0xEE);
        // MOV EAX, address
        code.u8(0xB8).u32(data_address + static_cast<std::uint32_t>(data.bytes.size()));
    };
    const auto recipes = [&](const std::vector<SpellRecipe>& rows, std::size_t part_size, auto write_part) {
        for (const auto& row : rows) {
            data.i32(row.spell).i32(row.item);
            for (std::size_t part = 0; part < SpellRecipe::most_parts; ++part) {
                if (part < row.parts.size()) {
                    write_part(row.parts[part]);
                } else {
                    data.fill(part_size, 0xFF);
                }
            }
        }
        data.i32(-1);
    };

    start_table();
    for (const auto& spell : table.spells) {
        data.u16(spell.number).u16(static_cast<std::uint16_t>(spell.school)).fill(32, 0);
        if (steam) {
            data.u16(0);
        }
        data.u16(spell.level).u16(spell.place).u16(spell.cast_time_ms);
        if (steam) {
            data.u16(spell.learned_at_level);
        }
        data.u16(spell.aims_at_an_enemy ? 1 : 0).u16(spell.needs_a_clear_way ? 3 : 2).u16(spell.purpose);
        data.i16(spell.caster_action).u16(0);
    }

    start_table();
    if (steam) {
        recipes(table.reagents, 2, [&](const SpellRecipe::Part& part) {
            data.u8(part.kind).u8(static_cast<std::uint8_t>(part.amount));
        });
    } else {
        recipes(table.reagents, 1, [&](const SpellRecipe::Part& part) { data.u8(part.kind); });
        start_table();
        recipes(table.stones, 4, [&](const SpellRecipe::Part& part) { data.u16(part.kind).u16(part.amount); });
    }
    data.fill(4, 0xEE);
    code.u8(0xC3);
    return {code.bytes, data.bytes};
}
