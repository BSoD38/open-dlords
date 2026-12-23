#include "engine/formats/byte_reader.h"
#include "engine/formats/npc_script.h"

#include <doctest/doctest.h>

#include <initializer_list>
#include <string>
#include <vector>

using namespace odl::formats;

namespace {

std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> result;
    for (const int value : values) {
        result.push_back(static_cast<std::byte>(value));
    }
    return result;
}

} // namespace

TEST_CASE("npc script: a condition is followed by the goto taken when it fails") {
    const auto code = bytes({0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x07, 0x0E, 0x00});
    const auto instructions = disassemble_npc_script(code);
    REQUIRE(instructions.size() == 2);
    CHECK(instructions[0].offset == 0);
    CHECK(instructions[0].size == 8);
    CHECK(format_npc_instruction(instructions[0]) == "if flag(0) = (1)");
    CHECK(instructions[1].offset == 8);
    CHECK(instructions[1].operands[0].kind == NpcOperand::Kind::Target);
    CHECK(instructions[1].operands[0].value == 0x0E);
    CHECK(format_npc_instruction(instructions[1]) == "goto $000E");
}

TEST_CASE("npc script: a value operand is a literal or a function call") {
    const auto literal = disassemble_npc_script(bytes({0x0B, 0x0A, 0x00, 0x00, 0xFF, 0xFF}));
    REQUIRE(literal.size() == 1);
    CHECK(format_npc_instruction(literal[0]) == "setflag(10)(-1)");

    const auto call = disassemble_npc_script(bytes({0x30, 0x0D, 0x00, 0x01, 0x1A, 0xFE, 0xFF}));
    REQUIRE(call.size() == 1);
    CHECK(call[0].size == 7);
    CHECK(format_npc_instruction(call[0]) == "subflag(13) hpnts(-2)");

    const auto compare = disassemble_npc_script(bytes({0x03, 0x1A, 0xFE, 0xFF, 0x02, 0x01, 0x00, 0x0C, 0x00}));
    CHECK(format_npc_instruction(compare[0]) == "if hpnts(-2) < flag(12)");
}

TEST_CASE("npc script: variable-length instructions") {
    SUBCASE("qa lists the question and its replies") {
        const std::vector<std::string> messages = {"Who?", "Me", "You"};
        const auto qa = disassemble_npc_script(bytes({0x09, 0x02, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00}));
        REQUIRE(qa.size() == 1);
        CHECK(format_npc_instruction(qa[0], messages) == "qa \"Who?\" \"Me\" \"You\"");
    }
    SUBCASE("onreply lists one target per reply") {
        const auto reply = disassemble_npc_script(bytes({0x0A, 0x02, 0x13, 0x05, 0x0F, 0x09}));
        CHECK(format_npc_instruction(reply[0]) == "onreply $0513 $090F");
    }
    SUBCASE("onexprgoto carries its fallback goto and case targets") {
        const auto jump = disassemble_npc_script(
            bytes({0x2D, 0x02, 0x00, 0x0C, 0x00, 0x07, 0x03, 0x02, 0x39, 0x01, 0xD0, 0x02}));
        REQUIRE(jump.size() == 1);
        CHECK(jump[0].size == 12);
        CHECK(format_npc_instruction(jump[0]) == "onexprgoto flag(12) $0203 $0139 $02D0");
    }
    SUBCASE("talkkey names a keyword") {
        const std::vector<std::string> keywords = {"$$$"};
        const auto key = disassemble_npc_script(bytes({0x20, 0x00, 0x00}));
        CHECK(format_npc_instruction(key[0], {}, keywords) == "talkkey \"$$$\"");
        CHECK(format_npc_instruction(key[0]) == "talkkey #0");
    }
}

TEST_CASE("npc script: the closing end marker and its zero byte") {
    const auto instructions = disassemble_npc_script(bytes({0x3F, 0x01, 0x00}));
    REQUIRE(instructions.size() == 2);
    CHECK(npc_opcode_name(instructions[0].opcode) == "goodbye");
    CHECK(instructions[1].opcode == npc_opcode_end);
}

TEST_CASE("npc script: malformed code is rejected") {
    CHECK_THROWS_AS(disassemble_npc_script(bytes({0x02})), FormatError);
    CHECK_THROWS_AS(disassemble_npc_script(bytes({0x07, 0x10})), FormatError);
    CHECK_THROWS_AS(disassemble_npc_script(bytes({0x03, 0x7F, 0x00, 0x00})), FormatError);
    CHECK_THROWS_AS(disassemble_npc_script(bytes({0x2D, 0x01, 0x00, 0x0C, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00})),
                    FormatError);
}
