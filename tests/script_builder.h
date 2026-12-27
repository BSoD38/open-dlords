#pragma once

#include "engine/formats/npc_script.h"

#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

// The code of a character, with 10 bytes from one instruction to the next: `goto` to the nth has
// the target 10 * n.
struct ScriptBuilder {
    using Operand = odl::formats::NpcOperand;

    std::vector<odl::formats::NpcInstruction> code;

    ScriptBuilder& then(std::uint8_t opcode, std::vector<Operand> operands = {}) {
        code.push_back({static_cast<std::uint32_t>(10 * code.size()), 10, opcode, std::move(operands)});
        return *this;
    }
    ScriptBuilder& then(std::uint8_t opcode, std::initializer_list<std::int32_t> words) {
        std::vector<Operand> operands;
        for (const auto word : words) {
            operands.push_back({Operand::Kind::Word, word, 0, {}});
        }
        return then(opcode, std::move(operands));
    }
    // An `if`: the instruction that follows it is done when it does not hold.
    ScriptBuilder& when(Operand left, std::int32_t comparison, std::int32_t right) {
        return then(0x03, {std::move(left), {Operand::Kind::Comparison, comparison, 0, {}},
                           {Operand::Kind::Word, right, 0, {}}});
    }
    ScriptBuilder& go_to(std::int32_t instruction) {
        return then(0x07, {Operand{Operand::Kind::Target, 10 * instruction, 0, {}}});
    }

    static Operand call(std::uint8_t function, std::vector<std::int16_t> arguments = {}) {
        return {Operand::Kind::Call, 0, function, std::move(arguments)};
    }
};
