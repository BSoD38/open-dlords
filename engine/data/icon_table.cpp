#include "engine/data/icon_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <array>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'O'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 3;

// The lists of names in the order of the file.
constexpr std::array lists{&IconTable::item_icons,     &IconTable::class_icons, &IconTable::skill_icons,
                           &IconTable::heraldry_icons, &IconTable::small_icons, &IconTable::grey_small_icons};

void require_valid(const IconTable& table) {
    for (const auto list : lists) {
        if ((table.*list).size() > IconTable::max_icons) {
            throw FormatError("icons: too many icons");
        }
        if (!std::ranges::all_of(table.*list, IconTable::valid_file)) {
            throw FormatError("icons: a file name that makes no sense");
        }
    }
    if (table.small_icons.size() != table.grey_small_icons.size()) {
        throw FormatError("icons: a small icon that is not there in both colours");
    }
}

} // namespace

bool IconTable::valid_file(std::string_view name) {
    const bool plain = std::ranges::all_of(name, [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
               c == '&';
    });
    return !name.empty() && name.size() <= max_file_length && plain && name.front() != '.' &&
           name.find("..") == std::string_view::npos;
}

std::string IconTable::bitmap_of(std::string_view folder, std::string_view name, bool grey) {
    return std::string(folder) + '/' + std::string(name) + (grey ? "_bw.bmp" : ".bmp");
}

IconTable IconTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    IconTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "icons");
    for (const auto list : lists) {
        const auto count = reader.read<std::uint32_t>();
        if (count > max_icons) {
            throw FormatError("icons: too many icons");
        }
        (table.*list).resize(count);
        for (auto& icon : table.*list) {
            icon = read_text(reader);
        }
    }
    if (!reader.at_end()) {
        throw FormatError("icons: more data than the icons take");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> IconTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    for (const auto list : lists) {
        append(file, (this->*list).size(), 4);
        for (const auto& icon : this->*list) {
            append_text(file, icon);
        }
    }
    return file;
}

} // namespace odl::data
