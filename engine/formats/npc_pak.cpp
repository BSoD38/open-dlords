#include "engine/formats/npc_pak.h"

#include "engine/formats/byte_reader.h"

#include <cstdint>

namespace odl::formats {

namespace {

// u32 count, then one record per string starting with its u32 offset.
std::vector<std::string> parse_string_list(std::span<const std::byte> data, std::size_t record_size) {
    std::vector<std::string> strings;
    if (data.empty()) {
        return strings;
    }
    ByteReader reader(data);
    const auto count = reader.read<std::uint32_t>();
    if (count > reader.remaining() / record_size) {
        throw FormatError("npc pak: string count exceeds slot size");
    }
    strings.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        reader.seek(4 + i * record_size);
        const auto offset = reader.read<std::uint32_t>();
        if (offset > data.size()) {
            throw FormatError("npc pak: string offset outside slot");
        }
        strings.push_back(c_string(data.subspan(offset)));
    }
    return strings;
}

} // namespace

NpcPak NpcPak::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    // There is no count field: the first slot's data starts right after the table.
    const auto table_size = reader.read<std::uint32_t>();
    if (table_size < 8 || table_size % 8 != 0 || table_size > data.size()) {
        throw FormatError("npc pak: bad table size");
    }
    reader.seek(0);

    NpcPak pak;
    pak.slots.reserve(table_size / 8);
    for (std::uint32_t i = 0; i < table_size / 8; ++i) {
        const auto offset = reader.read<std::uint32_t>();
        const auto size = reader.read<std::uint32_t>();
        const auto blob = reader.slice(offset, size);
        pak.slots.emplace_back(blob.begin(), blob.end());
    }
    return pak;
}

// Slot 0 holds the global keywords. The rest is three equal blocks (bytecode,
// messages, keywords); script n sits at index n + 1 of each block.
std::size_t NpcPak::script_capacity() const {
    const std::size_t block = slots.empty() ? 0 : (slots.size() - 1) / 3;
    return block < 2 ? 0 : block - 2;
}

std::span<const std::byte> NpcPak::bytecode(std::size_t script) const {
    return slots.at(script + 1);
}

std::vector<std::string> NpcPak::messages(std::size_t script) const {
    return parse_string_list(slots.at((slots.size() - 1) / 3 + script + 1), 4);
}

std::vector<std::string> NpcPak::keywords(std::size_t script) const {
    return parse_string_list(slots.at((slots.size() - 1) / 3 * 2 + script + 1), 4);
}

std::vector<std::string> NpcPak::global_keywords() const {
    // Each record carries a fifth byte after the offset; it is 3 in every shipped file.
    return parse_string_list(slots.at(0), 5);
}

} // namespace odl::formats
