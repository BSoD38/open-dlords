#include "engine/formats/string_table.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>

namespace odl::formats {

StringTable StringTable::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    const auto count = reader.read<std::uint32_t>();
    if (count > reader.remaining() / 8) {
        throw FormatError("string table: entry count exceeds file size");
    }

    std::vector<std::uint32_t> offsets(count);
    StringTable table;
    table.entries.resize(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        table.entries[i].id = reader.read<std::uint32_t>();
        offsets[i] = reader.read<std::uint32_t>();
    }

    const auto strings_start = reader.position();
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t end = i + 1 < count ? offsets[i + 1] : data.size();
        if (offsets[i] < strings_start || end < offsets[i]) {
            throw FormatError("string table: offsets are not ascending");
        }
        table.entries[i].text = c_string(reader.slice(offsets[i], end - offsets[i]));
    }
    return table;
}

const std::string* StringTable::find(std::uint32_t id) const {
    const auto it = std::lower_bound(entries.begin(), entries.end(), id,
                                     [](const Entry& entry, std::uint32_t wanted) { return entry.id < wanted; });
    return it != entries.end() && it->id == id ? &it->text : nullptr;
}

} // namespace odl::formats
