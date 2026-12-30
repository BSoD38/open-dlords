#pragma once

#include "x86_assembly.h"

#include "engine/data/font_table.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the test routine gives the loader for an atlas font.
struct TestAtlasFont {
    // As the game names it, with a backslash after the folder. Its two digits are the number of the font.
    std::string_view file;
    std::int32_t spacing = 0;
    std::uint32_t space_width = 0;
    std::uint32_t filtered = 0;
    // The entry that the routine keeps the loaded font in, if not that of its number.
    std::optional<std::uint32_t> kept_under;
};

struct TestFontCode {
    // Bytes of arguments that the loader takes off the stack.
    std::uint8_t loader_stack_bytes = 8;
};

// In the order in which the routine loads them, which is not that of their numbers.
inline std::vector<TestAtlasFont> test_atlas_fonts() {
    return {{"Fonts\\DLII_Font40.FNT", -1, 9, 1, {}},
            {"Fonts\\DLII_Font12.FNT", -128, 255, 0, {}},
            {"Fonts\\DLII_Font05.FNT", -7, 4, 1, {}}};
}

inline std::vector<odl::data::FontTable::AtlasFont> test_font_table() {
    return {{5, "Fonts/DLII_Font05.FNT", -7, 4, true},
            {12, "Fonts/DLII_Font12.FNT", -128, 255, false},
            {40, "Fonts/DLII_Font40.FNT", -1, 9, true}};
}

// Builds test code: a caller; a routine like the game's, which gives a loader the file of each atlas font with its
// numbers, keeps what the loader returns in a table of four-byte entries at `table`, and then calls something
// else; the loader; and the names of the files. `table` has to be in memory of the image.
inline std::vector<std::byte> build_font_code(std::uint32_t address, std::uint32_t table,
                                              const std::vector<TestAtlasFont>& fonts, const TestFontCode& shape = {}) {
    Assembler code(address);
    code.call("fonts").hex("C3").hex("CC CC CC CC CC CC CC CC CC CC");

    code.label("fonts");
    for (std::size_t i = 0; i < fonts.size(); ++i) {
        const auto& font = fonts[i];
        const auto digits = font.file.substr(font.file.size() - 6, 2);
        const auto number = static_cast<std::uint32_t>((digits[0] - '0') * 10 + (digits[1] - '0'));
        // PUSH filtered; PUSH spacing; MOV EDX, space width; MOV ECX, file; CALL loader; MOV [entry], EAX
        code.hex("68").u32(font.filtered).hex("68").u32(static_cast<std::uint32_t>(font.spacing));
        code.hex("BA").u32(font.space_width).hex("B9").absolute("file" + std::to_string(i));
        code.call("loader").hex("A3").u32(table + 4 * font.kept_under.value_or(number));
    }
    code.call("other").hex("C3");

    // RET n
    code.label("loader").hex("C2").u8(shape.loader_stack_bytes).u8(0);
    code.label("other").hex("C3");
    for (std::size_t i = 0; i < fonts.size(); ++i) {
        code.u8(0).label("file" + std::to_string(i));
        for (const char c : fonts[i].file) {
            code.u8(static_cast<std::uint8_t>(c));
        }
    }
    code.u8(0);
    return code.build();
}
