#include "engine/importer/font_extraction.h"

#include "engine/data/model_table.h"
#include "engine/formats/byte_reader.h"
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
constexpr std::size_t longest_file = 64;
// The loader of an atlas font takes the spacing of the font and whether it is filtered on the stack.
constexpr std::uint32_t atlas_loader_stack_bytes = 8;
constexpr std::uint64_t step_limit = 100'000;
// What the stand-ins for the loaders return: for an atlas font the first of them plus the number of the font,
// for a bitmap font the first of them plus how many bitmap fonts the routine loaded before it. No number that
// the routine handles otherwise is in these ranges.
constexpr std::uint32_t first_atlas_font = 0x7F000000;
constexpr std::uint32_t first_bitmap_font = 0x7E000000;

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
    std::optional<std::uint32_t> kept_at;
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
                                                 const std::map<std::uint32_t, std::uint32_t>& kept_at) {
    std::ranges::sort(loads, {}, &AtlasLoad::number);
    std::vector<FontTable::AtlasFont> fonts;
    for (const auto& load : loads) {
        if (!fonts.empty() && fonts.back().number == load.number) {
            throw FormatError("fonts: the game loads two atlas fonts of one number");
        }
        // The text routines take the number of a font and look it up in a table of four-byte entries.
        const auto kept = kept_at.find(load.number);
        if (kept == kept_at.end() ||
            kept->second - 4 * load.number != kept_at.begin()->second - 4 * kept_at.begin()->first) {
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
        if (!load.kept_at) {
            throw FormatError(not_by_slot);
        }
        if (load.palette_slot) {
            const auto start = *load.kept_at - 4 * *load.palette_slot;
            if (table && *table != start) {
                throw FormatError(not_by_slot);
            }
            table = start;
        }
    }
    std::vector<FontTable::BitmapFont> fonts;
    for (const auto& load : loads) {
        const auto offset = table ? *load.kept_at - *table : std::numeric_limits<std::uint32_t>::max();
        if (offset % 4 != 0 || offset / 4 >= FontTable::max_bitmap_fonts) {
            throw FormatError(not_by_slot);
        }
        fonts.push_back({static_cast<std::uint8_t>(offset / 4), load.file, load.palette});
    }
    std::ranges::sort(fonts, {}, &FontTable::BitmapFont::slot);
    if (std::ranges::adjacent_find(fonts, {}, &FontTable::BitmapFont::slot) != fonts.end()) {
        throw FormatError("fonts: the game loads two bitmap fonts into one slot");
    }
    return fonts;
}

// Nothing if the routine loads no bitmap font.
std::optional<FontTable> fonts_loaded_by(Code& code, std::uint32_t entry) {
    X86Machine machine(code.image());
    std::vector<AtlasLoad> atlases;
    std::map<std::uint32_t, std::uint32_t> atlases_kept_at;
    std::vector<BitmapLoad> bitmaps;
    std::optional<std::size_t> last_kept;
    machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
        const auto stack = m.reg(X86Machine::ESP);
        const auto release = code.stack_release_of(target);
        const auto first = m.text(m.reg(X86Machine::ECX), longest_file);
        const auto second = m.text(m.reg(X86Machine::EDX), longest_file);
        const auto number = first ? number_of(*first) : std::nullopt;
        std::uint32_t result = 0;
        if (number && release == atlas_loader_stack_bytes) {
            atlases.push_back({*number, *first, static_cast<std::int32_t>(m.read_u32(stack)),
                               m.reg(X86Machine::EDX), m.read_u32(stack + 4)});
            result = first_atlas_font + *number;
        } else if (release == 0 && is_file(first, ".fnt")) {
            result = first_bitmap_font + static_cast<std::uint32_t>(bitmaps.size());
            bitmaps.push_back({*first, {}, {}, {}});
        } else if (release == 0 && is_file(second, ".p16") && last_kept) {
            // The routine gives a font its palette once it has kept the font.
            bitmaps[*last_kept].palette = *second;
            bitmaps[*last_kept].palette_slot = m.reg(X86Machine::ECX);
        }
        // Whatever else the routine calls makes the colours of a font, which are not read here.
        m.set_reg(X86Machine::ESP, stack + release);
        m.set_reg(X86Machine::EAX, result);
        m.set_reg(X86Machine::ECX, 0);
        m.set_reg(X86Machine::EDX, 0);
        return true;
    });
    machine.watch_stores([&](std::uint32_t address, std::uint32_t value) {
        if (value >= first_atlas_font && value - first_atlas_font < FontTable::max_atlas_fonts) {
            atlases_kept_at[value - first_atlas_font] = address;
        } else if (value >= first_bitmap_font && value - first_bitmap_font < bitmaps.size()) {
            last_kept = value - first_bitmap_font;
            bitmaps[*last_kept].kept_at = address;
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
    FontTable table;
    table.atlas_fonts = atlas_fonts_of(std::move(atlases), atlases_kept_at);
    table.bitmap_fonts = bitmap_fonts_of(bitmaps);
    return table;
}

} // namespace

FontTable extract_fonts(const PeImage& image) {
    Code code(image);
    for (const auto routine : code.routines_saying(one_bitmap_font)) {
        if (auto table = fonts_loaded_by(code, routine)) {
            return *table;
        }
    }
    throw FormatError("fonts: no routine in the executable loads the bitmap fonts");
}

} // namespace odl::importer
