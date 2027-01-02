#include "engine/data/item_table.h"

#include "engine/data/imported_file.h"

#include <concepts>
#include <functional>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'I'}};
// Raise whenever `each_field` or the meaning of a field changes.
constexpr std::uint32_t format_version = 2;

// The fields of a record in file order, for reading and writing alike.
template <typename Record, typename Field>
void each_field(Record& item, Field&& field) {
    field(item.category);
    field(item.kind);
    field(item.flags);
    field(item.attack_flags);

    field(item.value);
    field(item.weight);
    field(item.quantity);
    field(item.charges_per_use);
    field(item.recharge_seconds);
    field(item.durability);
    field(item.identify_level);

    field(item.stance);
    field(item.small_icon);
    field(item.icon);
    field(item.worn_icon);
    field(item.world_model);
    field(item.body_variant);
    field(item.sound_class);
    field(item.blade_shape);

    field(item.pickup_text);
    field(item.pickup_trigger);

    field(item.skill);
    field(item.required_skill_level);
    field(item.required_strength);
    field(item.level);

    field(item.invoke);
    field(item.use_effect);
    field(item.use_parameter);
    field(item.use_time_ms);
    field(item.cooldown_ms);
    field(item.mana_cost);

    field(item.reach);
    field(item.medium_range);
    field(item.range);
    field(item.damage.count);
    field(item.damage.sides);
    field(item.damage.base);
    for (auto& hit : item.hit_effects) {
        field(hit.effect);
        field(hit.chance);
        field(hit.strength);
    }
    field(item.strike_effect);
    field(item.charge_type);
    field(item.ammunition_kind);
    field(item.projectile_item);
    field(item.accuracy);
    field(item.effective_against);

    field(item.armour);
    field(item.armour_bonus);
    field(item.strike_bonus);
    field(item.parry_bonus);
    field(item.damage_bonus_percent);
    field(item.attack_delay);
    field(item.influence_bonus);
    field(item.critical_bonus);
    field(item.power_bonus);
    for (auto& resistance : item.resistances) {
        field(resistance);
    }
    field(item.regeneration_seconds);

    field(item.quality);
    field(item.min_rolled_quality);
}

struct FieldWriter {
    std::vector<std::byte>& bytes;

    void operator()(std::integral auto value) const { append(bytes, static_cast<std::uint64_t>(value), sizeof(value)); }
    void operator()(float value) const { append_float(bytes, value); }
};

struct FieldReader {
    ByteReader& reader;

    template <typename T>
    void operator()(T& value) const {
        value = reader.read<T>();
    }
};

std::size_t encoded_record_size() {
    std::vector<std::byte> bytes;
    const ItemRecord blank;
    each_field(blank, FieldWriter{bytes});
    return bytes.size();
}

} // namespace

const ItemRecord& ItemTable::item(std::size_t number) const {
    if (number < 1 || number > items.size()) {
        throw FormatError("item table: no such item");
    }
    return items[number - 1];
}

std::size_t ItemTable::number_of(const ItemRecord& item) const {
    const std::less<const ItemRecord*> is_before;
    const auto* first = items.data();
    const bool is_in_table = !items.empty() && !is_before(&item, first) && is_before(&item, first + items.size());
    return is_in_table ? static_cast<std::size_t>(&item - first) + 1 : 0;
}

ItemTable ItemTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    ItemTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "item table");
    const std::size_t record_size = reader.read<std::uint32_t>();
    const std::size_t count = reader.read<std::uint32_t>();
    if (record_size != encoded_record_size()) {
        throw FormatError("item table: unexpected record size");
    }
    if (reader.remaining() / record_size != count || reader.remaining() % record_size != 0) {
        throw FormatError("item table: file size does not match the item count");
    }
    table.items.resize(count);
    for (auto& item : table.items) {
        each_field(item, FieldReader{reader});
    }
    return table;
}

std::vector<std::byte> ItemTable::serialize() const {
    auto file = start_imported_file(magic, format_version, source);
    append(file, encoded_record_size(), 4);
    append(file, items.size(), 4);
    for (const auto& item : items) {
        each_field(item, FieldWriter{file});
    }
    return file;
}

} // namespace odl::data
