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
    const bool steam = record.size() == ItemTable::steam_record_size;
    if (!steam && record.size() != ItemTable::dvd_record_size) {
        throw FormatError("item table: unknown record layout");
    }
    ByteReader reader(record);
    // Offsets are those of the DVD record. The Steam record has six more bytes after
    // 0x5A, which move everything behind them.
    const auto seek = [&reader, steam](std::size_t dvd_offset) {
        reader.seek(dvd_offset + (steam && dvd_offset > 0x5A ? 6 : 0));
    };
    const auto u16 = [&reader] { return reader.read<std::uint16_t>(); };
    const auto i16 = [&reader] { return reader.read<std::int16_t>(); };
    const auto u32 = [&reader] { return reader.read<std::uint32_t>(); };

    ItemRecord item;
    seek(0x20);
    item.category = u16();
    item.kind = u16();
    item.stance = u16();
    item.small_icon = u16();
    item.icon = u16();
    item.worn_icon = u16();
    item.world_model = u16();
    item.body_variant = u16();
    item.weight = reader.read<float>();
    item.use_effect = u32();
    item.use_parameter = u16();
    item.durability = u16();
    item.value = u32();
    item.pickup_text = u32();
    item.identify_level = u16();
    item.invoke = u16();
    item.skill = u16();
    item.flags = u32();
    item.reach = u32();
    seek(0x56);
    item.range = u32();
    if (steam) {
        item.use_time_ms = u32();
        item.cooldown_ms = u32();
    } else {
        item.use_time_ms = u16();
    }
    seek(0x5C);
    item.strike_effect = u16();
    item.charge_type = u16();
    item.sound_class = u16();
    item.quantity = u32();
    item.charges_per_use = u32();
    item.armour = i16();
    item.required_skill_level = u16();
    item.required_strength = u16();
    seek(0x72);
    item.ammunition_kind = u16();
    item.projectile_item = u16();
    seek(0x7A);
    item.damage = {u32(), u32(), u32()};
    seek(0x8A);
    for (auto& hit : item.hit_effects) {
        hit.effect = u16();
        hit.chance = u16();
        hit.strength = u16();
    }
    item.blade_shape = u16();
    item.level = u16();
    item.armour_bonus = i16();
    item.strike_bonus = i16();
    item.parry_bonus = i16();
    item.damage_bonus_percent = i16();
    item.attack_delay = i16();
    item.influence_bonus = i16();
    for (auto& resistance : item.resistances) {
        resistance = reader.read<std::uint8_t>();
    }
    item.regeneration = reader.read<float>();
    seek(0xC0);
    item.recharge_interval = reader.read<float>();
    item.pickup_trigger = u16();
    item.effective_against = u16();
    if (steam) {
        reader.seek(0xCE);
        item.quality = u16();
        item.lowest_rolled_quality = u16();
        reader.seek(0xE6);
        item.mana_cost = u16();
        item.critical_bonus = i16();
        item.power_bonus = i16();
    }
    return item;
}

} // namespace odl::data
