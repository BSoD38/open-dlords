#include "byte_builder.h"

#include "odl/data/item_table.h"
#include "odl/data/source_id.h"
#include "odl/formats/byte_reader.h"

#include <doctest/doctest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <vector>

using namespace odl::data;
using odl::formats::FormatError;

TEST_CASE("SourceId tells files apart by size and FNV-1a hash") {
    CHECK(SourceId::of({}).size == 0);
    CHECK(SourceId::of({}).hash == 0xCBF29CE484222325ULL);
    const auto one = ByteBuilder().text("a").bytes;
    CHECK(SourceId::of(one).size == 1);
    CHECK(SourceId::of(one).hash == 0xAF63DC4C8601EC8CULL);
    CHECK(SourceId::of(one) != SourceId::of(ByteBuilder().text("b").bytes));
}

TEST_CASE("ItemTable file") {
    ItemTable table;
    table.source = {1234, 0x1122334455667788ULL};
    table.record_size = ItemTable::dvd_record_size;
    table.count = 2;
    table.records = ByteBuilder().fill(ItemTable::dvd_record_size, 0x11).fill(ItemTable::dvd_record_size, 0x22).bytes;
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers items from 1") {
        const auto loaded = ItemTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.record_size == ItemTable::dvd_record_size);
        CHECK(loaded.count == 2);
        CHECK(loaded.record(1)[0] == std::byte{0x11});
        CHECK(loaded.record(2)[0] == std::byte{0x22});
        CHECK_THROWS_AS(loaded.record(0), FormatError);
        CHECK_THROWS_AS(loaded.record(3), FormatError);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(ItemTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(ItemTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(ItemTable::parse(truncated), FormatError);
        CHECK_THROWS_AS(ItemTable::parse(std::span(file).first(10)), FormatError);
    }
}

namespace {

struct RecordBuilder {
    bool steam;
    std::vector<std::byte> bytes = std::vector<std::byte>(steam ? ItemTable::steam_record_size : ItemTable::dvd_record_size);

    // `dvd_offset` is moved the way the Steam layout moves the fields behind 0x5A.
    RecordBuilder& put(std::size_t dvd_offset, std::uint32_t value, std::size_t width) {
        return put_at(dvd_offset + (steam && dvd_offset > 0x5A ? 6 : 0), value, width);
    }
    RecordBuilder& put_at(std::size_t offset, std::uint32_t value, std::size_t width) {
        for (std::size_t i = 0; i < width; ++i) {
            bytes[offset + i] = static_cast<std::byte>(value >> (8 * i));
        }
        return *this;
    }
    RecordBuilder& put_float(std::size_t dvd_offset, float value) {
        return put(dvd_offset, std::bit_cast<std::uint32_t>(value), 4);
    }
};

std::uint32_t as_u16(int value) {
    return static_cast<std::uint16_t>(value);
}

RecordBuilder bow_record(bool steam) {
    RecordBuilder record{steam};
    record.put(0x20, ItemRecord::Weapon, 2).put(0x22, 2, 2).put(0x24, 5, 2).put(0x26, 9, 2).put(0x28, 300, 2);
    record.put(0x2A, 301, 2).put(0x2C, 190, 2).put(0x2E, 7, 2).put_float(0x30, 1.5F).put(0x34, 6, 4);
    record.put(0x38, 27, 2).put(0x3A, 80, 2).put(0x3C, 4000, 4).put(0x40, 1020, 4).put(0x44, 3, 2);
    record.put(0x46, 2, 2).put(0x48, 10, 2).put(0x4A, 0x04010240, 4).put(0x4E, 1536, 4).put(0x56, 16384, 4);
    record.put(0x5C, 58, 2).put(0x5E, 4, 2).put(0x60, 5, 2).put(0x62, 100, 4).put(0x66, 25, 4);
    record.put(0x6A, as_u16(-3), 2).put(0x6C, 5, 2).put(0x6E, 24, 2).put(0x72, 1, 2).put(0x74, 86, 2);
    record.put(0x7A, 2, 4).put(0x7E, 6, 4).put(0x82, 3, 4);
    record.put(0x8A, 7, 2).put(0x8C, 20, 2).put(0x8E, 3, 2).put(0x9C, 2, 2).put(0x9E, 10, 2);
    record.put(0xA2, 4, 2).put(0xA4, 3, 2).put(0xA6, 2, 2).put(0xA8, 5, 2).put(0xAA, as_u16(-4), 2);
    record.put(0xAC, 10, 2).put(0xAE, as_u16(-50), 2).put(0xB0, 1, 2);
    for (std::uint32_t i = 0; i < 6; ++i) {
        record.put(0xB2 + i, 10 * (i + 1), 1);
    }
    record.put_float(0xB8, 2.0F).put_float(0xC0, 180.0F).put(0xC4, 0x8002, 2).put(0xC6, 0x0004, 2);
    return record;
}

void check_bow(const ItemRecord& item) {
    CHECK(item.exists());
    CHECK(item.category == ItemRecord::Weapon);
    CHECK(item.kind == 2);
    CHECK(item.stance == 5);
    CHECK(item.small_icon == 9);
    CHECK(item.icon == 300);
    CHECK(item.worn_icon == 301);
    CHECK(item.world_model == 190);
    CHECK(item.body_variant == 7);
    CHECK(item.weight == 1.5F);
    CHECK(item.use_effect == 6);
    CHECK(item.use_parameter == 27);
    CHECK(item.durability == 80);
    CHECK(item.value == 4000);
    CHECK(item.pickup_text == 1020);
    CHECK(item.identify_level == 3);
    CHECK(item.invoke == 2);
    CHECK(item.skill == 10);
    CHECK(item.flags == 0x04010240);
    CHECK(item.has(ItemRecord::TwoHanded));
    CHECK(item.has(ItemRecord::EndlessShopStock));
    CHECK(!item.has(ItemRecord::Stackable));
    CHECK(item.reach == 1536);
    CHECK(item.range == 16384);
    CHECK(item.strike_effect == 58);
    CHECK(item.charge_type == 4);
    CHECK(item.sound_class == 5);
    CHECK(item.quantity == 100);
    CHECK(item.charges_per_use == 25);
    CHECK(item.armour == -3);
    CHECK(item.required_skill_level == 5);
    CHECK(item.required_strength == 24);
    CHECK(item.ammunition_kind == 1);
    CHECK(item.projectile_item == 86);
    CHECK(item.damage.count == 2);
    CHECK(item.damage.sides == 6);
    CHECK(item.damage.base == 3);
    CHECK(item.hit_effects[0].effect == 7);
    CHECK(item.hit_effects[0].chance == 20);
    CHECK(item.hit_effects[0].strength == 3);
    CHECK(item.hit_effects[1].effect == 0);
    CHECK(item.hit_effects[3].effect == 2);
    CHECK(item.hit_effects[3].chance == 10);
    CHECK(item.blade_shape == 4);
    CHECK(item.level == 3);
    CHECK(item.armour_bonus == 2);
    CHECK(item.strike_bonus == 5);
    CHECK(item.parry_bonus == -4);
    CHECK(item.damage_bonus_percent == 10);
    CHECK(item.attack_delay == -50);
    CHECK(item.influence_bonus == 1);
    CHECK(item.resistances == std::array<std::uint8_t, 6>{10, 20, 30, 40, 50, 60});
    CHECK(item.regeneration == 2.0F);
    CHECK(item.recharge_interval == 180.0F);
    CHECK(item.pickup_trigger == 0x8002);
    CHECK(item.effective_against == 0x0004);
}

} // namespace

TEST_CASE("ItemRecord") {
    SUBCASE("decodes a DVD record") {
        const auto item = ItemRecord::parse(bow_record(false).put(0x5A, 2000, 2).bytes);
        check_bow(item);
        CHECK(item.use_time_ms == 2000);
        CHECK(item.cooldown_ms == 0);
        CHECK(item.quality == 0);
        CHECK(item.mana_cost == 0);
    }
    SUBCASE("decodes a Steam record, whose fields behind 0x5A sit six bytes further") {
        auto record = bow_record(true);
        record.put_at(0x5A, 70000, 4).put_at(0x5E, 1'800'000, 4).put_at(0xCE, ItemRecord::rolled_quality, 2);
        record.put_at(0xD0, 3, 2).put_at(0xE6, 45, 2).put_at(0xE8, 2, 2).put_at(0xEA, as_u16(-1), 2);
        const auto item = ItemRecord::parse(record.bytes);
        check_bow(item);
        CHECK(item.use_time_ms == 70000);
        CHECK(item.cooldown_ms == 1'800'000);
        CHECK(item.quality == ItemRecord::rolled_quality);
        CHECK(item.lowest_rolled_quality == 3);
        CHECK(item.mana_cost == 45);
        CHECK(item.critical_bonus == 2);
        CHECK(item.power_bonus == -1);
    }
    SUBCASE("an all-zero record is an item number the game leaves undefined") {
        CHECK(!ItemRecord::parse(std::vector<std::byte>(ItemTable::dvd_record_size)).exists());
    }
    SUBCASE("rejects records of an unknown layout") {
        CHECK_THROWS_AS(ItemRecord::parse(std::vector<std::byte>(100)), FormatError);
    }
}
