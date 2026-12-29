#pragma once

#include "x86_assembly.h"

#include "engine/data/encounter_table.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

struct TestEncounterCode {
    bool reads_water_tables = true;
    bool asks_for_quiet_boxes = true;
    // Reads the cell order from the second cell on, as the Steam release does.
    bool reads_order_from_second_cell = false;
    // The fourth field of the first level record: whether the record applies only inside its own box.
    std::uint32_t first_level_boxed = 0;
};

inline odl::data::EncounterTable test_encounters() {
    odl::data::EncounterTable table;
    for (std::size_t i = 0; i < table.cell_order.size(); ++i) {
        table.cell_order[i] = static_cast<std::uint8_t>((i * 7 + 3) % table.cell_order.size());
    }
    table.quiet_boxes = {{0, std::nullopt, {10.0F, -4.0F, 20.0F}, {12.5F, 4.0F, 26.0F}},
                         {7, 2, {-3.0F, 0.0F, -8.0F}, {5.0F, 6.0F, -1.0F}}};
    table.empty_boxes = {{7, 1, {1.0F, -1.0F, 2.0F}, {3.0F, 1.0F, 4.0F}}};
    table.overworld.fill(1);
    table.overworld[0] = 2;
    table.overworld[17] = 0;
    table.overworld[255] = 2;
    table.levels = {{0, std::nullopt, 1}, {7, std::nullopt, 0}, {7, 2, 2}, {7, 3, 1}};
    table.tables.resize(3);
    for (std::size_t row = 0; row < odl::data::EncounterTable::rows; ++row) {
        const auto first = static_cast<std::uint16_t>(100 + 10 * row);
        table.tables[1][row] = {first, static_cast<std::uint16_t>(first + 1), static_cast<std::uint16_t>(first + 2)};
        table.tables[2][row] = {static_cast<std::uint16_t>(first + 100), 0, static_cast<std::uint16_t>(first + 101)};
    }
    for (std::size_t number = 0; number < table.water_tables.size(); ++number) {
        for (auto& row : table.water_tables[number]) {
            row = {static_cast<std::uint16_t>(300 + number), static_cast<std::uint16_t>(310 + number), 320};
        }
    }
    return table;
}

// A routine shaped like the game's that decides on an encounter, the one it calls to make the creatures, the three
// that those two call about a position, and after them the tables as the game lays them out.
inline std::vector<std::byte> build_encounter_code(std::uint32_t address, const odl::data::EncounterTable& table,
                                                   const TestEncounterCode& shape = {}) {
    Assembler code(address);
    code.call("decide").hex("C3").hex("CC CC");

    code.label("decide");
    if (shape.asks_for_quiet_boxes) {
        code.call("quiet");
    }
    code.call("maker").hex("C3");

    code.label("maker").call("empty").call("place");
    // MOV EBX, [EAX * 4 + order]
    code.hex("8B 1C 85").absolute("order", shape.reads_order_from_second_cell ? 4 : 0);
    // MOVSX EDX, WORD [EAX * 2 + water]
    if (shape.reads_water_tables) {
        code.hex("0F BF 14 45").absolute("water");
    }
    // MOVSX EAX, WORD [EAX * 2 + land]
    code.hex("0F BF 04 45").absolute("land").hex("C3");

    // CMP DWORD [boxes], -1
    code.label("quiet").hex("83 3D").absolute("quiet_boxes").hex("FF C3");
    code.label("empty").hex("83 3D").absolute("empty_boxes").hex("FF C3");
    // MOV EAX, [EAX * 4 + blocks]; MOV EAX, [levels]
    code.label("place").hex("8B 04 85").absolute("blocks").hex("A1").absolute("levels").hex("C3  CC CC CC");

    const auto place = [&code](std::uint8_t segment, std::optional<std::uint8_t> level) {
        code.u32(segment).u32(level ? *level : 0xFFFFFFFF);
    };
    const auto boxes = [&](const std::vector<odl::data::EncounterBox>& list) {
        for (const auto& box : list) {
            place(box.segment, box.level);
            for (const float number : {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z}) {
                code.u32(std::bit_cast<std::uint32_t>(number));
            }
        }
        code.u32(0xFFFFFFFF);
    };
    const auto rows = [&code](const auto& monsters) {
        for (const auto& row : monsters) {
            for (const auto monster : row) {
                code.u8(static_cast<std::uint8_t>(monster & 0xFF)).u8(static_cast<std::uint8_t>(monster >> 8));
            }
        }
    };

    code.label("order");
    for (const auto cell : table.cell_order) {
        code.u32(cell);
    }
    code.u32(0);
    code.label("quiet_boxes");
    boxes(table.quiet_boxes);
    code.label("empty_boxes");
    boxes(table.empty_boxes);
    code.label("blocks");
    for (const auto block : table.overworld) {
        code.u32(block);
    }
    code.label("levels");
    for (std::size_t i = 0; i < table.levels.size(); ++i) {
        place(table.levels[i].segment, table.levels[i].level);
        code.u32(table.levels[i].table).u32(i == 0 ? shape.first_level_boxed : 0);
        for (int number = 0; number < 6; ++number) {
            code.u32(0);
        }
    }
    code.u32(0xFFFFFFFF);
    code.label("land");
    for (const auto& monsters : table.tables) {
        rows(monsters);
    }
    code.label("water");
    for (const auto& monsters : table.water_tables) {
        rows(monsters);
    }
    return code.build();
}
