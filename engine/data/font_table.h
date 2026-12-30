#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// What the game's program gives its fonts, which their files do not hold. The importer takes it from the game
// executable.
struct FontTable {
    static constexpr std::string_view file_name = "fonts.odl";
    static constexpr std::size_t max_atlas_fonts = 100;
    static constexpr std::size_t max_bitmap_fonts = 32;
    // The program can put colours of its own in this many entries of the drawn row of a palette, from this
    // entry on.
    static constexpr std::size_t made_colours = 64;
    static constexpr std::size_t first_made_colour = 1;

    // An atlas font of the Steam version. Lengths are in pixels of the font.
    struct AtlasFont {
        // The number that the game draws a text in this font with: the two digits in the name of its file.
        std::uint8_t number = 0;
        // From the folder of the game, with `/` between its parts.
        std::string file;
        // Added to the width of a glyph to get to the next one.
        std::int8_t spacing = 0;
        // How far a space moves the pen.
        std::uint8_t space_width = 0;
        // Whether the font is filtered when it is drawn at its own size.
        bool filtered = false;

        bool operator==(const AtlasFont&) const = default;
    };

    // A bitmap font, which both versions have. Its files are in the folder of the game.
    struct BitmapFont {
        // The number that the game draws a text in this font with.
        std::uint8_t slot = 0;
        std::string file;
        // The file of its palette. Empty for a font that has the shades of DEEP6.PAL.
        std::string palette;
        // The `made_colours` colours, as RGB565, that the program puts in the drawn row of the palette. Empty
        // for a font that is drawn in the colours of its palette.
        std::vector<std::uint16_t> colours;

        bool operator==(const BitmapFont&) const = default;
    };

    SourceId source;
    // In the order of their numbers. Empty for the Collector's Edition, which has no atlas fonts.
    std::vector<AtlasFont> atlas_fonts;
    // In the order of their slots.
    std::vector<BitmapFont> bitmap_fonts;

    // Null for a number that the game loads no font for.
    const AtlasFont* atlas_font(std::size_t number) const;
    // Null for a slot that the game leaves empty.
    const BitmapFont* bitmap_font(std::size_t slot) const;

    static FontTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
