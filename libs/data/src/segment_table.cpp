#include "odl/data/segment_table.h"

#include "imported_file.h"

#include <algorithm>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'S'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

void append_name(std::vector<std::byte>& file, std::string_view name) {
    if (!SegmentTable::valid_name(name)) {
        throw FormatError("segment table: a level has no usable name");
    }
    append(file, name.size(), 1);
    for (const char c : name) {
        file.push_back(static_cast<std::byte>(c));
    }
}

std::string read_name(ByteReader& reader) {
    const auto text = reader.read_bytes(reader.read<std::uint8_t>());
    std::string name(text.size(), '\0');
    std::transform(text.begin(), text.end(), name.begin(), [](std::byte b) { return static_cast<char>(b); });
    if (!SegmentTable::valid_name(name)) {
        throw FormatError("segment table: a level has no usable name");
    }
    return name;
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

SegmentTable SegmentTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SegmentTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "segment table");
    if (reader.read<std::uint32_t>() != segment_count) {
        throw FormatError("segment table: unexpected number of segments");
    }
    table.segments.resize(segment_count);
    for (auto& segment : table.segments) {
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
        }
    }
    if (!reader.at_end()) {
        throw FormatError("segment table: data after the last segment");
    }
    return table;
}

std::vector<std::byte> SegmentTable::serialize() const {
    if (segments.size() != segment_count) {
        throw FormatError("segment table: unexpected number of segments");
    }
    auto file = start_imported_file(magic, format_version, source);
    append(file, segment_count, 4);
    for (const auto& segment : segments) {
        if (segment.levels.size() > max_levels) {
            throw FormatError("segment table: too many levels in a segment");
        }
        append(file, segment.levels.size(), 1);
        for (const auto& level : segment.levels) {
            if (level.width <= 0 || level.depth <= 0) {
                throw FormatError("segment table: a level has no footprint");
            }
            append_name(file, level.name);
            append_name(file, level.objects);
            each_place_field(level, [&file](std::int32_t value) { append(file, static_cast<std::uint32_t>(value), 4); });
        }
    }
    return file;
}

} // namespace odl::data
