#include "byte_builder.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/data_tables.h"

#include <doctest/doctest.h>

#include <array>
#include <vector>

using namespace odl::formats;

TEST_CASE("RecordTable") {
    SUBCASE("numbers records from 1 and keeps record 0 for the count") {
        const auto data = ByteBuilder().u32(2).u32(0).u32(0xAAAA).u32(1).u32(0xBBBB).u32(2).bytes;
        const auto table = RecordTable::parse(data, 8);
        CHECK(table.count() == 2);
        CHECK(ByteReader(table.record(1)).read<std::uint32_t>() == 0xAAAA);
        CHECK(ByteReader(table.record(2)).read<std::uint32_t>() == 0xBBBB);
        CHECK_THROWS_AS(table.record(0), FormatError);
        CHECK_THROWS_AS(table.record(3), FormatError);
    }
    SUBCASE("rejects a size that does not match the count") {
        const auto data = ByteBuilder().u32(3).u32(0).fill(16, 0).bytes;
        CHECK_THROWS_AS(RecordTable::parse(data, 8), FormatError);
        CHECK_THROWS_AS(RecordTable::parse(ByteBuilder().u32(0).fill(3, 0).bytes, 8), FormatError);
        CHECK_THROWS_AS(RecordTable::parse(ByteBuilder().u32(0).bytes, 2), FormatError);
    }
}

TEST_CASE("NpcRecord") {
    const auto data = ByteBuilder().fixed_text("Shopkeeper", 24).u32(2000).u16(110).u16(250).u16(0).u16(111).bytes;
    const auto npc = NpcRecord::parse(data);
    CHECK(npc.name == "Shopkeeper");
    CHECK(npc.gold == 2000);
    CHECK(npc.stock_treasures[0] == 110);
    CHECK(npc.stock_capacity == 250);
    CHECK(npc.stock_treasures[1] == 111);
    CHECK_THROWS_AS(NpcRecord::parse(std::span(data).first(35)), FormatError);
}

TEST_CASE("PropRecord") {
    const auto data = ByteBuilder()
                          .fixed_text("Wardrobe", 22).i16(88).i16(-1).pad_to(0x20).u32(0x26).f32(768.0F).f32(1536.0F)
                          .pad_to(0x32).i16(2).i16(585).pad_to(0x38).i32(4096).i16(17).pad_to(64).bytes;
    const auto prop = PropRecord::parse(data);
    CHECK(prop.name == "Wardrobe");
    CHECK(prop.model == 88);
    CHECK(prop.second_model == -1);
    CHECK(prop.flags == 0x26);
    CHECK((prop.flags & PropRecord::Grounded) != 0);
    CHECK((prop.flags & PropRecord::Sized) != 0);
    CHECK(prop.radius == 768.0F);
    CHECK(prop.height == 1536.0F);
    CHECK(prop.breaking == 2);
    CHECK(prop.sound == 585);
    CHECK(prop.sound_range == 4096);
    CHECK(prop.emitter == 17);
    CHECK_THROWS_AS(PropRecord::parse(std::span(data).first(63)), FormatError);
}

TEST_CASE("TreasureListRecord") {
    SUBCASE("stock stops at the first empty slot") {
        const auto data = ByteBuilder().fixed_text("Shop", 20).u16(145).u16(29).u16(138).u16(0).u16(63).pad_to(60).bytes;
        const auto list = TreasureListRecord::parse(data);
        CHECK(list.name == "Shop");
        CHECK(list.stock() == std::vector<std::uint16_t>{145, 29, 138});
    }
    SUBCASE("ranges pair the slots and skip pairs that start empty") {
        const auto data =
            ByteBuilder().fixed_text("Drops", 20).u16(226).u16(0).u16(0).u16(9).u16(30).u16(59).u16(40).u16(12).pad_to(60).bytes;
        const auto ranges = TreasureListRecord::parse(data).ranges();
        REQUIRE(ranges.size() == 3);
        CHECK(ranges[0].first == 226);
        CHECK(ranges[0].last == 226);
        CHECK(ranges[1].first == 30);
        CHECK(ranges[1].last == 59);
        CHECK(ranges[2].first == 40);
        CHECK(ranges[2].last == 40);
    }
}

TEST_CASE("TreasureRecord") {
    const auto data = ByteBuilder()
                          .u16(TreasureRecord::Item).u16(100).u32(2).u32(6).u32(80).u16(100).u16(0)
                          .u16(TreasureRecord::List).u16(50).u32(8).u32(39).u32(0).u16(70).u16(30)
                          .pad_to(200)
                          .bytes;
    const auto treasure = TreasureRecord::parse(data);
    CHECK(treasure.entries[0].kind == TreasureRecord::Item);
    CHECK(treasure.entries[0].roll.count == 2);
    CHECK(treasure.entries[0].roll.sides == 6);
    CHECK(treasure.entries[0].roll.base == 80);
    CHECK(treasure.entries[1].chance == 50);
    CHECK(treasure.entries[1].lists == std::array<std::uint32_t, 3>{8, 39, 0});
    CHECK(treasure.entries[1].list_weights == std::array<std::uint16_t, 2>{70, 30});
    CHECK(treasure.entries[2].kind == TreasureRecord::Empty);

    const auto with_experience = [](std::uint32_t count) {
        return ByteBuilder().u16(TreasureRecord::Experience).u16(100).u32(count).u32(6).u32(0).pad_to(200).bytes;
    };
    CHECK(TreasureRecord::parse(with_experience(Dice::max_value)).entries[0].roll.count == Dice::max_value);
    CHECK_THROWS_AS(TreasureRecord::parse(with_experience(Dice::max_value + 1)), FormatError);
}

namespace {

std::vector<std::byte> monster_record(const Dice& hit_points) {
    auto builder = ByteBuilder().fixed_text("Troll", 22).u16(1).u16(23).u16(1).u16(3).pad_to(0x24).i16(150);
    builder.i16(-120).u32(56).u16(48).u16(10).u16(20).u16(24).u16(74).u16(5);
    builder.pad_to(0x4C).u16(10).u16(20).u16(30).u16(40).u16(50).u16(100).pad_to(0x6C);
    builder.u32(hit_points.count).u32(hit_points.sides).u32(hit_points.base);
    builder.pad_to(0x7A).i16(35).i16(-2).i16(40).pad_to(0x82).u16(2).pad_to(0x8A).i16(900);
    builder.pad_to(0x90).u16(31).u16(77).u32(5120).i32(-96).u32(47008).u16(12).u16(74).u16(0);
    builder.pad_to(0xB0).u16(25).pad_to(0xBC);
    builder.u8(1).u8(100).u16(111).u8(0).u8(0).u16(0).u8(4).u8(15).u16(64);
    builder.pad_to(0xFC).u16(100).u16(200).u16(300).u16(400).u16(500).u16(600).u8(5).u8(9);
    builder.pad_to(0x118).u8(100).u8(11).u8(12).u8(13).u8(14).u8(15).u8(16).u8(17).u8(18).u8(19);
    builder.pad_to(0x128).u32(1500).u32(10240).u32(0x400000);
    builder.pad_to(0x13C).u32(2).u32(3).u32(1).u16(40).u16(500).u16(501).u16(28);
    return builder.pad_to(340).bytes;
}

} // namespace

TEST_CASE("MonsterRecord") {
    const auto monster = MonsterRecord::parse(monster_record({24, 8, 640}));
    CHECK(monster.name == "Troll");
    CHECK(monster.type == 1);
    CHECK(monster.npc == 23);
    CHECK(monster.gender == 1);
    CHECK(monster.race == 3);
    CHECK(monster.attributes == std::array<std::uint16_t, 6>{48, 10, 20, 24, 74, 5});
    CHECK(monster.hit_points.count == 24);
    CHECK(monster.hit_points.sides == 8);
    CHECK(monster.hit_points.base == 640);
    CHECK(monster.height == -120);
    CHECK(monster.speed == 56);
    CHECK(monster.radius == -96);
    CHECK(monster.experience == 47008);
    CHECK(monster.treasures == std::array<std::int16_t, 2>{74, 0});
    CHECK(monster.body_type == 25);
    CHECK(monster.flags == 0x400000);
    CHECK((monster.flags & MonsterRecord::Stays) != 0);
    CHECK(monster.sound_set == 28);
    CHECK(monster.weight == 150);
    CHECK(monster.resistances == std::array<std::uint16_t, 6>{10, 20, 30, 40, 50, 100});
    CHECK(monster.attack == 35);
    CHECK(monster.defences == std::array<std::int16_t, 2>{-2, 40});
    CHECK(monster.blood == 2);
    CHECK(monster.flying_height == 900);
    CHECK(monster.quest == 12);
    CHECK(monster.near_spells[0].spell == 31);
    CHECK(monster.near_spells[0].range == 5120);
    CHECK(monster.near_spells[0].chance == 13);
    CHECK(monster.near_spells[1].spell == 77);
    CHECK(monster.near_spells[1].range == 10240);
    CHECK(monster.near_spells[1].chance == 14);
    CHECK(monster.magic == std::array<std::uint16_t, 6>{100, 200, 300, 400, 500, 600});
    CHECK(monster.spells == std::vector<std::uint8_t>{5, 9});
    CHECK(monster.chances.strike == 100);
    CHECK(monster.chances.cast == 11);
    CHECK(monster.chances.leap == 12);
    CHECK(monster.chances.steal == 15);
    CHECK(monster.chances.raise_shield == 16);
    CHECK(monster.chances.step_aside == 17);
    CHECK(monster.chances.step_back == 18);
    CHECK(monster.chances.fly == 19);
    CHECK(monster.delay == 1500);
    CHECK(monster.group == Dice{2, 3, 1});
    CHECK(monster.companion_chance == 40);
    CHECK(monster.companions == std::array<std::int16_t, 2>{500, 501});
    REQUIRE(monster.gear.size() == 2);
    CHECK(monster.gear[0].item == 111);
    CHECK(monster.gear[1].placement == 4);
    CHECK(monster.gear[1].chance == 15);
}

TEST_CASE("MonsterRecord refuses hit points whose roll would take too long or overflow") {
    const Dice largest{Dice::max_value, Dice::max_value, Dice::max_value};
    CHECK(MonsterRecord::parse(monster_record(largest)).hit_points == largest);
    for (const auto& dice : {Dice{Dice::max_value + 1, 8, 640}, Dice{24, Dice::max_value + 1, 640},
                             Dice{24, 8, Dice::max_value + 1}, Dice{0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF}}) {
        CHECK_THROWS_AS(MonsterRecord::parse(monster_record(dice)), FormatError);
    }
}

TEST_CASE("MonsterSoundRecord") {
    SUBCASE("reads as many sounds as each group declares") {
        const auto data = ByteBuilder().u32(15).fixed_text("NAGA", 20).u8(2).u8(3).u16(0).u16(270).u16(271).u16(0).pad_to(184).bytes;
        const auto sounds = MonsterSoundRecord::parse(data);
        CHECK(sounds.name == "NAGA");
        CHECK(sounds.groups[0].cooldown == 3);
        CHECK(sounds.groups[0].sounds == std::vector<std::uint16_t>{270, 271});
        CHECK(sounds.groups[1].sounds.empty());
    }
    SUBCASE("rejects a group with more than three sounds") {
        const auto data = ByteBuilder().u32(0).fixed_text("X", 20).u8(4).pad_to(184).bytes;
        CHECK_THROWS_AS(MonsterSoundRecord::parse(data), FormatError);
    }
}
