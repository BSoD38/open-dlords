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

    SourceId source;
    // In the order of their numbers. Empty for the Collector's Edition, which has no atlas fonts.
    std::vector<AtlasFont> atlas_fonts;

    // Null for a number that the game loads no font for.
    const AtlasFont* atlas_font(std::size_t number) const;

    static FontTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
