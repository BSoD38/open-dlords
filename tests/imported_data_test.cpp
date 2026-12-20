#include "byte_builder.h"

#include "odl/data/item_table.h"
#include "odl/data/source_id.h"
#include "odl/formats/byte_reader.h"

#include <doctest/doctest.h>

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

TEST_CASE("ItemRecord") {
    SUBCASE("decodes the shared fields of either layout") {
        const auto record = ByteBuilder().pad_to(0x20).u16(4).u16(7).pad_to(0x2C).u16(190).pad_to(0x3C).u32(4000)
                                .pad_to(0x4A).u32(0x4000000).pad_to(ItemTable::steam_record_size).bytes;
        const auto item = ItemRecord::parse(record);
        CHECK(item.exists);
        CHECK(item.category == 4);
        CHECK(item.kind == 7);
        CHECK(item.value == 4000);
        CHECK(item.flags == 0x4000000);
        CHECK(!ItemRecord::parse(std::vector<std::byte>(ItemTable::dvd_record_size)).exists);
    }
    SUBCASE("rejects records of an unknown layout") {
        CHECK_THROWS_AS(ItemRecord::parse(std::vector<std::byte>(100)), FormatError);
    }
}
