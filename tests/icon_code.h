#pragma once

#include "character_rules_data.h"
#include "x86_assembly.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

struct TestIcons {
    std::vector<std::string_view> items;
    std::vector<std::string_view> classes;
    std::vector<std::string_view> skills;
    std::vector<std::string_view> heraldries;
    // A name in colour and one in grey for each.
    std::vector<std::string_view> small_icons;
};

struct TestIconCode {
    // What the loop over the items compares its offset into the table with, if not four times the number of names.
    std::optional<std::uint32_t> compared_with;
    bool names_the_table = true;
    // A second loop, over a second table of the same names.
    bool loads_a_second_table = false;
    // How far the names of the grey small icons are from those in colour, in bytes of the table.
    std::uint32_t grey_after = 4;
};

inline TestIcons test_icons() {
    return {{"icon_tin_cup.bmp", "Salt&Pepper.BMP", "icon_rope_coil.bmp", "icon_tin_cup.bmp"},
            {"class_baker", "class_tinker", "class_nothing"},
            {"skill_kneading", "skill_whistling", "skill_soldering", "skill_nothing"},
            {"crest_oven", "crest_kettle"},
            {"small_unknown_clr", "small_unknown_clr", "small_broth_clr", "small_broth_bw"}};
}

// Builds test code and data. The code has a loop like the game's for each kind of icon: it builds the path of each
// icon from its name in a table of pointers, has the icon loaded and keeps it. The data is the patterns of the
// paths, the names and the tables, each followed by a pointer to a text that cannot be the name of a file.
inline TestTables build_icon_code(std::uint32_t code_address, std::uint32_t data_address, const TestIcons& icons,
                                  const TestIconCode& shape = {}) {
    ByteBuilder data;
    const auto here = [&] { return data_address + static_cast<std::uint32_t>(data.bytes.size()); };
    const auto text = [&](std::string_view value) {
        const auto at = here();
        data.c_string(value).pad_to((data.bytes.size() + 3) / 4 * 4);
        return at;
    };
    const auto no_file = text("a warden");
    const auto table_of = [&](const std::vector<std::string_view>& names) {
        std::vector<std::uint32_t> places;
        for (const auto name : names) {
            places.push_back(text(name));
        }
        places.push_back(no_file);
        const auto at = here();
        for (const auto place : places) {
            data.u32(place);
        }
        return at;
    };
    const auto kept_at = data_address + 0x800;

    Assembler code(code_address);
    const auto jump_back_to = [&](std::uint32_t next) {
        const auto after_the_jump = code.here() + 2;
        code.hex("7C").u8(static_cast<std::uint8_t>(next - after_the_jump)); // JL next
    };
    const auto load = [&](std::uint32_t pattern) {
        code.hex("8D 44 24 18 52 68").u32(pattern); // LEA EAX, [ESP + 0x18]; PUSH EDX; PUSH pattern
        code.hex("50").call("stub").hex("83 C4 0C"); // PUSH EAX; CALL the formatter; ADD ESP, 12
        code.hex("8D 4C 24 18").call("stub"); // LEA ECX, [ESP + 0x18]; CALL the loader
    };
    const auto loop_by_offset = [&](std::uint32_t pattern, std::uint32_t table, std::uint32_t size) {
        code.hex("33 F6"); // XOR ESI, ESI
        const auto next = code.here();
        code.hex("8B 96").u32(table); // MOV EDX, [ESI + table]
        load(pattern);
        code.hex("89 86").u32(kept_at); // MOV [ESI + the loaded icons], EAX
        code.hex("83 C6 04 81 FE").u32(size); // ADD ESI, 4; CMP ESI, size
        jump_back_to(next);
    };
    // The last icon has no grey one.
    const auto loop_by_address = [&](std::uint32_t pattern, std::uint32_t grey, std::uint32_t table,
                                     std::uint32_t end) {
        code.hex("BF").u32(kept_at).hex("BE").u32(table); // MOV EDI, the loaded icons; MOV ESI, table
        const auto next = code.here();
        code.hex("8B 16"); // MOV EDX, [ESI]
        load(pattern);
        code.hex("89 47 FC 81 FE").u32(end - 4); // MOV [EDI - 4], EAX; CMP ESI, the last
        code.hex("89 1F 74").u8(30).hex("8B 16"); // MOV [EDI], EBX; JE past the grey icon; MOV EDX, [ESI]
        load(grey);
        code.hex("83 C6 04 83 C7 08 81 FE").u32(end); // ADD ESI, 4; ADD EDI, 8; CMP ESI, end
        jump_back_to(next);
    };
    const auto loop_over_pairs = [&](std::uint32_t pattern, std::uint32_t table, std::uint32_t size) {
        code.hex("33 F6"); // XOR ESI, ESI
        const auto next = code.here();
        code.hex("8B 96").u32(table); // MOV EDX, [ESI + table]
        load(pattern);
        code.hex("89 86").u32(kept_at); // MOV [ESI + the loaded icons], EAX
        code.hex("8B 96").u32(table + shape.grey_after); // MOV EDX, [ESI + the grey names]
        load(pattern);
        code.hex("89 86").u32(kept_at + 4); // MOV [ESI + the loaded icons + 4], EAX
        code.hex("83 C6 08 81 FE").u32(size); // ADD ESI, 8; CMP ESI, size
        jump_back_to(next);
    };
    const auto end_of = [](std::uint32_t table, const std::vector<std::string_view>& names) {
        return table + static_cast<std::uint32_t>(4 * names.size());
    };

    if (!icons.heraldries.empty()) {
        loop_by_offset(text("interface/heraldry/%s.bmp"), table_of(icons.heraldries), end_of(0, icons.heraldries));
    }
    if (!icons.classes.empty()) {
        const auto table = table_of(icons.classes);
        loop_by_address(text("interface/ClassIcons/%s.bmp"), text("interface/ClassIcons/%s_bw.bmp"), table,
                        end_of(table, icons.classes));
    }
    if (!icons.skills.empty()) {
        const auto table = table_of(icons.skills);
        loop_by_address(text("interface/skills/%s.bmp"), text("interface/skills/%s_bw.bmp"), table,
                        end_of(table, icons.skills));
    }
    if (!icons.small_icons.empty()) {
        loop_over_pairs(text("interface/spellicons/%s.bmp"), table_of(icons.small_icons), end_of(0, icons.small_icons));
    }
    const auto pattern = text("interface/icons/%s");
    for (int loop = 0; loop < (shape.loads_a_second_table ? 2 : 1); ++loop) {
        const auto table = table_of(icons.items);
        loop_by_offset(pattern, shape.names_the_table ? table : no_file,
                       shape.compared_with.value_or(end_of(0, icons.items)));
    }
    code.hex("C3").label("stub").hex("C3");
    return {code.build(), data.bytes};
}
