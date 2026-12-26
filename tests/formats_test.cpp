#include "byte_builder.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/code_file.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text.h"
#include "engine/formats/text_pak.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace odl::formats;

TEST_CASE("ByteReader reads little-endian values and rejects overruns") {
    const auto data = ByteBuilder().u32(0x11223344).u16(0xBEEF).bytes;
    ByteReader reader(data);
    CHECK(reader.read<std::uint32_t>() == 0x11223344);
    CHECK(reader.read<std::uint16_t>() == 0xBEEF);
    CHECK(reader.at_end());
    CHECK_THROWS_AS(reader.read<std::uint8_t>(), FormatError);
    CHECK_THROWS_AS(reader.slice(4, 3), FormatError);
    CHECK_THROWS_AS(reader.seek(7), FormatError);
}

TEST_CASE("number_from takes a number only when it is the whole text") {
    CHECK(number_from<std::uint32_t>("42") == 42U);
    CHECK(number_from<std::int32_t>("-7") == -7);
    CHECK(number_from<float>("-1.5e2") == -150.0F);
    CHECK(number_from<float>("384") == 384.0F);
    for (const auto* text : {"", " 4", "4 ", "4x", "x", "-", "nan", "inf", "1e99"}) {
        CAPTURE(text);
        CHECK_FALSE(number_from<std::uint32_t>(text).has_value());
        CHECK_FALSE(number_from<float>(text).has_value());
    }
    CHECK_FALSE(number_from<std::uint32_t>("-1").has_value());
    CHECK_FALSE(number_from<std::uint8_t>("256").has_value());
}

TEST_CASE("case is ignored in the letters A to Z alone") {
    CHECK(lower("Inn21.BSP") == "inn21.bsp");
    CHECK(same_ignoring_case("INN", "inn"));
    CHECK_FALSE(same_ignoring_case("inn", "inn2"));
    CHECK_FALSE(same_ignoring_case("[", "{"));
    CHECK(starts_with_ignoring_case("Inn21", "INN"));
    CHECK_FALSE(starts_with_ignoring_case("In", "INN"));
}

TEST_CASE("StringTable") {
    SUBCASE("parses entries and finds them by id") {
        const auto data = ByteBuilder().u32(2).u32(1000).u32(20).u32(1005).u32(24).c_string("Axe").c_string("Bow").bytes;
        const auto table = StringTable::parse(data);
        REQUIRE(table.entries.size() == 2);
        CHECK(table.entries[0].id == 1000);
        CHECK(table.entries[1].text == "Bow");
        REQUIRE(table.find(1000) != nullptr);
        CHECK(*table.find(1000) == "Axe");
        CHECK(table.find(1001) == nullptr);
    }
    SUBCASE("rejects a count larger than the file") {
        CHECK_THROWS_AS(StringTable::parse(ByteBuilder().u32(50).u32(1).u32(12).bytes), FormatError);
    }
    SUBCASE("rejects offsets pointing into the index") {
        CHECK_THROWS_AS(StringTable::parse(ByteBuilder().u32(1).u32(7).u32(4).c_string("x").bytes), FormatError);
    }
}

TEST_CASE("TextPak") {
    SUBCASE("parses entries by offset and size") {
        const auto data = ByteBuilder().u32(2).u32(10).u32(28).u32(3).u32(20).u32(31).u32(6).c_string("Hi").c_string("%T%@b").bytes;
        const auto pak = TextPak::parse(data);
        REQUIRE(pak.entries.size() == 2);
        CHECK(pak.entries[0].id == 10);
        CHECK(pak.entries[0].text == "Hi");
        CHECK(pak.entries[1].text == "%T%@b");
    }
    SUBCASE("rejects an entry running past the end") {
        CHECK_THROWS_AS(TextPak::parse(ByteBuilder().u32(1).u32(10).u32(16).u32(9).c_string("Hi").bytes), FormatError);
    }
}

TEST_CASE("NpcPak") {
    SUBCASE("derives the slot count from the first offset and keeps empty slots") {
        const auto data = ByteBuilder().u32(24).u32(2).u32(0).u32(0).u32(26).u32(3).text("ab").text("cde").bytes;
        const auto pak = NpcPak::parse(data);
        REQUIRE(pak.slots.size() == 3);
        CHECK(pak.slots[0].size() == 2);
        CHECK(pak.slots[1].empty());
        CHECK(pak.slots[2].size() == 3);
        CHECK(pak.slots[2][0] == std::byte{'c'});
    }
    SUBCASE("rejects a table size that is not a whole number of entries") {
        CHECK_THROWS_AS(NpcPak::parse(ByteBuilder().u32(10).u32(0).fill(8, 0).bytes), FormatError);
    }
    SUBCASE("maps script numbers onto the three slot blocks") {
        NpcPak pak;
        pak.slots.resize(10);
        pak.slots[0] = ByteBuilder().u32(1).u32(9).fill(1, 3).c_string("Volgar").bytes;
        pak.slots[2] = ByteBuilder().text("code").bytes;
        pak.slots[5] = ByteBuilder().u32(2).u32(12).u32(15).c_string("Hi").c_string("Bye").bytes;
        pak.slots[8] = ByteBuilder().u32(1).u32(8).c_string("$$$").bytes;

        CHECK(pak.script_capacity() == 1);
        CHECK(pak.bytecode(1).size() == 4);
        CHECK(pak.messages(1) == std::vector<std::string>{"Hi", "Bye"});
        CHECK(pak.keywords(1) == std::vector<std::string>{"$$$"});
        CHECK(pak.global_keywords() == std::vector<std::string>{"Volgar"});
    }
    SUBCASE("rejects a string list whose count exceeds the slot") {
        NpcPak pak;
        pak.slots.resize(10);
        pak.slots[5] = ByteBuilder().u32(9).u32(8).bytes;
        CHECK_THROWS_AS(pak.messages(1), FormatError);
    }
}

TEST_CASE("CodeFile") {
    SUBCASE("parses lines with their bytecode offsets") {
        const auto data = ByteBuilder().u32(0).u32(6).c_string("\tif x").u32(11).u32(6).c_string("endif").bytes;
        const auto file = CodeFile::parse(data);
        REQUIRE(file.lines.size() == 2);
        CHECK(file.lines[0].text == "\tif x");
        CHECK(file.lines[1].bytecode_offset == 11);
        CHECK(file.lines[1].text == "endif");
    }
    SUBCASE("rejects a truncated line") {
        CHECK_THROWS_AS(CodeFile::parse(ByteBuilder().u32(0).u32(9).c_string("abc").bytes), FormatError);
    }
}

TEST_CASE("AlTexture") {
    SUBCASE("parses 32-bit frames") {
        const auto data = ByteBuilder().text(" 8LA").u32(2).u32(2).u32(1).u32(24).u32(32).fill(8, 0x11).fill(8, 0x22).bytes;
        const auto texture = AlTexture::parse(data);
        CHECK(texture.format == AlTexture::PixelFormat::Bgra8888);
        CHECK(texture.width == 2);
        CHECK(texture.height == 1);
        REQUIRE(texture.frames.size() == 2);
        CHECK(texture.frames[1][0] == std::byte{0x22});
        CHECK(texture.frame_as_bgra8888(0) == texture.frames[0]);
    }
    SUBCASE("gives a frame as an RGBA image") {
        const auto data = ByteBuilder().text(" 8LA").u32(1).u32(2).u32(1).u32(20).u32(0x80112233).u32(0x00445566).bytes;
        const auto image = AlTexture::parse(data).frame_as_image(0);
        CHECK(image.width == 2);
        CHECK(image.height == 1);
        CHECK(image.has_alpha);
        const std::vector<std::byte> expected{std::byte{0x11}, std::byte{0x22}, std::byte{0x33}, std::byte{0x80},
                                              std::byte{0x44}, std::byte{0x55}, std::byte{0x66}, std::byte{0x00}};
        CHECK(image.rgba == expected);
    }
    SUBCASE("expands 16-bit ARGB4444 pixels to BGRA") {
        const auto data = ByteBuilder().text(" 4LA").u32(1).u32(1).u32(1).u32(20).u16(0xF720).bytes;
        const auto bgra = AlTexture::parse(data).frame_as_bgra8888(0);
        REQUIRE(bgra.size() == 4);
        CHECK(bgra[0] == std::byte{0x00});
        CHECK(bgra[1] == std::byte{0x22});
        CHECK(bgra[2] == std::byte{0x77});
        CHECK(bgra[3] == std::byte{0xFF});
    }
    SUBCASE("rejects a bad magic and truncated frames") {
        CHECK_THROWS_AS(AlTexture::parse(ByteBuilder().text("ABCD").u32(0).u32(1).u32(1).bytes), FormatError);
        CHECK_THROWS_AS(AlTexture::parse(ByteBuilder().text(" 8LA").u32(1).u32(2).u32(2).u32(20).fill(8, 0).bytes),
                        FormatError);
    }
}
