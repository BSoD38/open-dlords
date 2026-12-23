#include "engine/data/sprite_kind_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'K'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

// A name and an extension, so that the file stays inside the folder it is looked up in.
bool valid_file(std::string_view name) {
    const auto usable = [](std::string_view part) {
        return !part.empty() && std::all_of(part.begin(), part.end(), [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        });
    };
    const auto dot = name.find('.');
    return name.size() <= SpriteKindTable::max_file_length && dot != std::string_view::npos &&
           usable(name.substr(0, dot)) && usable(name.substr(dot + 1));
}

void require_whole(const SpriteKindTable& table) {
    if (table.kinds.size() > SpriteKindTable::max_kinds) {
        throw FormatError("sprite kinds: too many kinds");
    }
    if (!std::all_of(table.kinds.begin(), table.kinds.end(), SpriteKindTable::valid_kind)) {
        throw FormatError("sprite kinds: a kind that makes no sense");
    }
}

} // namespace

const SpriteKind& SpriteKindTable::kind(std::size_t number) const {
    if (number >= kinds.size()) {
        throw FormatError("sprite kinds: no such kind");
    }
    return kinds[number];
}

bool SpriteKindTable::valid_kind(const SpriteKind& kind) {
    return valid_file(kind.file) && std::isfinite(kind.size) && kind.size > 0.0F && std::isfinite(kind.sway) &&
           kind.sway >= 0.0F;
}

SpriteKindTable SpriteKindTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SpriteKindTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "sprite kinds");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_kinds) {
        throw FormatError("sprite kinds: too many kinds");
    }
    table.kinds.resize(count);
    for (auto& kind : table.kinds) {
        const auto name = reader.read_bytes(reader.read<std::uint8_t>());
        kind.file.resize(name.size());
        std::transform(name.begin(), name.end(), kind.file.begin(), [](std::byte b) { return static_cast<char>(b); });
        kind.size = reader.read<float>();
        kind.sway = reader.read<float>();
    }
    if (!reader.at_end()) {
        throw FormatError("sprite kinds: more data than the kinds take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> SpriteKindTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, kinds.size(), 4);
    for (const auto& kind : kinds) {
        append(file, kind.file.size(), 1);
        for (const char c : kind.file) {
            file.push_back(static_cast<std::byte>(c));
        }
        append(file, std::bit_cast<std::uint32_t>(kind.size), 4);
        append(file, std::bit_cast<std::uint32_t>(kind.sway), 4);
    }
    return file;
}

} // namespace odl::data
