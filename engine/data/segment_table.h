#pragma once

#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// What the loader sets before it reads a segment's levels. Distances are in world units.
struct SegmentSettings {
    // The overworld has terrain where other segments have levels.
    bool terrain = false;
    // A file of the waterart folder. Empty when the segment keeps the texture in use.
    std::string water_texture;
    float view_distance = 0.0F;
    // The game's number for the rule that colours the fog: one of the table's `fog_colours`.
    std::uint8_t fog_colour = 0;
    // For the geometry the game transforms itself. Outside the terrain the Collector's
    // Edition scales the end by the view distance over 71680.
    float fog_start = 0.0F;
    float fog_end = 0.0F;
    // Direct3D's fog start and end.
    float device_fog_start = 0.0F;
    float device_fog_end = 0.0F;

    bool operator==(const SegmentSettings&) const = default;
};

// One level of a segment. Positions are in cells of 1024 world units.
struct SegmentLevel {
    static constexpr float cell_size = 1024.0F;

    std::string name;    // of the level's files
    std::string objects; // of its object file, which need not be the level's name
    std::int32_t x = 0;  // the position of the level's origin
    std::int32_t z = 0;
    // The footprint, relative to the origin. The game takes the first level whose
    // footprint holds a position as the level at that position.
    std::int32_t min_x = 0;
    std::int32_t min_z = 0;
    std::int32_t width = 0;
    std::int32_t depth = 0;
    // Overrides the segment's settings while the party is on this level. The terrain and
    // the water texture stay the segment's.
    std::optional<SegmentSettings> settings;

    bool operator==(const SegmentLevel&) const = default;
};

// The position the loader puts the party at, in world units, and its heading.
struct SegmentArrival {
    static constexpr std::uint16_t heading_units_per_turn = 1024;

    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t z = 0;
    std::uint16_t heading = 0;

    bool operator==(const SegmentArrival&) const = default;
};

// The creatures the game makes around the party at random (1.5C `004653f0`). The option of
// the game adds to each number. Times are in milliseconds.
struct SegmentEncounters {
    bool on = false;
    // From one check by the clock to the next.
    std::int32_t wait = 0;
    // How far the party walks from one check to the next, in world units.
    std::int32_t way = 0;
    // From the end of a fight to the next check by the clock.
    std::int32_t wait_after_fight = 0;
    // After creatures were made, the time that does not count towards the next ones.
    std::int32_t rest = 0;

    bool operator==(const SegmentEncounters&) const = default;
};

struct SegmentEntry {
    std::uint8_t number = 0;
    SegmentArrival arrival;

    bool operator==(const SegmentEntry&) const = default;
};

struct Segment {
    // In loading order. The scene tables count them from 1.
    std::vector<SegmentLevel> levels;
    // None for a segment number the loader does nothing for.
    std::optional<SegmentSettings> settings;
    // What the loader sets with them.
    SegmentEncounters encounters;
    // Where the party arrives unless something else places it. None where the loader
    // leaves the party's position as it was.
    std::optional<SegmentArrival> arrival;
    // Arrivals that go by the entry number the game holds, in ascending order of number.
    std::vector<SegmentEntry> entries;

    // The arrival for an entry number: its own, or else the segment's.
    std::optional<SegmentArrival> arrival_by(std::uint8_t entry) const;
    // The settings while the party is on a level, counted from 1: its own, or else the
    // segment's.
    const SegmentSettings& settings_on(std::size_t level) const;

    bool operator==(const Segment&) const = default;
};

// What one of the game's colour rules makes of the fog: red, green and blue, without
// daylight and in full daylight.
struct FogColour {
    using Rgb = std::array<std::uint8_t, 3>;

    Rgb night{};
    Rgb day{};

    // In between, each channel is interpolated linearly.
    Rgb at(float daylight) const;

    bool operator==(const FogColour&) const = default;
};

// The levels, settings and arrivals of every segment and the colours of their fog, which the
// importer takes from the game executable.
struct SegmentTable {
    static constexpr std::string_view file_name = "segments.odl";
    static constexpr std::size_t segment_count = 64;
    static constexpr std::size_t max_levels = 15;
    static constexpr std::size_t max_name_length = 31;
    static constexpr std::size_t hours_per_day = 24;

    SourceId source;
    std::vector<Segment> segments;
    // By the number of the colour rule.
    std::vector<FogColour> fog_colours;
    // How much daylight there is at each full hour, from 0 to 1.
    std::array<float, hours_per_day> daylight{};

    const Segment& segment(std::size_t number) const;
    // At a time of the day from 0 to 24. Between two full hours the daylight is interpolated linearly.
    float daylight_at(float time) const;

    static bool valid_name(std::string_view name);
    static bool valid_texture_name(std::string_view name);
    static bool valid_settings(const SegmentSettings& settings);
    static bool valid_arrival(const SegmentArrival& arrival);
    static SegmentTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
