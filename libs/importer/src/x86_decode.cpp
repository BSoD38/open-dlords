#include "odl/importer/x86_decode.h"

#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>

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
constexpr std::size_t maximum_length = 15;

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
    bool jumps_through_table = false;
    std::optional<std::uint32_t> loaded_global;
};

[[noreturn]] void undecodable(std::uint32_t address) {
    char text[64];
    std::snprintf(text, sizeof text, "x86: cannot decode the instruction at %08x", static_cast<unsigned>(address));
    throw FormatError(text);
}

std::uint32_t little_endian(const PeImage& image, std::uint32_t address, std::uint32_t bytes) {
    std::uint32_t value = 0;
    for (std::uint32_t i = 0; i < bytes; ++i) {
        value |= std::uint32_t{image.byte_at(address + i)} << (8 * i);
    }
    return value;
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
        const int mode = modrm >> 6;
        const int rm = modrm & 7;
        if (mode != 3 && rm == 4) {
            const std::uint8_t sib = image.byte_at(at++);
            if (mode == 0 && (sib & 7) == 5) {
                const bool index_times_four = (sib >> 6) == 2 && ((sib >> 3) & 7) != 4;
                if (index_times_four) {
                    decoded.indexed_table = little_endian(image, at, 4);
                    decoded.jumps_through_table = !decoded.two_byte_opcode && opcode == 0xFF && ((modrm >> 3) & 7) == 4;
                }
                at += 4;
            }
        } else if (mode == 0 && rm == 5) {
            if (opcode == 0x8B && !decoded.two_byte_opcode && operand_bytes == 4) {
                decoded.loaded_global = little_endian(image, at, 4);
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
    decoded.immediate = little_endian(image, at, std::min<std::uint32_t>(immediate_bytes, 4));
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

} // namespace odl::importer
