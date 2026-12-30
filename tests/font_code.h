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
};

// In the order in which the routine loads them, which is not that of their numbers.
inline std::vector<TestAtlasFont> test_atlas_fonts() {
    return {{"Fonts\\DLII_Font40.FNT", -1, 9, 1, {}},
            {"Fonts\\DLII_Font12.FNT", -128, 255, 0, {}},
            {"Fonts\\DLII_Font05.FNT", -7, 4, 1, {}}};
}

// In the order in which the routine loads them, which is not that of their slots.
inline std::vector<TestBitmapFont> test_bitmap_fonts() {
    return {{"DAKFNT11.FNT", "DAKFNT11.P16", 6, {}},
            {"SMALL.FNT", "", 2, {}},
            {"SLIM.FNT", "", 3, {}},
            {"TALL.FNT", "TALL.P16", 0, {}}};
}

inline odl::data::FontTable test_font_table() {
    odl::data::FontTable table;
    table.atlas_fonts = {{5, "Fonts/DLII_Font05.FNT", -7, 4, true},
                         {12, "Fonts/DLII_Font12.FNT", -128, 255, false},
                         {40, "Fonts/DLII_Font40.FNT", -1, 9, true}};
    table.bitmap_fonts = {{0, "TALL.FNT", "TALL.P16"},
                          {2, "SMALL.FNT", ""},
                          {3, "SLIM.FNT", ""},
                          {6, "DAKFNT11.FNT", "DAKFNT11.P16"}};
    return table;
}

// Builds test code: a caller; a routine like the game's; the loaders; and the names of the files. The routine
// gives a loader the file of each atlas font with its numbers and keeps what the loader returns in a table of
// four-byte entries at `tables`. It then loads each bitmap font, keeps it in a second table 0x200 further,
// gives a second loader its palette with its slot, and has a third routine make a colour of it. `tables` has to
// be in memory of the image.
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
            // PUSH 64; PUSH 160; PUSH 0; MOV EDX, 5; MOV ECX, slot; CALL colour
            code.hex("6A 40  68 A0 00 00 00  6A 00  BA 05 00 00 00  B9").u32(font.slot.value_or(0)).call("colour");
        }
    }
    code.hex("C3");

    // RET 8, RET and RET 12
    code.label("atlas_loader").hex("C2 08 00");
    code.label("bitmap_loader").hex("C3");
    code.label("palette_loader").hex("C3");
    code.label("colour").hex("C2 0C 00");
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
