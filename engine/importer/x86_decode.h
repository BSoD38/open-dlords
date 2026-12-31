#pragma once

#include "engine/importer/pe_image.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace odl::importer {

std::size_t x86_instruction_length(const PeImage& image, std::uint32_t address);

// What a linear sweep from a function's entry to its first RET finds.
struct X86Routine {
    // Bytes of arguments the RET pops off the stack.
    std::uint32_t stack_release = 0;
    std::vector<std::uint32_t> pushed_constants;
    // Tables of four-byte entries that an instruction indexes with a register.
    std::vector<std::uint32_t> indexed_tables;
    // The subset of `indexed_tables` that holds the targets of an indirect JMP.
    std::vector<std::uint32_t> jump_tables;
    std::vector<std::uint32_t> call_targets;
    // Addresses that a MOV loads a 32-bit register from.
    std::vector<std::uint32_t> loaded_globals;
};

X86Routine x86_read_routine(const PeImage& image, std::uint32_t entry);

// Caches `stack_release`, so that each routine is read only once.
class StackReleases {
public:
    explicit StackReleases(const PeImage& image) : image_(image) {}

    std::uint32_t of(std::uint32_t routine);

private:
    const PeImage& image_;
    std::unordered_map<std::uint32_t, std::uint32_t> known_;
};

// What a control-flow traversal from a function's entry finds, as far as each RET. An indirect JMP is
// followed to each entry of the jump table that it indexes.
struct X86Flow {
    // False when a path through the routine could not be followed to a RET: it leaves by an indirect JMP,
    // makes an indirect CALL, or contains something that cannot be decoded.
    bool complete = true;
    std::size_t instructions = 0;
    // Bytes of arguments that the last visited RET pops off the stack.
    std::uint32_t stack_release = 0;
    std::vector<std::uint32_t> call_targets;
    // The address of the CALL to each of `call_targets`.
    std::vector<std::uint32_t> call_sites;
    // Tables of four-byte entries that an instruction indexes with a register, once for
    // each instruction that does.
    std::vector<std::uint32_t> indexed_tables;
    // The same for tables of two-byte entries.
    std::vector<std::uint32_t> indexed_word_tables;
    // Immediates that a CMP compares something with.
    std::vector<std::uint32_t> compared_numbers;
    // Addresses whose content a MOV loads into a 32-bit register or a CMP compares with an
    // immediate: what the routine may branch on.
    std::vector<std::uint32_t> consulted_globals;
    // Whether the routine contains the x87 instruction for sine, cosine and square root.
    bool sine = false;
    bool cosine = false;
    bool square_root = false;
};

X86Flow x86_follow_routine(const PeImage& image, std::uint32_t entry);

} // namespace odl::importer
