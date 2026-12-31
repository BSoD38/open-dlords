#include "engine/data/segment_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'S'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 6;

enum SegmentFlag : std::uint8_t {
    HasSettings = 1,
    Terrain = 2,
    HasArrival = 4,
};

constexpr std::size_t max_entries = 255;
constexpr std::size_t max_fog_colours = 255;

void append_name(std::vector<std::byte>& file, std::string_view name) {
    if (!SegmentTable::valid_name(name)) {
        throw FormatError("segment table: a level has no usable name");
    }
    append_text(file, name);
}

std::string read_name(ByteReader& reader) {
    auto name = read_text(reader);
    if (!SegmentTable::valid_name(name)) {
        throw FormatError("segment table: a level has no usable name");
    }
    return name;
}

template <typename Settings, typename Field>
void each_distance(Settings& settings, Field&& field) {
    field(settings.fog_start);
    field(settings.fog_end);
    field(settings.device_fog_start);
    field(settings.device_fog_end);
}

template <typename Encounters, typename Field>
void each_number(Encounters& encounters, Field&& field) {
    field(encounters.wait);
    field(encounters.distance);
    field(encounters.wait_after_fight);
    field(encounters.rest);
}

void append_view(std::vector<std::byte>& file, const SegmentSettings& settings) {
    append_float(file, settings.view_distance);
    append(file, settings.fog_colour, 1);
    each_distance(settings, [&file](float value) { append_float(file, value); });
}

void read_view(ByteReader& reader, SegmentSettings& settings) {
    settings.view_distance = reader.read<float>();
    settings.fog_colour = reader.read<std::uint8_t>();
    each_distance(settings, [&reader](float& value) { value = reader.read<float>(); });
}

void append_arrival(std::vector<std::byte>& file, const SegmentArrival& arrival) {
    for (const auto place : {arrival.x, arrival.y, arrival.z}) {
        append(file, static_cast<std::uint32_t>(place), 4);
    }
    append(file, arrival.heading, 2);
}

SegmentArrival read_arrival(ByteReader& reader) {
    SegmentArrival arrival;
    arrival.x = reader.read<std::int32_t>();
    arrival.y = reader.read<std::int32_t>();
    arrival.z = reader.read<std::int32_t>();
    arrival.heading = reader.read<std::uint16_t>();
    return arrival;
}

void require_whole_arrivals(const Segment& segment) {
    const auto& entries = segment.entries;
    const auto out_of_order = [](const SegmentEntry& a, const SegmentEntry& b) { return a.number >= b.number; };
    const bool entries_in_order = std::adjacent_find(entries.begin(), entries.end(), out_of_order) == entries.end();
    const bool arrivals_valid =
        (!segment.arrival || SegmentTable::valid_arrival(*segment.arrival)) &&
        std::all_of(entries.begin(), entries.end(),
                    [](const SegmentEntry& entry) { return SegmentTable::valid_arrival(entry.arrival); });
    if (entries.size() > max_entries || !entries_in_order || !arrivals_valid) {
        throw FormatError("segment table: a segment has arrivals that make no sense");
    }
}

void require_valid(const Segment& segment) {
    if (segment.levels.size() > SegmentTable::max_levels) {
        throw FormatError("segment table: too many levels in a segment");
    }
    if (!segment.settings) {
        if (!segment.levels.empty()) {
            throw FormatError("segment table: a segment has levels and no settings");
        }
        if (segment.arrival || !segment.entries.empty()) {
            throw FormatError("segment table: a segment has arrivals and no settings");
        }
        if (segment.encounters != SegmentEncounters{}) {
            throw FormatError("segment table: a segment has encounters and no settings");
        }
        return;
    }
    require_whole_arrivals(segment);
    if (!SegmentTable::valid_settings(*segment.settings)) {
        throw FormatError("segment table: a segment has settings that make no sense");
    }
    if (segment.settings->terrain && !segment.levels.empty()) {
        throw FormatError("segment table: a segment has both terrain and levels");
    }
    for (const auto& level : segment.levels) {
        const bool own_settings_valid =
            !level.settings || (SegmentTable::valid_settings(*level.settings) && !level.settings->terrain &&
                                level.settings->water_texture == segment.settings->water_texture);
        if (!own_settings_valid) {
            throw FormatError("segment table: a level has settings that make no sense");
        }
    }
}

void require_whole_fog(const SegmentTable& table) {
    const bool daylight_valid = std::all_of(table.daylight.begin(), table.daylight.end(), [](float share) {
        return share >= 0.0F && share <= 1.0F;
    });
    if (table.fog_colours.size() > max_fog_colours || !daylight_valid) {
        throw FormatError("segment table: fog colours or daylight that make no sense");
    }
    const auto held = [&table](const std::optional<SegmentSettings>& settings) {
        return !settings || settings->fog_colour < table.fog_colours.size();
    };
    for (const auto& segment : table.segments) {
        const bool levels_held = std::all_of(segment.levels.begin(), segment.levels.end(),
                                             [&held](const SegmentLevel& level) { return held(level.settings); });
        if (!held(segment.settings) || !levels_held) {
            throw FormatError("segment table: a segment has a fog colour that the table does not hold");
        }
    }
}

template <typename Level, typename Field>
void each_place_field(Level& level, Field&& field) {
    field(level.x);
    field(level.z);
    field(level.min_x);
    field(level.min_z);
    field(level.width);
    field(level.depth);
}

} // namespace

std::optional<SegmentArrival> Segment::arrival_by(std::uint8_t entry) const {
    const auto found = std::find_if(entries.begin(), entries.end(),
                                    [entry](const SegmentEntry& candidate) { return candidate.number == entry; });
    return found != entries.end() ? found->arrival : arrival;
}

const SegmentSettings& Segment::settings_on(std::size_t level) const {
    if (level < 1 || level > levels.size()) {
        throw FormatError("segment table: no such level");
    }
    const auto& own = levels[level - 1].settings;
    // A segment with levels has settings.
    return own ? *own : settings.value();
}

FogColour::Rgb FogColour::at(float daylight) const {
    const float share = std::clamp(daylight, 0.0F, 1.0F);
    Rgb colour{};
    for (std::size_t part = 0; part < colour.size(); ++part) {
        const float between = static_cast<float>(night[part]) +
                              share * (static_cast<float>(day[part]) - static_cast<float>(night[part]));
        colour[part] = static_cast<std::uint8_t>(std::lround(between));
    }
    return colour;
}

float SegmentTable::daylight_at(float time) const {
    if (!(time >= 0.0F && time <= static_cast<float>(hours_per_day))) {
        throw FormatError("segment table: no such time of the day");
    }
    const auto hour = static_cast<std::size_t>(time);
    const float from = daylight[hour % hours_per_day];
    const float to = daylight[(hour + 1) % hours_per_day];
    return from + (time - static_cast<float>(hour)) * (to - from);
}

const Segment& SegmentTable::segment(std::size_t number) const {
    if (number >= segments.size()) {
        throw FormatError("segment table: no such segment");
    }
    return segments[number];
}

bool SegmentTable::valid_name(std::string_view name) {
    const auto usable = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    };
    return !name.empty() && name.size() <= max_name_length && std::all_of(name.begin(), name.end(), usable);
}

bool SegmentTable::valid_texture_name(std::string_view name) {
    const auto dot = name.find('.');
    return dot != std::string_view::npos && valid_name(name.substr(0, dot)) && valid_name(name.substr(dot + 1)) &&
           name.size() <= max_name_length;
}

bool SegmentTable::valid_settings(const SegmentSettings& settings) {
    const auto range = [](float start, float end) {
        return std::isfinite(start) && std::isfinite(end) && start >= 0.0F && start < end;
    };
    return (settings.water_texture.empty() || valid_texture_name(settings.water_texture)) &&
           std::isfinite(settings.view_distance) && settings.view_distance > 0.0F &&
           range(settings.fog_start, settings.fog_end) && range(settings.device_fog_start, settings.device_fog_end);
}

bool SegmentTable::valid_arrival(const SegmentArrival& arrival) {
    return arrival.heading < SegmentArrival::heading_units_per_turn;
}

SegmentTable SegmentTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SegmentTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "segment table");
    if (reader.read<std::uint32_t>() != segment_count) {
        throw FormatError("segment table: unexpected number of segments");
    }
    table.segments.resize(segment_count);
    for (auto& segment : table.segments) {
        const auto flags = reader.read<std::uint8_t>();
        const bool has_settings = (flags & HasSettings) != 0;
        if ((flags & ~(HasSettings | Terrain | HasArrival)) != 0 || (!has_settings && flags != 0)) {
            throw FormatError("segment table: a segment of a kind the reader does not know");
        }
        if (has_settings) {
            auto& settings = segment.settings.emplace();
            settings.terrain = (flags & Terrain) != 0;
            settings.water_texture = read_text(reader);
            read_view(reader, settings);
            const auto on = reader.read<std::uint8_t>();
            if (on > 1) {
                throw FormatError("segment table: encounters that are neither on nor off");
            }
            segment.encounters.on = on == 1;
            each_number(segment.encounters, [&reader](std::int32_t& value) { value = reader.read<std::int32_t>(); });
        }
        const std::size_t level_count = reader.read<std::uint8_t>();
        if (level_count > max_levels) {
            throw FormatError("segment table: too many levels in a segment");
        }
        segment.levels.resize(level_count);
        for (auto& level : segment.levels) {
            level.name = read_name(reader);
            level.objects = read_name(reader);
            each_place_field(level, [&reader](std::int32_t& value) { value = reader.read<std::int32_t>(); });
            if (level.width <= 0 || level.depth <= 0) {
                throw FormatError("segment table: a level has no footprint");
            }
            const auto has_own_settings = reader.read<std::uint8_t>();
            if (has_own_settings > 1 || (has_own_settings == 1 && !segment.settings)) {
                throw FormatError("segment table: a level has settings that make no sense");
            }
            if (has_own_settings == 1) {
                level.settings = segment.settings;
                read_view(reader, *level.settings);
            }
        }
        if ((flags & HasArrival) != 0) {
            segment.arrival = read_arrival(reader);
        }
        if (has_settings) {
            segment.entries.resize(reader.read<std::uint8_t>());
            for (auto& entry : segment.entries) {
                entry.number = reader.read<std::uint8_t>();
                entry.arrival = read_arrival(reader);
            }
        }
        require_valid(segment);
    }
    table.fog_colours.resize(reader.read<std::uint8_t>());
    for (auto& colour : table.fog_colours) {
        for (auto* rgb : {&colour.night, &colour.day}) {
            for (auto& part : *rgb) {
                part = reader.read<std::uint8_t>();
            }
        }
    }
    for (auto& share : table.daylight) {
        share = reader.read<float>();
    }
    require_whole_fog(table);
    if (!reader.at_end()) {
        throw FormatError("segment table: data after the daylight");
    }
    return table;
}

std::vector<std::byte> SegmentTable::serialize() const {
    if (segments.size() != segment_count) {
        throw FormatError("segment table: unexpected number of segments");
    }
    require_whole_fog(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, segment_count, 4);
    for (const auto& segment : segments) {
        require_valid(segment);
        if (const auto& settings = segment.settings) {
            append(file, HasSettings | (settings->terrain ? Terrain : 0) | (segment.arrival ? HasArrival : 0), 1);
            append_text(file, settings->water_texture);
            append_view(file, *settings);
            append(file, segment.encounters.on ? 1 : 0, 1);
            each_number(segment.encounters,
                        [&file](std::int32_t value) { append(file, static_cast<std::uint32_t>(value), 4); });
        } else {
            append(file, 0, 1);
        }
        append(file, segment.levels.size(), 1);
        for (const auto& level : segment.levels) {
            if (level.width <= 0 || level.depth <= 0) {
                throw FormatError("segment table: a level has no footprint");
            }
            append_name(file, level.name);
            append_name(file, level.objects);
            each_place_field(level, [&file](std::int32_t value) { append(file, static_cast<std::uint32_t>(value), 4); });
            append(file, level.settings ? 1 : 0, 1);
            if (level.settings) {
                append_view(file, *level.settings);
            }
        }
        if (segment.arrival) {
            append_arrival(file, *segment.arrival);
        }
        if (segment.settings) {
            append(file, segment.entries.size(), 1);
            for (const auto& entry : segment.entries) {
                append(file, entry.number, 1);
                append_arrival(file, entry.arrival);
            }
        }
    }
    append(file, fog_colours.size(), 1);
    for (const auto& colour : fog_colours) {
        for (const auto& rgb : {colour.night, colour.day}) {
            for (const auto part : rgb) {
                append(file, part, 1);
            }
        }
    }
    for (const float share : daylight) {
        append_float(file, share);
    }
    return file;
}

} // namespace odl::data
