#include "engine/importer/font_extraction.h"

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

constexpr std::string_view one_atlas_font = "Fonts\\DLII_Font05.FNT";
constexpr std::size_t longest_file = 64;
// The loader takes the spacing of the font and whether it is filtered on the stack.
constexpr std::uint32_t loader_stack_bytes = 8;
constexpr std::uint64_t step_limit = 100'000;
// What the stand-in for the loader returns for font 0, and that plus the number for another font. No number that
// the routine handles otherwise is in this range.
constexpr std::uint32_t first_loaded = 0x7F000000;

struct Load {
    std::uint8_t number = 0;
    std::string file;
    std::int32_t spacing = 0;
    std::uint32_t space_width = 0;
    std::uint32_t filtered = 0;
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

std::vector<FontTable::AtlasFont> atlas_fonts_loaded_by(Code& code, std::uint32_t entry) {
    X86Machine machine(code.image());
    std::vector<Load> loads;
    std::optional<std::uint32_t> loader;
    // Where the routine keeps what the loader returned, by the number of the font.
    std::map<std::uint32_t, std::uint32_t> kept_at;
    machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
        const auto stack = m.reg(X86Machine::ESP);
        const auto release = code.stack_release_of(target);
        const auto file = m.text(m.reg(X86Machine::ECX), longest_file);
        const auto number = file ? number_of(*file) : std::nullopt;
        const bool loads_a_font = number && release == loader_stack_bytes && (!loader || target == *loader);
        if (loads_a_font) {
            loader = target;
            loads.push_back({*number, *file, static_cast<std::int32_t>(m.read_u32(stack)),
                             m.reg(X86Machine::EDX), m.read_u32(stack + 4)});
        } else if (!loads.empty()) {
            // The routine loads the atlas fonts one after the other.
            m.stop();
            return true;
        }
        m.set_reg(X86Machine::ESP, stack + release);
        m.set_reg(X86Machine::EAX, loads_a_font ? first_loaded + *number : 0);
        m.set_reg(X86Machine::ECX, 0);
        m.set_reg(X86Machine::EDX, 0);
        return true;
    });
    machine.watch_stores([&](std::uint32_t address, std::uint32_t value) {
        if (value >= first_loaded && value < first_loaded + FontTable::max_atlas_fonts) {
            kept_at[value - first_loaded] = address;
        }
    });
    try {
        machine.call(entry, step_limit);
    } catch (const FormatError&) {
        if (loads.empty()) {
            return {};
        }
        throw;
    }

    std::ranges::sort(loads, {}, &Load::number);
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

} // namespace

FontTable extract_fonts(const PeImage& image) {
    Code code(image);
    FontTable table;
    for (const auto routine : code.routines_saying(one_atlas_font)) {
        table.atlas_fonts = atlas_fonts_loaded_by(code, routine);
        if (!table.atlas_fonts.empty()) {
            break;
        }
    }
    return table;
}

} // namespace odl::importer
