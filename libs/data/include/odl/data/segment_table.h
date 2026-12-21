#pragma once

#include "odl/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <optional>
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

// What the loader sets before it reads a segment's levels. Distances are in world units.
struct SegmentSettings {
    // The overworld's terrain stands where other segments have levels.
    bool terrain = false;
    // A file of the waterart folder. Empty when the segment keeps the texture in use.
    std::string water_texture;
    float view_distance = 0.0F;
    // The game's number for the rule that colours the fog.
    std::uint8_t fog_colour = 0;
    // For what the game transforms itself. Outside the terrain the Collector's Edition
    // scales the end by the view distance over 71680.
    float fog_start = 0.0F;
    float fog_end = 0.0F;
    // Direct3D's fog start and end.
    float device_fog_start = 0.0F;
    float device_fog_end = 0.0F;

    bool operator==(const SegmentSettings&) const = default;
};

struct Segment {
    // In loading order. The scene tables count them from 1.
    std::vector<SegmentLevel> levels;
    // None for a segment number the loader does nothing for.
    std::optional<SegmentSettings> settings;

    bool operator==(const Segment&) const = default;
};

// The levels and settings of every segment, which the importer takes from the game executable.
struct SegmentTable {
    static constexpr std::string_view file_name = "segments.odl";
    static constexpr std::size_t segment_count = 64;
    static constexpr std::size_t max_levels = 15;
    static constexpr std::size_t max_name_length = 31;

    SourceId source;
    std::vector<Segment> segments;

    const Segment& segment(std::size_t number) const;

    static bool valid_name(std::string_view name);
    static bool valid_texture_name(std::string_view name);
    static bool valid_settings(const SegmentSettings& settings);
    static SegmentTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
