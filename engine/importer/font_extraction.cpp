#include "engine/importer/font_extraction.h"

#include "engine/data/model_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/font.h"
#include "engine/formats/text.h"
#include "engine/importer/code.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::importer {

using data::FontTable;
using formats::FormatError;

namespace {

// A file that both versions give the loader in the instruction just before the call.
constexpr std::string_view one_bitmap_font = "DAKFNT11.FNT";
constexpr std::size_t max_font_file_name = 64;
// The loader of an atlas font takes the spacing of the font and whether it is filtered on the stack.
constexpr std::uint32_t atlas_loader_stack_bytes = 8;
constexpr std::uint64_t step_limit = 1'000'000;
// What the stand-in for the loader of an atlas font returns: this plus the number of the font. No number that
// the routine handles otherwise is in that range.
constexpr std::uint32_t first_atlas_font = 0x7F000000;
// The stand-in for the loader of a bitmap font returns the address of a stand-in for the font: memory of
// `stand_in_bytes` that holds the address of a palette where both versions keep it (1.5C 0045fff0, steam
// 004764c0), and that palette. The routines of the game that make colours run on it.
constexpr std::uint32_t first_bitmap_font = 0x7E000000;
constexpr std::uint32_t stand_in_bytes = 0x8000;
constexpr std::uint32_t palette_field = 0x12;
constexpr std::uint32_t palette_offset = 0x1000;
constexpr std::uint32_t palette_bytes = 2 * formats::FontPalette::row_count * formats::FontPalette::colours_per_row;
// Every colour of a stand-in palette before the routine runs.
constexpr std::uint16_t untouched = 0xF81F;

struct AtlasLoad {
    std::uint8_t number = 0;
    std::string file;
    std::int32_t spacing = 0;
    std::uint32_t space_width = 0;
    std::uint32_t filtered = 0;
};

struct BitmapLoad {
    std::string file;
    std::string palette;
    // The slot that the routine names when it loads the palette.
    std::optional<std::uint32_t> palette_slot;
    // Where the routine keeps what the loader returned.
    std::optional<std::uint32_t> storage;
    std::vector<std::uint16_t> colours;
};

// The two digits before the extension of the file of an atlas font.
std::optional<std::uint8_t> number_of(std::string_view file) {
    constexpr std::string_view stem = "dlii_font";
    constexpr std::string_view extension = ".fnt";
    const auto name = formats::lower(file);
    const auto at = name.find(stem);
    if (at == std::string::npos || name.size() != at + stem.size() + 2 + extension.size() ||
        !name.ends_with(extension)) {
        return std::nullopt;
    }
    const char tens = name[at + stem.size()];
    const char units = name[at + stem.size() + 1];
    if (tens < '0' || tens > '9' || units < '0' || units > '9') {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>((tens - '0') * 10 + (units - '0'));
}

bool is_file(const std::optional<std::string>& text, std::string_view extension) {
    return text && data::ModelTable::valid_file(*text) && formats::lower(*text).ends_with(extension);
}

std::vector<FontTable::AtlasFont> atlas_fonts_of(std::vector<AtlasLoad> loads,
                                                 const std::map<std::uint32_t, std::uint32_t>& storage) {
    std::ranges::sort(loads, {}, &AtlasLoad::number);
    std::vector<FontTable::AtlasFont> fonts;
    for (const auto& load : loads) {
        if (!fonts.empty() && fonts.back().number == load.number) {
            throw FormatError("fonts: the game loads two atlas fonts of one number");
        }
        // The text routines take the number of a font and look it up in a table of four-byte entries.
        const auto kept = storage.find(load.number);
        if (kept == storage.end() ||
            kept->second - 4 * load.number != storage.begin()->second - 4 * storage.begin()->first) {
            throw FormatError("fonts: the game does not keep an atlas font under the number of its file");
        }
        if (load.spacing < std::numeric_limits<std::int8_t>::min() ||
            load.spacing > std::numeric_limits<std::int8_t>::max() ||
            load.space_width > std::numeric_limits<std::uint8_t>::max() || load.filtered > 1) {
            throw FormatError("fonts: the game gives an atlas font numbers that the importer does not know");
        }
        auto path = load.file;
        std::ranges::replace(path, '\\', '/');
        fonts.push_back({load.number, std::move(path), static_cast<std::int8_t>(load.spacing),
                         static_cast<std::uint8_t>(load.space_width), load.filtered == 1});
    }
    return fonts;
}

// The text routines take a slot and look the font up in a table of four-byte entries. The slot that the routine
// names with a palette tells where that table starts.
std::vector<FontTable::BitmapFont> bitmap_fonts_of(const std::vector<BitmapLoad>& loads) {
    const char* not_by_slot = "fonts: the game does not keep its bitmap fonts by their slots in one table";
    std::optional<std::uint32_t> table;
    for (const auto& load : loads) {
        if (!load.storage) {
            throw FormatError(not_by_slot);
        }
        if (load.palette_slot) {
            const auto start = *load.storage - 4 * *load.palette_slot;
            if (table && *table != start) {
                throw FormatError(not_by_slot);
            }
            table = start;
        }
    }
    std::vector<FontTable::BitmapFont> fonts;
    for (const auto& load : loads) {
        const auto offset = table ? *load.storage - *table : std::numeric_limits<std::uint32_t>::max();
        if (offset % 4 != 0 || offset / 4 >= FontTable::max_bitmap_fonts) {
            throw FormatError(not_by_slot);
        }
        fonts.push_back({static_cast<std::uint8_t>(offset / 4), load.file, load.palette, load.colours});
    }
    std::ranges::sort(fonts, {}, &FontTable::BitmapFont::slot);
    if (std::ranges::adjacent_find(fonts, {}, &FontTable::BitmapFont::slot) != fonts.end()) {
        throw FormatError("fonts: the game loads two bitmap fonts into one slot");
    }
    return fonts;
}

std::uint32_t stand_in_of(std::size_t bitmap_font) {
    return first_bitmap_font + stand_in_bytes * static_cast<std::uint32_t>(bitmap_font);
}

// The colours that the routine left in the drawn row of a stand-in palette. Empty if it left the row alone.
std::vector<std::uint16_t> find_made_colours(const X86Machine& machine, std::uint32_t stand_in) {
    using formats::FontPalette;
    const auto entry = FontPalette::drawn_row * FontPalette::colours_per_row + FontTable::first_made_colour;
    const auto bytes = machine.read(stand_in + palette_offset + 2 * static_cast<std::uint32_t>(entry),
                                    2 * FontTable::made_colours);
    formats::ByteReader reader(bytes);
    std::vector<std::uint16_t> colours(FontTable::made_colours);
    for (auto& colour : colours) {
        colour = reader.read<std::uint16_t>();
    }
    const auto left_alone = static_cast<std::size_t>(std::ranges::count(colours, untouched));
    if (left_alone == colours.size()) {
        return {};
    }
    if (left_alone != 0) {
        throw FormatError("fonts: the game makes only some of the colours of a bitmap font");
    }
    return colours;
}

// Nothing if the routine loads no bitmap font.
std::optional<FontTable> find_loaded_fonts(Code& code, std::uint32_t entry) {
    X86Machine machine(code.image());
    std::vector<AtlasLoad> atlases;
    std::map<std::uint32_t, std::uint32_t> atlases_kept_at;
    std::vector<BitmapLoad> bitmaps;
    std::optional<std::size_t> last_kept;
    machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
        const auto stack = m.reg(X86Machine::ESP);
        const auto release = code.stack_release_of(target);
        const auto first = m.text(m.reg(X86Machine::ECX), max_font_file_name);
        const auto second = m.text(m.reg(X86Machine::EDX), max_font_file_name);
        const auto number = first ? number_of(*first) : std::nullopt;
        std::uint32_t result = 0;
        if (number && release == atlas_loader_stack_bytes) {
            atlases.push_back({*number, *first, static_cast<std::int32_t>(m.read_u32(stack)),
                               m.reg(X86Machine::EDX), m.read_u32(stack + 4)});
            result = first_atlas_font + *number;
        } else if (release == 0 && is_file(first, ".fnt")) {
            if (bitmaps.size() == FontTable::max_bitmap_fonts) {
                throw FormatError("fonts: the game loads more bitmap fonts than the importer knows");
            }
            result = stand_in_of(bitmaps.size());
            m.map(result, stand_in_bytes);
            m.write_u32(result + palette_field, result + palette_offset);
            for (std::uint32_t offset = 0; offset < palette_bytes; offset += 4) {
                m.write_u32(result + palette_offset + offset, untouched * 0x10001U);
            }
            bitmaps.push_back({*first, {}, {}, {}, {}});
        } else if (release == 0 && is_file(second, ".p16") && last_kept) {
            // The routine gives a font its palette once it has kept the font.
            bitmaps[*last_kept].palette = *second;
            bitmaps[*last_kept].palette_slot = m.reg(X86Machine::ECX);
        } else {
            // Whatever else the routine calls makes the colours of a font.
            return false;
        }
        m.set_reg(X86Machine::ESP, stack + release);
        m.set_reg(X86Machine::EAX, result);
        m.set_reg(X86Machine::ECX, 0);
        m.set_reg(X86Machine::EDX, 0);
        return true;
    });
    machine.watch_stores([&](std::uint32_t address, std::uint32_t value) {
        if (address >= first_bitmap_font) {
            // A colour, stored in a stand-in palette.
        } else if (value >= first_atlas_font && value - first_atlas_font < FontTable::max_atlas_fonts) {
            atlases_kept_at[value - first_atlas_font] = address;
        } else if (value >= first_bitmap_font && (value - first_bitmap_font) % stand_in_bytes == 0 &&
                   (value - first_bitmap_font) / stand_in_bytes < bitmaps.size()) {
            last_kept = (value - first_bitmap_font) / stand_in_bytes;
            bitmaps[*last_kept].storage = address;
        }
    });
    try {
        machine.call(entry, step_limit);
    } catch (const FormatError&) {
        if (bitmaps.empty()) {
            return std::nullopt;
        }
        throw;
    }
    if (bitmaps.empty()) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < bitmaps.size(); ++i) {
        bitmaps[i].colours = find_made_colours(machine, stand_in_of(i));
    }
    FontTable table;
    table.atlas_fonts = atlas_fonts_of(std::move(atlases), atlases_kept_at);
    table.bitmap_fonts = bitmap_fonts_of(bitmaps);
    return table;
}

} // namespace

FontTable extract_fonts(const PeImage& image) {
    Code code(image);
    for (const auto routine : code.find_text_routines(one_bitmap_font)) {
        if (auto table = find_loaded_fonts(code, routine)) {
            return *table;
        }
    }
    throw FormatError("fonts: no routine in the executable loads the bitmap fonts");
}

} // namespace odl::importer
