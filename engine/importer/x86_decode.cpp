#include "engine/importer/x86_decode.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <unordered_set>

namespace odl::importer {

using formats::FormatError;

namespace {

enum Shape : std::uint8_t {
    Plain = 0,
    ModRm = 1,
    Imm8 = 2,
    Imm16 = 4,
    ImmOperand = 8, // 2 or 4 bytes, by operand size
    ImmAddress = 16, // 4 bytes: the address-size prefix is refused
    Prefix = 32,
    Unknown = 64,
};

constexpr std::size_t instruction_limit = 100'000;
constexpr std::size_t followed_instruction_limit = 20'000;
constexpr std::size_t maximum_length = 15;
constexpr std::size_t longest_jump_table = 256;
constexpr std::uint32_t farthest_jump_from_entry = 0x10000;

constexpr std::array<std::uint8_t, 256> one_byte_shapes() {
    std::array<std::uint8_t, 256> shapes{};
    for (int opcode = 0; opcode < 0x40; ++opcode) {
        const int form = opcode & 7;
        shapes[opcode] = form < 4 ? ModRm : form == 4 ? Imm8 : form == 5 ? ImmOperand : Plain;
    }
    for (const int prefix : {0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67, 0xF0, 0xF2, 0xF3}) {
        shapes[prefix] = Prefix;
    }
    shapes[0x0F] = Unknown;
    shapes[0x62] = shapes[0x63] = ModRm;
    shapes[0x68] = ImmOperand;
    shapes[0x69] = ModRm | ImmOperand;
    shapes[0x6A] = Imm8;
    shapes[0x6B] = ModRm | Imm8;
    for (int opcode = 0x70; opcode < 0x80; ++opcode) {
        shapes[opcode] = Imm8;
    }
    shapes[0x80] = shapes[0x82] = shapes[0x83] = ModRm | Imm8;
    shapes[0x81] = ModRm | ImmOperand;
    for (int opcode = 0x84; opcode < 0x90; ++opcode) {
        shapes[opcode] = ModRm;
    }
    shapes[0x9A] = shapes[0xEA] = Imm16 | ImmOperand;
    for (int opcode = 0xA0; opcode < 0xA4; ++opcode) {
        shapes[opcode] = ImmAddress;
    }
    shapes[0xA8] = Imm8;
    shapes[0xA9] = ImmOperand;
    for (int opcode = 0xB0; opcode < 0xB8; ++opcode) {
        shapes[opcode] = Imm8;
        shapes[opcode + 8] = ImmOperand;
    }
    shapes[0xC0] = shapes[0xC1] = shapes[0xC6] = ModRm | Imm8;
    shapes[0xC2] = shapes[0xCA] = Imm16;
    shapes[0xC4] = shapes[0xC5] = ModRm;
    shapes[0xC7] = ModRm | ImmOperand;
    shapes[0xC8] = Imm16 | Imm8;
    shapes[0xCD] = shapes[0xD4] = shapes[0xD5] = Imm8;
    for (int opcode = 0xD0; opcode < 0xD4; ++opcode) {
        shapes[opcode] = ModRm;
    }
    for (int opcode = 0xD8; opcode < 0xE0; ++opcode) {
        shapes[opcode] = ModRm;
    }
    for (int opcode = 0xE0; opcode < 0xE8; ++opcode) {
        shapes[opcode] = Imm8;
    }
    shapes[0xE8] = shapes[0xE9] = ImmOperand;
    shapes[0xEB] = Imm8;
    // F6 and F7 take an immediate only for TEST, which the decoder adds.
    shapes[0xF6] = shapes[0xF7] = shapes[0xFE] = shapes[0xFF] = ModRm;
    return shapes;
}

constexpr std::array<std::uint8_t, 256> two_byte_shapes() {
    std::array<std::uint8_t, 256> shapes{};
    for (auto& shape : shapes) {
        shape = ModRm;
    }
    for (const int opcode : {0x05, 0x06, 0x07, 0x08, 0x09, 0x0B, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x77, 0xA0, 0xA1,
                             0xA2, 0xA8, 0xA9, 0xAA}) {
        shapes[opcode] = Plain;
    }
    for (int opcode = 0x80; opcode < 0x90; ++opcode) {
        shapes[opcode] = ImmOperand;
    }
    for (int opcode = 0xC8; opcode < 0xD0; ++opcode) {
        shapes[opcode] = Plain;
    }
    for (const int opcode : {0x70, 0x71, 0x72, 0x73, 0xA4, 0xAC, 0xBA, 0xC2, 0xC4, 0xC5, 0xC6}) {
        shapes[opcode] = ModRm | Imm8;
    }
    for (const int opcode : {0x04, 0x0A, 0x0C, 0x0E, 0x0F, 0x24, 0x25, 0x26, 0x27, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B,
                             0x3C, 0x3D, 0x3E, 0x3F}) {
        shapes[opcode] = Unknown;
    }
    return shapes;
}

constexpr auto one_byte = one_byte_shapes();
constexpr auto two_byte = two_byte_shapes();

struct Decoded {
    std::size_t length = 0;
    std::uint8_t opcode = 0;
    bool two_byte_opcode = false;
    std::uint32_t immediate = 0;
    std::optional<std::uint32_t> indexed_table;
    std::optional<std::uint32_t> indexed_word_table;
    bool jumps_through_table = false;
    std::optional<std::uint32_t> loaded_global;
    std::optional<std::uint32_t> compared_global;
    std::optional<std::uint8_t> modrm;
};

[[noreturn]] void undecodable(std::uint32_t address) {
    char text[64];
    std::snprintf(text, sizeof text, "x86: cannot decode the instruction at %08x", static_cast<unsigned>(address));
    throw FormatError(text);
}

Decoded decode(const PeImage& image, std::uint32_t address) {
    std::uint32_t at = address;
    int operand_bytes = 4;
    std::uint8_t opcode = image.byte_at(at++);
    while (one_byte[opcode] == Prefix) {
        if (opcode == 0x67 || at - address >= maximum_length) {
            undecodable(address);
        }
        if (opcode == 0x66) {
            operand_bytes = 2;
        }
        opcode = image.byte_at(at++);
    }

    Decoded decoded;
    std::uint8_t shape = one_byte[opcode];
    if (opcode == 0x0F) {
        decoded.two_byte_opcode = true;
        opcode = image.byte_at(at++);
        shape = two_byte[opcode];
    }
    if (shape == Unknown) {
        undecodable(address);
    }
    decoded.opcode = opcode;

    if ((shape & ModRm) != 0) {
        const std::uint8_t modrm = image.byte_at(at++);
        decoded.modrm = modrm;
        const int mode = modrm >> 6;
        const int rm = modrm & 7;
        if (mode != 3 && rm == 4) {
            const std::uint8_t sib = image.byte_at(at++);
            if (mode == 0 && (sib & 7) == 5) {
                const bool has_index = ((sib >> 3) & 7) != 4;
                const bool index_times_four = (sib >> 6) == 2 && has_index;
                if ((sib >> 6) == 1 && has_index) {
                    decoded.indexed_word_table = image.number_at(at);
                }
                if (index_times_four) {
                    decoded.indexed_table = image.number_at(at);
                    decoded.jumps_through_table = !decoded.two_byte_opcode && opcode == 0xFF && ((modrm >> 3) & 7) == 4;
                }
                at += 4;
            }
        } else if (mode == 0 && rm == 5) {
            if (opcode == 0x8B && !decoded.two_byte_opcode && operand_bytes == 4) {
                decoded.loaded_global = image.number_at(at);
            }
            const bool with_a_number = opcode == 0x80 || opcode == 0x81 || opcode == 0x83;
            if (with_a_number && !decoded.two_byte_opcode && ((modrm >> 3) & 7) == 7) {
                decoded.compared_global = image.number_at(at);
            }
            at += 4;
        }
        at += mode == 1 ? 1 : mode == 2 ? 4 : 0;
        const bool is_test = ((modrm >> 3) & 7) < 2;
        if (!decoded.two_byte_opcode && is_test && (opcode == 0xF6 || opcode == 0xF7)) {
            shape |= opcode == 0xF6 ? Imm8 : ImmOperand;
        }
    }

    std::uint32_t immediate_bytes = 0;
    immediate_bytes += (shape & Imm8) != 0 ? 1 : 0;
    immediate_bytes += (shape & Imm16) != 0 ? 2 : 0;
    immediate_bytes += (shape & ImmOperand) != 0 ? static_cast<std::uint32_t>(operand_bytes) : 0;
    immediate_bytes += (shape & ImmAddress) != 0 ? 4 : 0;
    decoded.immediate = image.number_at(at, std::min<std::uint32_t>(immediate_bytes, 4));
    if (opcode == 0xA1 && !decoded.two_byte_opcode && operand_bytes == 4) {
        decoded.loaded_global = decoded.immediate;
    }
    at += immediate_bytes;
    decoded.length = at - address;
    return decoded;
}

} // namespace

std::size_t x86_instruction_length(const PeImage& image, std::uint32_t address) {
    return decode(image, address).length;
}

X86Routine x86_read_routine(const PeImage& image, std::uint32_t entry) {
    X86Routine routine;
    std::uint32_t address = entry;
    for (std::size_t count = 0; count < instruction_limit; ++count) {
        const auto instruction = decode(image, address);
        if (!instruction.two_byte_opcode) {
            if (instruction.opcode == 0xC3) {
                return routine;
            }
            if (instruction.opcode == 0xC2) {
                routine.stack_release = instruction.immediate;
                return routine;
            }
            if (instruction.opcode == 0x68 && instruction.length == 5) {
                routine.pushed_constants.push_back(instruction.immediate);
            }
            if (instruction.opcode == 0xE8 && instruction.length == 5) {
                routine.call_targets.push_back(address + 5 + instruction.immediate);
            }
        }
        if (instruction.indexed_table) {
            routine.indexed_tables.push_back(*instruction.indexed_table);
            if (instruction.jumps_through_table) {
                routine.jump_tables.push_back(*instruction.indexed_table);
            }
        }
        if (instruction.loaded_global) {
            routine.loaded_globals.push_back(*instruction.loaded_global);
        }
        address += static_cast<std::uint32_t>(instruction.length);
    }
    throw FormatError("x86: no return found after a function entry");
}

std::uint32_t StackReleases::of(std::uint32_t routine) {
    auto found = known_.find(routine);
    if (found == known_.end()) {
        found = known_.emplace(routine, x86_read_routine(image_, routine).stack_release).first;
    }
    return found->second;
}

namespace {

// The entries of a routine's jump table. It ends at the first entry that does not lead into the routine.
std::vector<std::uint32_t> jump_targets(const PeImage& image, std::uint32_t table, std::uint32_t entry) {
    std::vector<std::uint32_t> targets;
    for (; image.section_at(table) != nullptr && image.section_at(table + 3) != nullptr; table += 4) {
        const auto target = image.number_at(table);
        if (target < entry || target - entry > farthest_jump_from_entry || targets.size() == longest_jump_table) {
            break;
        }
        targets.push_back(target);
    }
    return targets;
}

} // namespace

X86Flow x86_follow_routine(const PeImage& image, std::uint32_t entry) {
    X86Flow flow;
    std::vector<std::uint32_t> to_follow{entry};
    std::unordered_set<std::uint32_t> met;
    const auto relative = [](const Decoded& instruction, std::uint32_t address) {
        const auto next = address + static_cast<std::uint32_t>(instruction.length);
        const bool short_form = !instruction.two_byte_opcode && instruction.opcode != 0xE8 && instruction.opcode != 0xE9;
        return next + (short_form ? static_cast<std::uint32_t>(static_cast<std::int8_t>(instruction.immediate))
                                  : instruction.immediate);
    };
    while (!to_follow.empty()) {
        std::uint32_t address = to_follow.back();
        to_follow.pop_back();
        while (met.insert(address).second) {
            if (flow.instructions == followed_instruction_limit) {
                flow.complete = false;
                return flow;
            }
            Decoded instruction;
            try {
                instruction = decode(image, address);
            } catch (const FormatError&) {
                flow.complete = false;
                break;
            }
            ++flow.instructions;
            const std::uint8_t opcode = instruction.opcode;
            const int operation = instruction.modrm ? (*instruction.modrm >> 3) & 7 : 0;
            if (instruction.indexed_table) {
                flow.indexed_tables.push_back(*instruction.indexed_table);
            }
            if (instruction.indexed_word_table) {
                flow.indexed_word_tables.push_back(*instruction.indexed_word_table);
            }
            for (const auto& consulted : {instruction.loaded_global, instruction.compared_global}) {
                if (consulted) {
                    flow.consulted_globals.push_back(*consulted);
                }
            }
            if (instruction.two_byte_opcode) {
                if (opcode >= 0x80 && opcode <= 0x8F) {
                    to_follow.push_back(relative(instruction, address));
                }
                address += static_cast<std::uint32_t>(instruction.length);
                continue;
            }
            if (opcode == 0xC3 || opcode == 0xC2) {
                flow.stack_release = opcode == 0xC2 ? instruction.immediate : 0;
                break;
            }
            if (opcode == 0xE9 || opcode == 0xEB) {
                address = relative(instruction, address);
                continue;
            }
            if (opcode == 0xFF && operation >= 2 && operation <= 5) {
                flow.complete = false;
                if (operation == 4 && instruction.indexed_table) {
                    const auto targets = jump_targets(image, *instruction.indexed_table, entry);
                    to_follow.insert(to_follow.end(), targets.begin(), targets.end());
                }
                if (operation >= 4) {
                    break;
                }
            }
            if (opcode == 0xE8) {
                flow.call_targets.push_back(relative(instruction, address));
                flow.call_sites.push_back(address);
            } else if ((opcode >= 0x70 && opcode <= 0x7F) || (opcode >= 0xE0 && opcode <= 0xE3)) {
                to_follow.push_back(relative(instruction, address));
            } else if (opcode == 0x3D || ((opcode == 0x81 || opcode == 0x83) && operation == 7)) {
                flow.compared_numbers.push_back(opcode == 0x83 ? static_cast<std::uint32_t>(static_cast<std::int8_t>(
                                                                     instruction.immediate))
                                                               : instruction.immediate);
            } else if (opcode == 0xD9 && instruction.modrm) {
                flow.sine = flow.sine || *instruction.modrm == 0xFE;
                flow.cosine = flow.cosine || *instruction.modrm == 0xFF;
                flow.square_root = flow.square_root || *instruction.modrm == 0xFA;
            }
            address += static_cast<std::uint32_t>(instruction.length);
        }
    }
    return flow;
}

} // namespace odl::importer
