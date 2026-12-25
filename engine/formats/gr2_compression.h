#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats::gr2 {

// A compressed section is three consecutive runs coded as one stream: the section's 32-bit data, its
// 16-bit data and its 8-bit data. Each run is LZ77-coded: literals and copies of bytes that came before.
inline constexpr std::size_t run_count = 3;

struct RunSettings {
    static constexpr std::size_t serialized_size = 12;

    std::uint32_t literal_limit = 0;     // every literal is below it
    std::uint32_t max_distance = 0;             // the largest distance back to a copy's source
    std::uint32_t distinct_literals = 0;
    std::uint32_t distinct_distances = 0;  // of the part of the distance that each compression codes separately
    std::uint32_t distinct_lengths = 0;  // one byte for each group of sixteen length symbols, last group first

    std::uint32_t distinct_lengths_after(std::uint32_t length_symbol) const;
};

// What follows a copy or a literal is coded in the context of the previous length symbol: 0 is a literal.
inline constexpr std::uint32_t length_symbols = 65;
std::uint32_t copy_length(std::uint32_t length_symbol);

struct SectionRuns {
    std::uint32_t first_16bit = 0;
    std::uint32_t first_8bit = 0;
    std::uint32_t size = 0;

    std::size_t end_of(std::size_t run) const;
};

std::array<RunSettings, run_count> read_run_settings(std::span<const std::byte> compressed);
std::span<const std::byte> compressed_stream(std::span<const std::byte> compressed);

std::vector<std::byte> decompress_oodle0(std::span<const std::byte> compressed, const SectionRuns& runs);
std::vector<std::byte> decompress_oodle1(std::span<const std::byte> compressed, const SectionRuns& runs);

} // namespace odl::formats::gr2
