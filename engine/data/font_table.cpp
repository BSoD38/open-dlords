#include "engine/data/font_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/model_table.h"

#include <algorithm>
#include <ranges>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'F'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

bool valid_path(std::string_view path) {
    return !path.empty() && std::ranges::all_of(std::views::split(path, '/'), [](auto&& part) {
        return ModelTable::valid_file(std::string_view(part.begin(), part.end()));
    });
}

void require_whole(const FontTable& table) {
    if (table.atlas_fonts.size() > FontTable::max_atlas_fonts) {
        throw FormatError("fonts: too many atlas fonts");
    }
    const auto& fonts = table.atlas_fonts;
    const bool in_order = std::ranges::adjacent_find(fonts, std::ranges::greater_equal{},
                                                     &FontTable::AtlasFont::number) == fonts.end();
    if (!in_order || (!fonts.empty() && fonts.back().number >= FontTable::max_atlas_fonts)) {
        throw FormatError("fonts: the atlas fonts are not in the order of their numbers");
    }
    if (!std::ranges::all_of(fonts, valid_path, &FontTable::AtlasFont::file)) {
        throw FormatError("fonts: a file name that makes no sense");
    }
}

} // namespace

const FontTable::AtlasFont* FontTable::atlas_font(std::size_t number) const {
    const auto found = std::ranges::find(atlas_fonts, number, &AtlasFont::number);
    return found == atlas_fonts.end() ? nullptr : &*found;
}

FontTable FontTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    FontTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "fonts");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_atlas_fonts) {
        throw FormatError("fonts: too many atlas fonts");
    }
    table.atlas_fonts.resize(count);
    for (auto& font : table.atlas_fonts) {
        font.number = reader.read<std::uint8_t>();
        font.file = read_text(reader);
        font.spacing = reader.read<std::int8_t>();
        font.space_width = reader.read<std::uint8_t>();
        const auto filtered = reader.read<std::uint8_t>();
        if (filtered > 1) {
            throw FormatError("fonts: an atlas font that is neither filtered nor not");
        }
        font.filtered = filtered == 1;
    }
    if (!reader.at_end()) {
        throw FormatError("fonts: more data than the fonts take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> FontTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, atlas_fonts.size(), 4);
    for (const auto& font : atlas_fonts) {
        append(file, font.number, 1);
        append_text(file, font.file);
        append(file, static_cast<std::uint8_t>(font.spacing), 1);
        append(file, font.space_width, 1);
        append(file, font.filtered ? 1 : 0, 1);
    }
    return file;
}

} // namespace odl::data
