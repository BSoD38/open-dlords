#include "byte_builder.h"

#include "odl/data/item_table.h"
#include "odl/data/source_id.h"
#include "odl/formats/byte_reader.h"

#include <doctest/doctest.h>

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

namespace {

constexpr std::size_t header_size = 32;
constexpr std::size_t record_size = 176;

// Every field differs from its default and from its neighbours.
ItemRecord item_with_every_field_set() {
    ItemRecord item;
    item.category = ItemRecord::Weapon;
    item.kind = 2;
    item.flags = 0x04010240;
    item.attack_flags = ItemRecord::Axe;
    item.value = 4000;
    item.weight = 1.5F;
    item.quantity = 100;
    item.charges_per_use = 25;
    item.recharge_seconds = 180.0F;
    item.durability = 80;
    item.identify_level = 3;
    item.stance = 5;
    item.small_icon = 9;
    item.icon = 300;
    item.worn_icon = 301;
    item.world_model = 190;
    item.body_variant = 7;
    item.sound_class = 6;
    item.blade_shape = 4;
    item.pickup_text = 1020;
    item.pickup_trigger = 0x8002;
    item.skill = 10;
    item.required_skill_level = 11;
    item.required_strength = 24;
    item.level = 12;
    item.invoke = 2;
    item.use_effect = ItemRecord::OtherSpell;
    item.use_parameter = 27;
    item.use_time_ms = 70000;
    item.cooldown_ms = 1'800'000;
    item.mana_cost = 45;
    item.reach = 1536;
    item.medium_range = 8192;
    item.range = 16384;
    item.damage = {2, 6, 3};
    item.hit_effects = {{{7, 20, 3}, {8, 21, 4}, {9, 22, 5}, {10, 23, 6}}};
    item.strike_effect = 58;
    item.charge_type = 13;
    item.ammunition_kind = 1;
    item.projectile_item = 86;
    item.accuracy = 14;
    item.effective_against = 0x0044;
    item.armour = -3;
    item.armour_bonus = 15;
    item.strike_bonus = 16;
    item.parry_bonus = -4;
    item.damage_bonus_percent = 17;
    item.attack_delay = -50;
    item.influence_bonus = 18;
    item.critical_bonus = 19;
    item.power_bonus = -1;
    item.resistances = {31, 32, 33, 34, 35, 36};
    item.regeneration_seconds = 2.0F;
    item.quality = ItemRecord::rolled_quality;
    item.lowest_rolled_quality = 37;
    return item;
}

} // namespace

TEST_CASE("ItemTable file") {
    ItemTable table;
    table.source = {1234, 0x1122334455667788ULL};
    table.items = {item_with_every_field_set(), ItemRecord{}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers items from 1") {
        CHECK(file.size() == header_size + 2 * record_size);
        const auto loaded = ItemTable::parse(file);
        CHECK(loaded.source == table.source);
        REQUIRE(loaded.count() == 2);
        CHECK(loaded.item(1) == item_with_every_field_set());
        CHECK(loaded.item(1).has(ItemRecord::TwoHanded));
        CHECK(loaded.item(1).has(ItemRecord::Axe));
        CHECK(!loaded.item(1).has(ItemRecord::Stackable));
        CHECK(loaded.item(2) == ItemRecord{});
        CHECK_THROWS_AS(loaded.item(0), FormatError);
        CHECK_THROWS_AS(loaded.item(3), FormatError);
    }
    SUBCASE("an item without a world model is a number the game leaves undefined") {
        CHECK(table.item(1).exists());
        CHECK(!table.item(2).exists());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(ItemTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(ItemTable::parse(wrong_version), FormatError);
        auto wrong_record_size = file;
        wrong_record_size[24] = std::byte{88};
        CHECK_THROWS_AS(ItemTable::parse(wrong_record_size), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(ItemTable::parse(truncated), FormatError);
        CHECK_THROWS_AS(ItemTable::parse(std::span(file).first(10)), FormatError);
    }
}
