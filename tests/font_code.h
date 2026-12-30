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

struct TestBitmapFont {
    std::string_view file;
    // Empty for a font that the routine gives no palette.
    std::string_view palette;
    // The entry that the routine keeps the loaded font in. Without one, the routine does not keep it.
    std::optional<std::uint32_t> slot;
    // The slot that the routine names with the palette, if not that entry.
    std::optional<std::uint32_t> palette_slot;
    // The first of the colours that the routine makes for the font. Without one, it makes none.
    std::optional<std::uint16_t> first_colour;
};

// The colours that the test routine makes from a first one: each is one less than the colour before it.
inline std::vector<std::uint16_t> test_colours_from(std::uint16_t first) {
    std::vector<std::uint16_t> colours(odl::data::FontTable::made_colours);
    for (std::size_t i = 0; i < colours.size(); ++i) {
        colours[i] = static_cast<std::uint16_t>(first - i);
    }
    return colours;
}

// In the order in which the routine loads them, which is not that of their numbers.
inline std::vector<TestAtlasFont> test_atlas_fonts() {
    return {{"Fonts\\DLII_Font40.FNT", -1, 9, 1, {}},
            {"Fonts\\DLII_Font12.FNT", -128, 255, 0, {}},
            {"Fonts\\DLII_Font05.FNT", -7, 4, 1, {}}};
}

// In the order in which the routine loads them, which is not that of their slots.
inline std::vector<TestBitmapFont> test_bitmap_fonts() {
    return {{"DAKFNT11.FNT", "DAKFNT11.P16", 6, {}, 0x8410},
            {"SMALL.FNT", "", 2, {}, {}},
            {"SLIM.FNT", "", 3, {}, 0x0100},
            {"TALL.FNT", "TALL.P16", 0, {}, {}}};
}

inline odl::data::FontTable test_font_table() {
    odl::data::FontTable table;
    table.atlas_fonts = {{5, "Fonts/DLII_Font05.FNT", -7, 4, true},
                         {12, "Fonts/DLII_Font12.FNT", -128, 255, false},
                         {40, "Fonts/DLII_Font40.FNT", -1, 9, true}};
    table.bitmap_fonts = {{0, "TALL.FNT", "TALL.P16", {}},
                          {2, "SMALL.FNT", "", {}},
                          {3, "SLIM.FNT", "", test_colours_from(0x0100)},
                          {6, "DAKFNT11.FNT", "DAKFNT11.P16", test_colours_from(0x8410)}};
    return table;
}

// Builds test code: a caller; a routine like the game's; the loaders; and the names of the files. The routine
// gives a loader the file of each atlas font with its numbers and keeps what the loader returns in a table of
// four-byte entries at `tables`. It then loads each bitmap font, keeps it in a second table 0x200 further,
// gives a second loader its palette with its slot, and has a third routine make the colours of the font in the
// drawn row of the palette, whose address a font holds at 0x12. `tables` has to be in memory of the image.
inline std::vector<std::byte> build_font_code(std::uint32_t address, std::uint32_t tables,
                                              const std::vector<TestAtlasFont>& atlases,
                                              const std::vector<TestBitmapFont>& bitmaps) {
    Assembler code(address);
    code.call("fonts").hex("C3").hex("CC CC CC CC CC CC CC CC CC CC");
    const auto text = [&](const std::string& label, std::string_view characters) {
        code.u8(0).label(label);
        for (const char c : characters) {
            code.u8(static_cast<std::uint8_t>(c));
        }
    };

    code.label("fonts");
    for (std::size_t i = 0; i < atlases.size(); ++i) {
        const auto& font = atlases[i];
        const auto digits = font.file.substr(font.file.size() - 6, 2);
        const auto number = static_cast<std::uint32_t>((digits[0] - '0') * 10 + (digits[1] - '0'));
        // PUSH filtered; PUSH spacing; MOV EDX, space width; MOV ECX, file; CALL loader; MOV [entry], EAX
        code.hex("68").u32(font.filtered).hex("68").u32(static_cast<std::uint32_t>(font.spacing));
        code.hex("BA").u32(font.space_width).hex("B9").absolute("atlas" + std::to_string(i));
        code.call("atlas_loader").hex("A3").u32(tables + 4 * font.kept_under.value_or(number));
    }
    for (std::size_t i = 0; i < bitmaps.size(); ++i) {
        const auto& font = bitmaps[i];
        // MOV ECX, file; CALL loader
        code.hex("B9").absolute("bitmap" + std::to_string(i)).call("bitmap_loader");
        if (!font.palette.empty()) {
            // MOV EDX, palette; MOV ECX, slot
            code.hex("BA").absolute("palette" + std::to_string(i));
            code.hex("B9").u32(font.palette_slot.value_or(font.slot.value_or(0)));
        }
        if (font.slot) {
            // MOV [entry], EAX
            code.hex("A3").u32(tables + 0x200 + 4 * *font.slot);
        }
        if (!font.palette.empty()) {
            code.call("palette_loader");
        }
        if (font.first_colour) {
            // MOV EDX, first colour; MOV ECX, slot; CALL colours
            code.hex("BA").u32(*font.first_colour).hex("B9").u32(font.slot.value_or(0)).call("colours");
        }
    }
    code.hex("C3");

    // RET 8 and RET
    code.label("atlas_loader").hex("C2 08 00");
    code.label("bitmap_loader").hex("C3");
    code.label("palette_loader").hex("C3");
    // MOV EAX, [fonts + ECX * 4]; MOV EAX, [EAX + 0x12]; ADD EAX, entry 1 of the drawn row; MOV ECX, 64
    code.label("colours").hex("8B 04 8D").u32(tables + 0x200).hex("8B 40 12  05 02 3E 00 00  B9 40 00 00 00");
    // MOV [EAX], DX; ADD EAX, 2; DEC EDX; DEC ECX; JNZ to the MOV; RET
    code.hex("66 89 10  83 C0 02  4A  49  75 F6  C3");
    for (std::size_t i = 0; i < atlases.size(); ++i) {
        text("atlas" + std::to_string(i), atlases[i].file);
    }
    for (std::size_t i = 0; i < bitmaps.size(); ++i) {
        text("bitmap" + std::to_string(i), bitmaps[i].file);
        text("palette" + std::to_string(i), bitmaps[i].palette);
    }
    code.u8(0);
    return code.build();
}
