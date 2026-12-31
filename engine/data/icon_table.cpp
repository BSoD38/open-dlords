#include "engine/data/icon_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'O'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

void require_valid(const IconTable& table) {
    if (table.item_icons.size() > IconTable::max_item_icons) {
        throw FormatError("icons: too many icons of items");
    }
    if (!std::ranges::all_of(table.item_icons, IconTable::valid_file)) {
        throw FormatError("icons: a file name that makes no sense");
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

IconTable IconTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    IconTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "icons");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_item_icons) {
        throw FormatError("icons: too many icons of items");
    }
    table.item_icons.resize(count);
    for (auto& icon : table.item_icons) {
        icon = read_text(reader);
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
    append(file, item_icons.size(), 4);
    for (const auto& icon : item_icons) {
        append_text(file, icon);
    }
    return file;
}

} // namespace odl::data
