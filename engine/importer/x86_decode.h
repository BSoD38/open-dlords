#pragma once

#include "engine/importer/pe_image.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace odl::importer {

std::size_t x86_instruction_length(const PeImage& image, std::uint32_t address);

// What reading on from a function's entry to its first RET shows.
struct X86Routine {
    // Bytes of arguments the RET takes off the stack.
    std::uint32_t stack_release = 0;
    std::vector<std::uint32_t> pushed_constants;
    // Tables of four-byte entries that an instruction picks from with a register.
    std::vector<std::uint32_t> indexed_tables;
    // Those of them that hold the places a JMP goes to.
    std::vector<std::uint32_t> jump_tables;
    std::vector<std::uint32_t> call_targets;
    // Addresses that a MOV loads a 32-bit register from.
    std::vector<std::uint32_t> loaded_globals;
};

X86Routine x86_read_routine(const PeImage& image, std::uint32_t entry);

// What following every jump from a function's entry shows, as far as each RET.
struct X86Flow {
    // False when a way through the routine could not be followed to a RET: it leaves by a
    // register or memory, calls through one, or holds what cannot be decoded.
    bool whole = true;
    std::size_t instructions = 0;
    // Bytes of arguments that the RET met last takes off the stack.
    std::uint32_t stack_release = 0;
    std::vector<std::uint32_t> call_targets;
    // Where the CALL to each of `call_targets` lies.
    std::vector<std::uint32_t> call_sites;
    // Tables of four-byte entries that an instruction picks from with a register, once for
    // each instruction that does.
    std::vector<std::uint32_t> indexed_tables;
    // Numbers that a CMP holds something against.
    std::vector<std::uint32_t> compared_numbers;
    // Addresses whose content a MOV loads into a 32-bit register or a CMP holds against a
    // number: what the routine may go one way or another by.
    std::vector<std::uint32_t> consulted_globals;
    // Whether it holds the processor's own instruction for each.
    bool sine = false;
    bool cosine = false;
    bool square_root = false;
};

X86Flow x86_follow_routine(const PeImage& image, std::uint32_t entry);

} // namespace odl::importer
