#include "byte_builder.h"
#include "pe_builder.h"
#include "temporary_directory.h"

#include "odl/data/item_table.h"
#include "odl/formats/byte_reader.h"
#include "odl/formats/io.h"
#include "odl/importer/import.h"
#include "odl/importer/item_decoding.h"
#include "odl/importer/item_extraction.h"
#include "odl/importer/pe_image.h"
#include "odl/importer/x86_machine.h"

#include <doctest/doctest.h>

#include <bit>
#include <string>
#include <string_view>
#include <vector>

using namespace odl::importer;
using odl::data::ItemTable;
using odl::formats::ByteReader;
using odl::formats::FormatError;

namespace {

constexpr std::uint32_t image_base = 0x400000;
constexpr std::uint32_t code_address = 0x401000;
constexpr std::uint32_t data_address = 0x402000;
constexpr std::uint32_t constants_address = 0x402100;
constexpr std::uint64_t step_limit = 10'000;

std::vector<std::byte> from_hex(std::string_view text) {
    std::vector<std::byte> bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 3) {
        bytes.push_back(static_cast<std::byte>(std::stoi(std::string(text.substr(i, 2)), nullptr, 16)));
    }
    return bytes;
}

// Code at 0x401000 and a zeroed data section at 0x402000 with `constants` at 0x402100.
PeImage image_with(std::string_view code_hex, const std::vector<std::byte>& constants = {}) {
    std::vector<std::byte> data(constants_address - data_address);
    data.insert(data.end(), constants.begin(), constants.end());
    return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, from_hex(code_hex), true},
                                                {".data", 0x2000, 0x1000, data, false}}));
}

std::uint32_t u32_at(const X86Machine& machine, std::uint32_t address) {
    const auto bytes = machine.read(address, 4);
    return ByteReader(bytes).read<std::uint32_t>();
}

float float_at(const X86Machine& machine, std::uint32_t address) {
    return std::bit_cast<float>(u32_at(machine, address));
}

} // namespace

TEST_CASE("PeImage") {
    SUBCASE("maps sections to addresses and zero-fills what the file does not back") {
        const auto image = PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x10, from_hex("90 C3"), true},
                                                                {".data", 0x2000, 0x100, from_hex("AA BB"), false}}));
        REQUIRE(image.sections().size() == 2);
        CHECK(image.sections()[0].name == ".text");
        CHECK(image.sections()[0].executable);
        CHECK(image.sections()[1].address == data_address);
        CHECK(!image.sections()[1].executable);
        CHECK(image.byte_at(code_address + 1) == 0xC3);
        CHECK(image.byte_at(data_address + 1) == 0xBB);
        CHECK(image.byte_at(data_address + 0xFF) == 0);
        CHECK(image.section_at(data_address + 0x100) == nullptr);
        CHECK_THROWS_AS(image.byte_at(image_base), FormatError);
    }
    SUBCASE("rejects files that are not 32-bit PE images") {
        CHECK_THROWS_AS(PeImage::parse(from_hex("7F 45 4C 46")), FormatError);
        auto file = build_pe(image_base, {{".text", 0x1000, 0x10, from_hex("C3"), true}});
        file[0x44] = std::byte{0x64};
        file[0x45] = std::byte{0x86};
        CHECK_THROWS_AS(PeImage::parse(file), FormatError);
        auto truncated = build_pe(image_base, {{".text", 0x1000, 0x10, from_hex("C3"), true}});
        truncated.pop_back();
        CHECK_THROWS_AS(PeImage::parse(truncated), FormatError);
    }
}

TEST_CASE("X86Machine") {
    SUBCASE("moves, arithmetic and a counted loop") {
        // mov ecx,5; xor eax,eax; again: add eax,ecx; sub ecx,1; jnz again; mov [0x402000],eax
        // mov word [0x402004],0x1234; mov bl,[0x402004]; movzx edx,bl; or dh,0x80; mov [0x402008],edx; ret
        const auto image = image_with("b9 05 00 00 00 31 c0 01 c8 83 e9 01 75 f9 a3 00 20 40 00 66 c7 05 04 20 40 00 34 12 "
                                      "8a 1d 04 20 40 00 0f b6 d3 80 ce 80 89 15 08 20 40 00 c3");
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 15);
        CHECK(u32_at(machine, 0x402004) == 0x1234);
        CHECK(u32_at(machine, 0x402008) == 0x8034);
    }
    SUBCASE("calls with stack arguments") {
        // push 7; push 3; mov ecx,2; call f; ret
        // f: mov eax,[esp+4]; imul eax,ecx,16; add eax,[esp+8]; lea eax,[eax+eax*2+1]; ret 8
        const auto image = image_with("6a 07 6a 03 b9 02 00 00 00 e8 01 00 00 00 c3 8b 44 24 04 6b c1 10 03 44 24 08 8d 44 40 01 c2 08 00");
        X86Machine machine(image);
        const auto stack = machine.reg(X86Machine::ESP);
        machine.call(code_address, step_limit);
        CHECK(machine.reg(X86Machine::EAX) == 118);
        CHECK(machine.reg(X86Machine::ESP) == stack);
    }
    SUBCASE("string instructions, and fills are recorded") {
        // mov edi,0x402010; mov ecx,4; xor eax,eax; rep stosd
        // mov edi,0x402100; or ecx,-1; repne scasb; not ecx; sub edi,ecx; mov esi,edi; mov edi,0x402020
        // mov edx,ecx; shr ecx,2; rep movsd; mov ecx,edx; and ecx,3; rep movsb; ret
        const auto image = image_with("bf 10 20 40 00 b9 04 00 00 00 31 c0 f3 ab bf 00 21 40 00 83 c9 ff f2 ae f7 d1 29 cf 89 fe "
                                      "bf 20 20 40 00 89 ca c1 e9 02 f3 a5 89 d1 83 e1 03 f3 a4 c3",
                                      ByteBuilder().c_string("Sword").bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        REQUIRE(machine.fills().size() == 1);
        CHECK(machine.fills()[0].address == 0x402010);
        CHECK(machine.fills()[0].size == 16);
        CHECK(machine.fills()[0].value == 0);
        CHECK(odl::formats::c_string(machine.read(0x402020, 8)) == "Sword");
    }
    SUBCASE("floating point") {
        // fld dword [0x402100]; fmul dword [0x402104]; fstp dword [0x402000]
        // push 4; fld dword [0x402100]; fidiv dword [esp]; fstp dword [0x402004]
        // fld dword [0x402100]; fmul qword [0x402108]; fstp dword [0x402008]
        // fldz; fstp dword [0x40200c]; add esp,4; ret
        const auto image = image_with("d9 05 00 21 40 00 d8 0d 04 21 40 00 d9 1d 00 20 40 00 6a 04 d9 05 00 21 40 00 da 34 24 "
                                      "d9 1d 04 20 40 00 d9 05 00 21 40 00 dc 0d 08 21 40 00 d9 1d 08 20 40 00 d9 ee "
                                      "d9 1d 0c 20 40 00 83 c4 04 c3",
                                      ByteBuilder().u32(0x3FC00000).u32(0x3F000000).u32(0).u32(0x40080000).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(float_at(machine, 0x402000) == 0.75f);
        CHECK(float_at(machine, 0x402004) == 0.375f);
        CHECK(float_at(machine, 0x402008) == 4.5f);
        CHECK(float_at(machine, 0x40200C) == 0.0f);
    }
    SUBCASE("signed conditions, sign extension and shifts") {
        // mov ecx,1; test ecx,ecx; jge ok; or eax,-1; ret
        // ok: movsx eax,word [ecx*2+0x402100]; mov edx,eax; neg edx; mov [0x402000],edx
        // sar eax,1; cdq; cmp edx,-1; jz done; mov eax,0; done: ret
        const auto image = image_with("b9 01 00 00 00 85 c9 7d 04 83 c8 ff c3 0f bf 04 4d 00 21 40 00 89 c2 f7 da "
                                      "89 15 00 20 40 00 d1 f8 99 83 fa ff 74 05 b8 00 00 00 00 c3",
                                      ByteBuilder().u16(5).u16(0xFFFE).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 2);
        CHECK(machine.reg(X86Machine::EAX) == 0xFFFFFFFF);
        CHECK(machine.reg(X86Machine::EDX) == 0xFFFFFFFF);
    }
    SUBCASE("stops on what it cannot run") {
        const auto run = [](std::string_view code_hex) {
            const auto image = image_with(code_hex);
            X86Machine machine(image);
            machine.call(code_address, step_limit);
        };
        CHECK_THROWS_WITH_AS(run("f4"), "x86: unsupported instruction at 00401000 (first byte f4)", FormatError);
        // spin: jmp spin
        CHECK_THROWS_AS(run("eb fe"), FormatError);
        // mov eax,[0x10]; ret
        CHECK_THROWS_AS(run("a1 10 00 00 00 c3"), FormatError);
        // mov [0x500000],eax; ret
        CHECK_THROWS_AS(run("a3 00 00 50 00 c3"), FormatError);
        // fstp dword [0x402000]; ret
        CHECK_THROWS_AS(run("d9 1d 00 20 40 00 c3"), FormatError);
    }
}

namespace {

constexpr std::uint32_t table_address = 0x403000;
constexpr std::uint32_t item_count = 40;
constexpr std::uint32_t record_size = collectors_item_record_size;

std::uint32_t test_value(std::uint32_t item) {
    return item * 1000 + 7;
}

// A caller followed by a routine shaped like the game's: per item, clear the record and
// store constants into it; return the last item number.
std::vector<std::byte> builder_code() {
    ByteBuilder code;
    code.u8(0xE8).u32(0x0B).u8(0xC3).fill(10, 0xCC);
    for (std::uint32_t item = 1; item <= item_count; ++item) {
        const std::uint32_t record = table_address + item * record_size;
        code.u8(0xBF).u32(record).u8(0xB9).u32(record_size / 4).u8(0x31).u8(0xC0).u8(0xF3).u8(0xAB);
        if (item == 1) {
            // The address bytes of this store read as a CALL into the middle of the routine.
            code.u8(0x66).u8(0xC7).u8(0x05).u32(0x0040E800).u16(0);
        }
        const auto store_word = [&](std::uint32_t offset, std::uint32_t value) {
            code.u8(0x66).u8(0xC7).u8(0x05).u32(record + offset).u16(static_cast<std::uint16_t>(value));
        };
        store_word(0x20, item % 5);
        store_word(0x22, item % 3);
        store_word(0x2C, item != 9);
        for (std::uint32_t offset = 0x60; offset < 0x6A; offset += 2) {
            store_word(offset, item);
        }
        code.u8(0xC7).u8(0x05).u32(record + 0x3C).u32(test_value(item));
        code.u8(0xC7).u8(0x05).u32(record + 0x4A).u32(item == 2 ? 0x11 : 0x10);
    }
    code.u8(0xB8).u32(item_count).u8(0xC3);
    return code.bytes;
}

std::vector<std::byte> executable_with_code(const std::vector<std::byte>& code) {
    return build_pe(image_base, {{".text", 0x1000, 0x2000, code, true}, {".data", 0x3000, 0x10000, {}, false}});
}

PeImage image_with_code(const std::vector<std::byte>& code) {
    return PeImage::parse(executable_with_code(code));
}


} // namespace

TEST_CASE("extract_item_table") {
    SUBCASE("finds the builder, runs it and cuts out the table") {
        const auto image = image_with_code(builder_code());
        const auto table = extract_item_table(image);
        CHECK(table.record_size == record_size);
        CHECK(table.count == item_count);
        REQUIRE(table.records.size() == item_count * record_size);

        const auto second = decode_item_record(table.record(2));
        CHECK(second.exists());
        CHECK(second.category == 2);
        CHECK(second.kind == 2);
        CHECK(second.value == test_value(2));
        CHECK(second.flags == 0x11);
        CHECK(!decode_item_record(table.record(9)).exists());
        CHECK(decode_item_record(table.record(item_count)).value == test_value(item_count));
        CHECK_THROWS_AS(table.record(0), FormatError);
        CHECK_THROWS_AS(table.record(item_count + 1), FormatError);
    }
    SUBCASE("fails when the executable has no such routine") {
        CHECK_THROWS_AS(extract_item_table(image_with_code(from_hex("C3"))), FormatError);
        auto code = builder_code();
        // Returning a different item count no longer matches the records that were cleared.
        code[code.size() - 5] = std::byte{item_count + 1};
        CHECK_THROWS_AS(extract_item_table(image_with_code(code)), FormatError);
    }
}

TEST_CASE("import") {
    const TemporaryDirectory game;
    const TemporaryDirectory imported;
    const auto executable = executable_with_code(builder_code());
    odl::formats::write_file(game.path / "DLords.EXE", executable);

    SUBCASE("writes an item table that names the executable it came from") {
        CHECK(import_needed(game.path, imported.path));
        import_game(game.path, imported.path);
        CHECK(!import_needed(game.path, imported.path));

        const auto table = ItemTable::parse(odl::formats::read_file(imported.path / ItemTable::file_name));
        CHECK(table.source == odl::data::SourceId::of(executable));
        REQUIRE(table.count() == item_count);
        CHECK(table.item(2).value == test_value(2));
        CHECK(!table.item(9).exists());
    }
    SUBCASE("is needed again when the executable changes or the import is damaged") {
        import_game(game.path, imported.path);
        auto changed = executable;
        changed.push_back(std::byte{0});
        odl::formats::write_file(game.path / "DLords.EXE", changed);
        CHECK(import_needed(game.path, imported.path));

        import_game(game.path, imported.path);
        CHECK(!import_needed(game.path, imported.path));
        odl::formats::write_file(imported.path / ItemTable::file_name, from_hex("00 01 02"));
        CHECK(import_needed(game.path, imported.path));
    }
    SUBCASE("fails without a game executable") {
        const TemporaryDirectory empty;
        CHECK_THROWS_AS(find_game_executable(empty.path), FormatError);
        CHECK_THROWS_AS(import_game(empty.path, imported.path), FormatError);
    }
}
