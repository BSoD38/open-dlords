#pragma once

#include "odl/importer/pe_image.h"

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

} // namespace odl::importer
