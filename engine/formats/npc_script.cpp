#include "engine/formats/npc_script.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <array>
#include <cstdio>

namespace odl::formats {

namespace {

// Layout letters, one per operand after the opcode byte:
//   b  u8                 w  i16                t  u16 jump target
//   m  i16 message index  k  i16 keyword index  c  u8 comparison
//   v  value: u8 kind, then i16 literal (kind 0) or an expression (kind 1)
//   e  expression: u8 function, then one i16 per function argument
//   Q  u8 n, then n + 1 message indices (question, replies)
//   R  u8 n, then n jump targets
//   S  u8 n, expression, a goto instruction, then n jump targets
struct OpcodeInfo {
    std::uint8_t opcode;
    std::string_view name;
    std::string_view layout;
};

constexpr OpcodeInfo opcodes[] = {
    {0x01, "end", ""},
    {0x03, "if", "ecv"},
    {0x04, "ifnot", "ecv"},
    {0x07, "goto", "t"},
    {0x08, "msg", "m"},
    {0x09, "qa", "Q"},
    {0x0A, "onreply", "R"},
    {0x0B, "setflag", "wv"},
    {0x0C, "giveitem", "w"},
    {0x0D, "takeitem", "w"},
    {0x0E, "givegold", "w"},
    {0x0F, "takegold", "w"},
    {0x14, "attack", ""},
    {0x18, "onact", "bt"},
    {0x1A, "setpflag", "ww"},
    {0x1B, "setwflag", "www"},
    {0x1C, "setpcdata", "wwv"},
    {0x20, "talkkey", "k"},
    {0x21, "delay", "w"},
    {0x22, "vanish", "w"},
    {0x24, "killlocq", "w"},
    {0x25, "destnav", "wv"},
    {0x26, "setmode", "w"},
    {0x27, "ignore", "w"},
    {0x28, "interrupt", "w"},
    {0x29, "passive", ""},
    {0x2A, "castspell", "w"},
    {0x2B, "fightfoe", ""},
    {0x2C, "findtarget", "ww"},
    {0x2D, "onexprgoto", "S"},
    {0x2F, "addflag", "wv"},
    {0x30, "subflag", "wv"},
    {0x33, "killmsgq", "w"},
    {0x34, "suicide", ""},
    {0x35, "setnpcpflag", "www"},
    {0x37, "setqflag", "wwv"},
    {0x3A, "tradeflag", "w"},
    {0x3B, "tradepc", ""},
    {0x3D, "encrange", "w"},
    {0x3E, "byerange", "w"},
    {0x3F, "goodbye", ""},
    {0x40, "partysetpflag", "ww"},
    {0x43, "expbonus", "wv"},
    {0x45, "vulnerable", "w"},
    {0x47, "setmbits", "ww"},
    {0x48, "talkmode", "w"},
    {0x4C, "propanimate", "www"},
    {0x4D, "blurbmsg", "m"},
    {0x4E, "newmsg", "m"},
    {0x4F, "addmsg", "m"},
    {0x50, "outmsg", "m"},
    {0x51, "addlexiop", "m"},
    {0x52, "disablelexiop", "wm"},
    {0x53, "clearlexiop", ""},
    {0x54, "enablelexiop", "m"},
    {0x55, "addtrainop", "www"},
    {0x57, "cleartrainop", ""},
    {0x58, "trainpc", ""},
    {0x59, "pcally", "w"},
    {0x5A, "facedir", "w"},
    {0x5B, "greet", ""},
    {0x5C, "npcaddnewkey", "wwm"},
    {0x5D, "flee", "w"},
    {0x5E, "playanim", "w"},
    {0x5F, "jailhouse", "w"},
    {0x60, "cleardialog", ""},
    {0x61, "priorityqa", "Q"},
    {0x62, "startwtimer", "ww"},
    {0x63, "setglobalflag", "ww"},
    {0x66, "showquest", "w"},
    {0x67, "maptag", "ww"},
    {0x68, "run", "w"},
    {0x69, "setbflag", "ww"},
    {0x6A, "equipitem", "ww"},
    {0x6B, "teleport", "vvvvw"},
    {0x6C, "playefx", "vvv"},
    {0x6D, "playsfx", "v"},
    {0x6E, "setdest", "vvvv"},
    {0x6F, "setfade", "w"},
    {0x70, "dropitem", "v"},
    {0x71, "setdir", "v"},
    {0x72, "settflag", "wv"},
    {0x73, "setcflag", "wv"},
    {0x74, "addcflag", "wv"},
    {0x75, "subcflag", "wv"},
    {0x76, "setclass", "vw"},
    {0x77, "questclass", "vw"},
    {0x78, "collide", "w"},
    {0x7B, "heraldry", "w"},
    {0x7C, "fly", "w"},
};

struct FunctionInfo {
    std::string_view name;
    int argument_count;
};

// Indexed by function byte. Names come from the shipped script sources and are
// empty for functions no script uses; argument counts come from the interpreter.
constexpr std::array<FunctionInfo, 0x39> functions = {{
    {"flag", 1},        {"random", 1},      {"gender", 1},     {"race", 1},          {"class", 1},
    {"", 1},            {"", 1},            {"", 1},           {"", 2},              {"pflag", 1},
    {"wflag", 2},       {"haveitem", 1},    {"", 1},           {"gold", 1},          {"actitem", 0},
    {"", 0},            {"", 2},            {"pclevel", 0},    {"", 1},              {"atdest", 1},
    {"pclink", 1},      {"mymode", 0},      {"mytarget", 0},   {"", 0},              {"targetrange", 0},
    {"", 1},            {"hpnts", 1},       {"", 1},           {"", 1},              {"", 0},
    {"inventory", 1},   {"partyhaveitem", 1}, {"npcpflag", 2}, {"qflag", 2},         {"partyqflag", 2},
    {"", 2},            {"mbits", 1},       {"", 2},           {"", 2},              {"", 1},
    {"incombat", 1},    {"isally", 0},      {"fleenav", 1},    {"wtimer", 1},        {"globalflag", 1},
    {"myinstance", 0},  {"pcinbsp", 1},     {"pcrange", 0},    {"tflag", 1},         {"cflag", 1},
    {"qclass", 1},      {"checkclass", 3},  {"bflag", 1},      {"hellorder", 1},     {"hellguess", 2},
    {"hellcompare", 2}, {"hellvalue", 2},
}};

const OpcodeInfo* find_opcode(std::uint8_t opcode) {
    for (const auto& info : opcodes) {
        if (info.opcode == opcode) {
            return &info;
        }
    }
    return nullptr;
}

std::string hex(const char* format, unsigned value) {
    char text[16];
    std::snprintf(text, sizeof text, format, value);
    return text;
}

class Decoder {
public:
    explicit Decoder(std::span<const std::byte> bytecode) : reader_(bytecode) {}

    bool at_end() const { return reader_.at_end(); }
    std::size_t remaining() const { return reader_.remaining(); }
    std::uint8_t peek() const { return std::to_integer<std::uint8_t>(reader_.slice(reader_.position(), 1)[0]); }

    NpcInstruction next() {
        NpcInstruction instruction;
        instruction.offset = static_cast<std::uint32_t>(reader_.position());
        instruction.opcode = reader_.read<std::uint8_t>();
        const auto* info = find_opcode(instruction.opcode);
        if (info == nullptr) {
            throw FormatError("npc script: unknown opcode " + hex("%02X", instruction.opcode) + " at " +
                              hex("%04X", instruction.offset));
        }
        operands_ = &instruction.operands;
        for (const char letter : info->layout) {
            read_operand(letter);
        }
        instruction.size = static_cast<std::uint32_t>(reader_.position()) - instruction.offset;
        return instruction;
    }

private:
    void push(NpcOperand::Kind kind, std::int32_t value) { operands_->push_back({kind, value, 0, {}}); }

    void read_expression() {
        NpcOperand operand{NpcOperand::Kind::Call, 0, reader_.read<std::uint8_t>(), {}};
        if (operand.function >= functions.size()) {
            throw FormatError("npc script: unknown function " + hex("%02X", operand.function));
        }
        for (int i = 0; i < functions[operand.function].argument_count; ++i) {
            operand.arguments.push_back(reader_.read<std::int16_t>());
        }
        operands_->push_back(std::move(operand));
    }

    void read_targets(unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            push(NpcOperand::Kind::Target, reader_.read<std::uint16_t>());
        }
    }

    void read_operand(char letter) {
        switch (letter) {
        case 'b': push(NpcOperand::Kind::Byte, reader_.read<std::uint8_t>()); break;
        case 'w': push(NpcOperand::Kind::Word, reader_.read<std::int16_t>()); break;
        case 't': push(NpcOperand::Kind::Target, reader_.read<std::uint16_t>()); break;
        case 'm': push(NpcOperand::Kind::Message, reader_.read<std::int16_t>()); break;
        case 'k': push(NpcOperand::Kind::Keyword, reader_.read<std::int16_t>()); break;
        case 'c': push(NpcOperand::Kind::Comparison, reader_.read<std::uint8_t>()); break;
        case 'e': read_expression(); break;
        case 'v': {
            const auto kind = reader_.read<std::uint8_t>();
            if (kind == 0) {
                push(NpcOperand::Kind::Word, reader_.read<std::int16_t>());
            } else if (kind == 1) {
                read_expression();
            } else {
                // The interpreter reads any other kind as a value of 0 with no further bytes.
                push(NpcOperand::Kind::Word, 0);
            }
            break;
        }
        case 'Q': {
            const unsigned replies = reader_.read<std::uint8_t>();
            for (unsigned i = 0; i < replies + 1; ++i) {
                push(NpcOperand::Kind::Message, reader_.read<std::int16_t>());
            }
            break;
        }
        case 'R': read_targets(reader_.read<std::uint8_t>()); break;
        case 'S': {
            const unsigned cases = reader_.read<std::uint8_t>();
            read_expression();
            if (reader_.read<std::uint8_t>() != npc_opcode_goto) {
                throw FormatError("npc script: onexprgoto without its fallback goto");
            }
            read_targets(cases + 1);
            break;
        }
        default: throw FormatError("npc script: bad layout table");
        }
    }

    ByteReader reader_;
    std::vector<NpcOperand>* operands_ = nullptr;
};

std::string quoted(std::int32_t index, std::span<const std::string> strings) {
    if (index >= 0 && static_cast<std::size_t>(index) < strings.size()) {
        return " \"" + strings[static_cast<std::size_t>(index)] + "\"";
    }
    return " #" + std::to_string(index);
}

std::string format_call(const NpcOperand& operand) {
    const auto name = npc_function_name(operand.function);
    std::string text = name.empty() ? "func_" + hex("%02X", operand.function) : std::string(name);
    for (const auto argument : operand.arguments) {
        text += "(" + std::to_string(argument) + ")";
    }
    return text;
}

} // namespace

std::string_view npc_opcode_name(std::uint8_t opcode) {
    const auto* info = find_opcode(opcode);
    return info != nullptr ? info->name : std::string_view{};
}

std::string_view npc_function_name(std::uint8_t function) {
    return function < functions.size() ? functions[function].name : std::string_view{};
}

std::vector<std::uint16_t> npc_equipped_items(std::span<const NpcInstruction> script) {
    constexpr std::uint8_t equip_item = 0x6A;
    std::vector<std::uint16_t> items;
    for (const auto& instruction : script) {
        if (instruction.opcode != equip_item || instruction.operands.empty()) {
            continue;
        }
        const auto item = instruction.operands[0].value;
        if (item > 0 && item <= 0xFFFF && std::ranges::find(items, item) == items.end()) {
            items.push_back(static_cast<std::uint16_t>(item));
        }
    }
    return items;
}

std::vector<NpcInstruction> disassemble_npc_script(std::span<const std::byte> bytecode) {
    Decoder decoder(bytecode);
    std::vector<NpcInstruction> instructions;
    while (!decoder.at_end()) {
        // The compiler closes every script with END and one zero byte.
        if (decoder.remaining() == 1 && decoder.peek() == 0 && !instructions.empty() &&
            instructions.back().opcode == npc_opcode_end) {
            break;
        }
        instructions.push_back(decoder.next());
    }
    return instructions;
}

std::string format_npc_instruction(const NpcInstruction& instruction, std::span<const std::string> messages,
                                   std::span<const std::string> keywords) {
    static constexpr std::string_view comparisons[] = {"=", "!", "<", ">"};

    std::string text(npc_opcode_name(instruction.opcode));
    const bool is_condition = instruction.opcode == npc_opcode_if || instruction.opcode == npc_opcode_if_not;
    for (const auto& operand : instruction.operands) {
        switch (operand.kind) {
        case NpcOperand::Kind::Byte:
        case NpcOperand::Kind::Word: text += "(" + std::to_string(operand.value) + ")"; break;
        case NpcOperand::Kind::Target: text += " $" + hex("%04X", static_cast<unsigned>(operand.value)); break;
        case NpcOperand::Kind::Message: text += quoted(operand.value, messages); break;
        case NpcOperand::Kind::Keyword: text += quoted(operand.value, keywords); break;
        case NpcOperand::Kind::Comparison:
            text += " ";
            text += operand.value >= 0 && operand.value < 4 ? comparisons[static_cast<std::size_t>(operand.value)] : "?";
            text += " ";
            break;
        case NpcOperand::Kind::Call:
            if (!is_condition || &operand == &instruction.operands.front()) {
                text += " ";
            }
            text += format_call(operand);
            break;
        }
    }
    return text;
}

} // namespace odl::formats
