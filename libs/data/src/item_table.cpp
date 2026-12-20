#include "odl/data/item_table.h"

#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <array>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr std::array magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'I'}};
// Raise whenever the file layout or what the importer writes into it changes.
constexpr std::uint32_t format_version = 1;

void append(std::vector<std::byte>& bytes, std::uint64_t value, int width) {
    for (int i = 0; i < width; ++i) {
        bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
    }
}

} // namespace

std::span<const std::byte> ItemTable::record(std::size_t number) const {
    if (number < 1 || number > count) {
        throw FormatError("item table: no such item");
    }
    return std::span(records).subspan((number - 1) * record_size, record_size);
}

ItemTable ItemTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    const auto file_magic = reader.read_bytes(magic.size());
    if (!std::equal(file_magic.begin(), file_magic.end(), magic.begin())) {
        throw FormatError("item table: not an imported item table");
    }
    if (reader.read<std::uint32_t>() != format_version) {
        throw FormatError("item table: written by a different version of the importer");
    }

    ItemTable table;
    table.source.size = reader.read<std::uint64_t>();
    table.source.hash = reader.read<std::uint64_t>();
    table.record_size = reader.read<std::uint32_t>();
    table.count = reader.read<std::uint32_t>();
    if (table.record_size == 0 || reader.remaining() / table.record_size != table.count ||
        reader.remaining() % table.record_size != 0) {
        throw FormatError("item table: file size does not match the item count");
    }
    const auto records = reader.read_bytes(reader.remaining());
    table.records.assign(records.begin(), records.end());
    return table;
}

std::vector<std::byte> ItemTable::serialize() const {
    std::vector<std::byte> file(magic.begin(), magic.end());
    append(file, format_version, 4);
    append(file, source.size, 8);
    append(file, source.hash, 8);
    append(file, record_size, 4);
    append(file, count, 4);
    file.insert(file.end(), records.begin(), records.end());
    return file;
}

ItemRecord ItemRecord::parse(std::span<const std::byte> record) {
    if (record.size() != ItemTable::dvd_record_size && record.size() != ItemTable::steam_record_size) {
        throw FormatError("item table: unknown record layout");
    }
    ByteReader reader(record);
    ItemRecord item;
    reader.seek(0x20);
    item.category = reader.read<std::uint16_t>();
    item.kind = reader.read<std::uint16_t>();
    reader.seek(0x2C);
    item.exists = reader.read<std::uint16_t>() != 0;
    reader.seek(0x3C);
    item.value = reader.read<std::uint32_t>();
    reader.seek(0x4A);
    item.flags = reader.read<std::uint32_t>();
    return item;
}

} // namespace odl::data
