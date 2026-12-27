#pragma once

#include "engine/formats/image.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// The colours of a font: the same 256 in 32 rows from dark to full, as RGB565. Text is drawn with the last row.
struct FontPalette {
    static constexpr std::size_t row_count = 32;
    static constexpr std::size_t colours_per_row = 256;
    static constexpr std::size_t drawn_row = row_count - 1;

    std::vector<std::uint16_t> colours;

    // A .p16 file.
    static FontPalette parse(std::span<const std::byte> data);
    // What the game makes of DEEP6.PAL for a font without a .p16.
    static FontPalette shades_of(std::span<const std::byte> deep6_pal);

    std::span<const std::uint16_t> row(std::size_t index) const;
};

// DAKFNTnn.FNT and D6FNT49.FNT: a glyph for each character code.
struct BitmapFont {
    enum class Kind : std::uint16_t {
        Mask = 0,    // a pixel is drawn in the colour of the text
        Indexed = 1, // a pixel is an index into the drawn row of the palette
    };
    // In both kinds a pixel of 0 is never drawn, and one of 0xFF is the outline, drawn only on request.
    static constexpr std::uint8_t outline = 0xFF;
    static constexpr std::size_t sheet_columns = 16;

    struct Glyph {
        std::uint16_t width = 0;
        // Rows top to bottom, `width` bytes each.
        std::vector<std::uint8_t> pixels;
    };

    std::uint16_t cell_width = 0;
    std::uint16_t height = 0;
    Kind kind = Kind::Mask;
    // Added to the width of a glyph to get to the next one.
    std::int16_t spacing = 0;
    std::vector<Glyph> glyphs;

    static BitmapFont parse(std::span<const std::byte> data);

    // Every glyph at the top left of its cell, `sheet_columns` to a row. The outline is black, and a pixel of
    // the Mask kind white.
    Image sheet(const FontPalette& palette) const;
};

// Fonts/DLII_Fontnn.FNT of the Steam release: one image of all the glyphs.
struct AtlasFont {
    struct Glyph {
        std::uint8_t character = 0;
        std::uint32_t x = 0;
        std::uint32_t y = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        // How many rows the top of the glyph is above the line that text is drawn at.
        std::int32_t ascent = 0;
    };

    Image atlas;
    std::vector<Glyph> glyphs;

    static AtlasFont parse(std::span<const std::byte> data);
};

} // namespace odl::formats
