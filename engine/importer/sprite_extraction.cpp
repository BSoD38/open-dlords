#include "engine/importer/sprite_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace odl::importer {

using data::SpriteKind;
using data::SpriteKindTable;
using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr std::string_view path_pattern = "sprites/%s";
constexpr std::uint32_t farthest_push_from_entry = 0x100;
constexpr std::uint64_t step_limit = 1'000;

// The one layout of a record that the importer knows, the same in both releases.
constexpr std::uint32_t record_size = 0x60;
constexpr std::size_t name_size = 0x50;
constexpr std::size_t size_offset = 0x58;
constexpr std::size_t sway_offset = 0x5C;

// The file name that the routine at `entry` formats into `pattern` for a kind, if that is
// the first call it makes.
std::optional<std::uint32_t> name_of_kind(const PeImage& image, std::uint32_t entry, std::uint32_t pattern,
                                          std::uint32_t kind) {
    try {
        X86Machine machine(image);
        std::optional<std::uint32_t> name;
        machine.replace_calls([&](X86Machine& m, std::uint32_t) {
            // The formatter takes a buffer, the pattern and the name.
            const auto stack = m.reg(X86Machine::ESP);
            if (m.read_u32(stack + 4) == pattern) {
                name = m.read_u32(stack + 8);
            }
            m.stop();
            return true;
        });
        machine.set_reg(X86Machine::ECX, kind);
        machine.call(entry, step_limit);
        return name;
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

std::optional<std::uint32_t> table_named_by(const PeImage& image, std::uint32_t entry, std::uint32_t pattern) {
    const auto first = name_of_kind(image, entry, pattern, 0);
    const auto second = name_of_kind(image, entry, pattern, 1);
    const auto third = name_of_kind(image, entry, pattern, 2);
    const bool evenly_spaced = first && second && third && *second > *first && *third - *second == *second - *first;
    if (!evenly_spaced) {
        return std::nullopt;
    }
    if (*second - *first != record_size) {
        throw FormatError("sprite kinds: records of a size the importer does not know");
    }
    return first;
}

std::optional<SpriteKind> kind_from(std::span<const std::byte> record) {
    const auto name = record.first(name_size);
    const auto end = std::find(name.begin(), name.end(), std::byte{0});
    if (!std::all_of(end, name.end(), [](std::byte b) { return b == std::byte{0}; })) {
        return std::nullopt;
    }
    SpriteKind kind;
    kind.file.resize(static_cast<std::size_t>(end - name.begin()));
    std::transform(name.begin(), end, kind.file.begin(), [](std::byte b) { return static_cast<char>(b); });
    ByteReader reader(record);
    reader.seek(size_offset);
    kind.size = reader.read<float>();
    reader.seek(sway_offset);
    kind.sway = reader.read<float>();
    return SpriteKindTable::valid_kind(kind) ? std::optional(kind) : std::nullopt;
}

SpriteKindTable table_at(const PeImage& image, std::uint32_t address) {
    // The game reads the two numbers of a kind straight from the table, by their address
    // in record 0 and the kind's offset.
    if (!code_mentions(image, address + size_offset) || !code_mentions(image, address + sway_offset)) {
        throw FormatError("sprite kinds: the game reads the records in a way the importer does not know");
    }
    const X86Machine memory(image);
    SpriteKindTable table;
    for (;; address += record_size) {
        const auto record = memory.read(address, record_size);
        if (record.front() == std::byte{0}) {
            break;
        }
        const auto kind = kind_from(record);
        if (!kind || table.kinds.size() == SpriteKindTable::max_kinds) {
            throw FormatError("sprite kinds: a record the importer cannot make sense of");
        }
        table.kinds.push_back(*kind);
    }
    if (table.kinds.empty()) {
        throw FormatError("sprite kinds: the table is empty");
    }
    return table;
}

} // namespace

SpriteKindTable extract_sprite_kinds(const PeImage& image) {
    const auto patterns = find_text(image, path_pattern);
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto pattern : patterns) {
            for (const auto push : pushes_of(image, section, pattern)) {
                for (const auto entry : call_targets_up_to(image, section, push)) {
                    if (push - entry > farthest_push_from_entry) {
                        break;
                    }
                    if (const auto table = table_named_by(image, entry, pattern)) {
                        return table_at(image, *table);
                    }
                }
            }
        }
    }
    throw FormatError("sprite kinds: no routine in the executable builds the path of a sprite's texture");
}

} // namespace odl::importer
