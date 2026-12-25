#include "engine/formats/gr2_compression.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>

namespace odl::formats::gr2 {

namespace {

constexpr std::uint32_t lengths_in_a_group = 16;
constexpr std::uint32_t length_groups = 4;
constexpr std::uint32_t first_long_length = 61;
constexpr std::array<std::uint32_t, 4> long_lengths{128, 192, 256, 512};

} // namespace

std::uint32_t RunSettings::distinct_lengths_after(std::uint32_t length_symbol) const {
    const std::uint32_t group = std::min(length_symbol / lengths_in_a_group, length_groups - 1);
    return (distinct_lengths >> ((length_groups - 1 - group) * 8)) & 0xFF;
}

std::uint32_t copy_length(std::uint32_t length_symbol) {
    return length_symbol < first_long_length ? length_symbol + 1 : long_lengths.at(length_symbol - first_long_length);
}

std::size_t SectionRuns::end_of(std::size_t run) const {
    const std::uint32_t ends[run_count] = {first_16bit, first_8bit, size};
    return std::min(ends[run], size);
}

std::array<RunSettings, run_count> read_run_settings(std::span<const std::byte> compressed) {
    if (compressed.size() < run_count * RunSettings::serialized_size) {
        throw FormatError("gr2: a compressed section that is too short");
    }
    ByteReader reader(compressed);
    std::array<RunSettings, run_count> settings;
    for (auto& run : settings) {
        const auto limits = reader.read<std::uint32_t>();
        const auto distinct = reader.read<std::uint32_t>();
        run.literal_limit = limits & 0x1FF;
        run.max_distance = limits >> 9;
        run.distinct_literals = distinct & 0x1FF;
        run.distinct_distances = distinct >> 9;
        run.distinct_lengths = reader.read<std::uint32_t>();
    }
    return settings;
}

std::span<const std::byte> compressed_stream(std::span<const std::byte> compressed) {
    return compressed.subspan(run_count * RunSettings::serialized_size);
}

} // namespace odl::formats::gr2
