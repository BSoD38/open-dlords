#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::formats {

struct NpcOperand {
    enum class Kind {
        Byte,
        Word,
        Target,     // bytecode offset to jump to
        Message,    // index into the script's message list
        Keyword,    // index into the script's keyword list
        Comparison, // 0 equal, 1 not equal, 2 less, 3 greater
        Call,       // expression function evaluated at run time
    };

    Kind kind;
    std::int32_t value = 0;
    std::uint8_t function = 0;
    std::vector<std::int16_t> arguments;
};

struct NpcInstruction {
    std::uint32_t offset;
    std::uint32_t size;
    std::uint8_t opcode;
    std::vector<NpcOperand> operands;
};

// Empty when the opcode or function has no known source keyword.
std::string_view npc_opcode_name(std::uint8_t opcode);
std::string_view npc_function_name(std::uint8_t function);

inline constexpr std::uint8_t npc_opcode_end = 0x01;
inline constexpr std::uint8_t npc_opcode_if = 0x03;
inline constexpr std::uint8_t npc_opcode_if_not = 0x04;
inline constexpr std::uint8_t npc_opcode_goto = 0x07;

// Decodes a whole script. Throws FormatError on an opcode or function whose
// layout is unknown, or when an instruction runs past the end.
std::vector<NpcInstruction> disassemble_npc_script(std::span<const std::byte> bytecode);

// The numbers of the items that a script can put on its NPC with `equipitem`, each once, in the order of the script.
std::vector<std::uint16_t> npc_equipped_items(std::span<const NpcInstruction> script);

// Renders one instruction in the style of the original source. Message and
// keyword operands are shown as quoted text when the lists are given.
std::string format_npc_instruction(const NpcInstruction& instruction, std::span<const std::string> messages = {},
                                   std::span<const std::string> keywords = {});

} // namespace odl::formats
