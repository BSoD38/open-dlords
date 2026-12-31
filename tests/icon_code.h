#pragma once

#include "character_rules_data.h"
#include "x86_assembly.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

struct TestIconCode {
    // What the loop compares its offset into the table with, if not four times the number of names.
    std::optional<std::uint32_t> compared_with;
    bool names_the_table = true;
    // A second loop, over a second table of the same names.
    bool loads_a_second_table = false;
};

inline std::vector<std::string_view> test_item_icons() {
    return {"icon_tin_cup.bmp", "Salt&Pepper.BMP", "icon_rope_coil.bmp", "icon_tin_cup.bmp"};
}

// Builds test code and data. The code is a loop like the game's: it builds the path of each icon from its name
// in a table of pointers, has the icon loaded and keeps it. The data is the pattern of the path, the names and
// the table, which a pointer to a text that is not the name of a bitmap follows.
inline TestTables build_icon_code(std::uint32_t code_address, std::uint32_t data_address,
                                  const std::vector<std::string_view>& icons, const TestIconCode& shape = {}) {
    ByteBuilder data;
    const auto here = [&] { return data_address + static_cast<std::uint32_t>(data.bytes.size()); };
    const auto text = [&](std::string_view value) {
        const auto at = here();
        data.c_string(value).pad_to((data.bytes.size() + 3) / 4 * 4);
        return at;
    };
    const auto pattern = text("interface/icons/%s");
    std::vector<std::uint32_t> names;
    for (const auto icon : icons) {
        names.push_back(text(icon));
    }
    const auto not_a_bitmap = text("Warden");
    const auto table_of_names = [&] {
        const auto at = here();
        for (const auto name : names) {
            data.u32(name);
        }
        data.u32(not_a_bitmap);
        return at;
    };

    Assembler code(code_address);
    const auto loop_over = [&](std::uint32_t table) {
        code.hex("33 F6"); // XOR ESI, ESI
        const auto next = code.here();
        code.hex("8B 96").u32(shape.names_the_table ? table : not_a_bitmap); // MOV EDX, [ESI + table]
        code.hex("8D 44 24 18 52 68").u32(pattern); // LEA EAX, [ESP + 0x18]; PUSH EDX; PUSH pattern
        code.hex("50").call("stub").hex("83 C4 0C"); // PUSH EAX; CALL the formatter; ADD ESP, 12
        code.hex("8D 4C 24 18").call("stub"); // LEA ECX, [ESP + 0x18]; CALL the loader
        code.hex("89 86").u32(data_address + 0x800); // MOV [ESI + the loaded icons], EAX
        const auto size = static_cast<std::uint32_t>(4 * icons.size());
        code.hex("83 C6 04 81 FE").u32(shape.compared_with.value_or(size)); // ADD ESI, 4; CMP ESI, size
        const auto after_the_jump = code.here() + 2;
        code.hex("7C").u8(static_cast<std::uint8_t>(next - after_the_jump)); // JL next
    };
    loop_over(table_of_names());
    if (shape.loads_a_second_table) {
        loop_over(table_of_names());
    }
    code.hex("C3").label("stub").hex("C3");
    return {code.build(), data.bytes};
}
