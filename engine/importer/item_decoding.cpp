#include "engine/importer/item_decoding.h"

#include "engine/formats/byte_reader.h"

namespace odl::importer {

using data::ItemRecord;
using formats::ByteReader;
using formats::FormatError;

ItemRecord decode_item_record(std::span<const std::byte> record) {
    const bool steam = record.size() == steam_item_record_size;
    if (!steam && record.size() != collectors_item_record_size) {
        throw FormatError("item table: unknown record layout");
    }
    ByteReader reader(record);
    // Offsets are those of the Collector's Edition record. The Steam record has six more
    // bytes after 0x5A, which move everything behind them.
    const auto seek = [&reader, steam](std::size_t offset) { reader.seek(offset + (steam && offset > 0x5A ? 6 : 0)); };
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
    item.medium_range = u32();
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
    item.accuracy = u16();
    seek(0x7A);
    item.damage = {u32(), u32(), u32()};
    item.attack_flags = u32();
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
    item.regeneration_seconds = reader.read<float>();
    seek(0xC0);
    item.recharge_seconds = reader.read<float>();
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

data::ItemTable decode_item_table(const RawItemTable& raw) {
    data::ItemTable table;
    table.items.reserve(raw.count);
    for (std::size_t number = 1; number <= raw.count; ++number) {
        table.items.push_back(decode_item_record(raw.record(number)));
    }
    return table;
}

} // namespace odl::importer
