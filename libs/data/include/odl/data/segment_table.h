#pragma once

#include "odl/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// One level of a segment. Places count cells of 1024 world units.
struct SegmentLevel {
    static constexpr float cell_size = 1024.0F;

    std::string name;    // of the level's files
    std::string objects; // of its object file, which need not be the level's name
    std::int32_t x = 0;  // where the level's origin stands
    std::int32_t z = 0;
    // The footprint, counted from the origin. The game takes the first level whose
    // footprint holds a position as the level at that position.
    std::int32_t min_x = 0;
    std::int32_t min_z = 0;
    std::int32_t width = 0;
    std::int32_t depth = 0;

    bool operator==(const SegmentLevel&) const = default;
};

struct Segment {
    // In loading order. The scene tables count them from 1.
    std::vector<SegmentLevel> levels;

    bool operator==(const Segment&) const = default;
};

// The levels of every segment, which the importer takes from the game executable.
struct SegmentTable {
    static constexpr std::string_view file_name = "segments.odl";
    static constexpr std::size_t segment_count = 64;
    static constexpr std::size_t max_levels = 15;
    static constexpr std::size_t max_name_length = 31;

    SourceId source;
    std::vector<Segment> segments;

    const Segment& segment(std::size_t number) const;

    static bool valid_name(std::string_view name);
    static SegmentTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
