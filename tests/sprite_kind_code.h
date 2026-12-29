#pragma once

#include "x86_assembly.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct TestSpriteKind {
    std::string_view file;
    float size = 0;
    float sway = 0;
    // Bytes after the name's terminator inside the name's field.
    std::string_view after_name = {};
};

struct TestSpriteCode {
    // The record size is 32 times this.
    std::uint8_t record_multiplier = 3;
    bool formats_first = true;
    bool reads_size = true;
    bool reads_sway = true;
};

inline std::vector<TestSpriteKind> test_sprite_kinds() {
    return {{"REED_A.AL8", 900.0F, 0.5F}, {"MOSS_64.BMP", 4.5F, 1.0F}, {"THISTLE.AL8", 1280.0F, 0.25F}};
}

// Builds test code: a caller; a routine like the game's, which puts the file name of the kind in ECX into a path; a
// routine that reads the size and the sway of a kind; then the format string of the path and the table of kinds,
// which a record without a name ends.
inline std::vector<std::byte> build_sprite_code(std::uint32_t address, const std::vector<TestSpriteKind>& kinds,
                                                const TestSpriteCode& shape = {}) {
    constexpr std::size_t record_size = 0x60;
    constexpr std::size_t name_size = 0x50;
    Assembler code(address);
    code.call("path").hex("C3").hex("CC CC");

    code.label("path").hex("53  83 EC 40  8B C1  C1 E0 05");
    // LEA EAX, [EAX + EAX * (multiplier - 1)]
    code.hex("8D 04").u8(shape.record_multiplier == 3 ? 0x40 : 0x00);
    if (!shape.formats_first) {
        code.call("other");
    }
    code.hex("05").absolute("table").hex("50  68").absolute("pattern").hex("8D 54 24 08  52");
    code.call("format").hex("83 C4 4C  5B  C3");
    code.label("format").hex("C3");
    code.label("other").hex("C3");

    code.label("reader").hex("8B C1  C1 E0 05  8D 04 40");
    code.hex("D9 80").absolute("table", shape.reads_size ? 0x58 : 0x48);
    code.hex("D8 88").absolute("table", shape.reads_sway ? 0x5C : 0x4C);
    code.hex("C3  00 00 00");

    code.label("pattern");
    for (const char c : std::string_view("sprites/%s")) {
        code.u8(static_cast<std::uint8_t>(c));
    }
    code.hex("00 00");

    code.label("table");
    const auto zeros = [&code](std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) {
            code.u8(0);
        }
    };
    for (const auto& kind : kinds) {
        for (const char c : kind.file) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        code.u8(0);
        for (const char c : kind.after_name) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        zeros(name_size - kind.file.size() - 1 - kind.after_name.size());
        code.hex("01 00 FF FF 00 00 00 00");
        code.u32(std::bit_cast<std::uint32_t>(kind.size)).u32(std::bit_cast<std::uint32_t>(kind.sway));
    }
    zeros(record_size);
    return code.build();
}
