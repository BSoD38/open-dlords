#include "engine/data/encounter_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/segment_table.h"

#include <algorithm>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;
using formats::Vec3;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'N'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;
constexpr std::uint8_t no_level = 0;
constexpr float cell_size = SegmentLevel::cell_size;

bool valid_place(std::uint8_t segment, std::optional<std::uint8_t> level) {
    return segment < SegmentTable::segment_count && (!level || (*level >= 1 && *level <= SegmentTable::max_levels));
}

bool valid_box(const EncounterBox& box) {
    const auto spans = [](float low, float high) { return std::isfinite(low) && std::isfinite(high) && low <= high; };
    return valid_place(box.segment, box.level) && spans(box.min.x, box.max.x) && spans(box.min.y, box.max.y) &&
           spans(box.min.z, box.max.z);
}

void require_valid(const EncounterTable& table) {
    auto cells = table.cell_order;
    std::sort(cells.begin(), cells.end());
    for (std::size_t cell = 0; cell < cells.size(); ++cell) {
        if (cells[cell] != cell) {
            throw FormatError("encounters: the cells are not taken once each");
        }
    }
    if (table.quiet_boxes.size() > EncounterTable::max_boxes || table.empty_boxes.size() > EncounterTable::max_boxes ||
        table.levels.size() > EncounterTable::max_levels || table.tables.size() > EncounterTable::max_tables) {
        throw FormatError("encounters: too many boxes, levels or tables");
    }
    if (!std::all_of(table.quiet_boxes.begin(), table.quiet_boxes.end(), valid_box) ||
        !std::all_of(table.empty_boxes.begin(), table.empty_boxes.end(), valid_box)) {
        throw FormatError("encounters: a box that makes no sense");
    }
    const auto known = [&](std::uint8_t number) { return number == 0 || number < table.tables.size(); };
    if (!std::all_of(table.overworld.begin(), table.overworld.end(), known) ||
        !std::all_of(table.levels.begin(), table.levels.end(), [&](const LevelEncounters& level) {
            return valid_place(level.segment, level.level) && known(level.table);
        })) {
        throw FormatError("encounters: a place with a table that is not there");
    }
}

void append_place(std::vector<std::byte>& file, std::uint8_t segment, std::optional<std::uint8_t> level) {
    append(file, segment, 1);
    append(file, level.value_or(no_level), 1);
}

std::optional<std::uint8_t> read_level(ByteReader& reader) {
    const auto level = reader.read<std::uint8_t>();
    return level == no_level ? std::nullopt : std::optional(level);
}

void append_boxes(std::vector<std::byte>& file, const std::vector<EncounterBox>& boxes) {
    append(file, boxes.size(), 4);
    for (const auto& box : boxes) {
        append_place(file, box.segment, box.level);
        for (const float number : {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z}) {
            append_float(file, number);
        }
    }
}

std::vector<EncounterBox> read_boxes(ByteReader& reader) {
    const auto count = reader.read<std::uint32_t>();
    if (count > EncounterTable::max_boxes) {
        throw FormatError("encounters: too many boxes, levels or tables");
    }
    std::vector<EncounterBox> boxes(count);
    for (auto& box : boxes) {
        box.segment = reader.read<std::uint8_t>();
        box.level = read_level(reader);
        for (float* number : {&box.min.x, &box.min.y, &box.min.z, &box.max.x, &box.max.y, &box.max.z}) {
            *number = reader.read<float>();
        }
    }
    return boxes;
}

template <typename Rows>
void append_rows(std::vector<std::byte>& file, const Rows& rows) {
    for (const auto& row : rows) {
        for (const auto monster : row) {
            append(file, monster, 2);
        }
    }
}

template <typename Rows>
void read_rows(ByteReader& reader, Rows& rows) {
    for (auto& row : rows) {
        for (auto& monster : row) {
            monster = reader.read<std::uint16_t>();
        }
    }
}

} // namespace

bool EncounterBox::holds(const Vec3& position) const {
    const auto within = [](float low, float at, float high) { return low * cell_size <= at && at < high * cell_size; };
    return within(min.x, position.x, max.x) && within(min.y, position.y, max.y) && within(min.z, position.z, max.z);
}

bool any_box_holds(std::span<const EncounterBox> boxes, std::uint8_t segment, std::optional<std::uint8_t> level,
                   const Vec3& position) {
    return std::any_of(boxes.begin(), boxes.end(), [&](const EncounterBox& box) {
        return box.segment == segment && box.level == level && box.holds(position);
    });
}

std::uint8_t EncounterTable::table_at(std::uint8_t segment, std::optional<std::uint8_t> level, float x, float z,
                                      std::span<const GivenEncounterTable> given) const {
    if (segment == overworld_segment) {
        // The game divides whole cells, towards zero.
        constexpr int cells_per_block = static_cast<int>(block_size / cell_size);
        constexpr int side = static_cast<int>(blocks_per_side);
        const int column = static_cast<int>(x / cell_size) / cells_per_block;
        const int row = side - 1 + static_cast<int>(-z / cell_size) / cells_per_block;
        if (column >= 0 && column < side && row >= 0 && row < side) {
            return overworld[static_cast<std::size_t>(row * side + column)];
        }
    }
    std::uint8_t table = 0;
    for (const auto& entry : levels) {
        if (entry.segment == segment && (!entry.level || entry.level == level)) {
            table = entry.table;
            for (const auto& to : given) {
                if (!to.level || to.level == entry.level) {
                    table = to.table;
                }
            }
        }
    }
    return table;
}

std::size_t EncounterTable::column_for(std::int32_t roll) {
    return roll < 60 ? 0 : roll < 90 ? 1 : 2;
}

std::size_t EncounterTable::water_table_of(std::uint8_t segment) {
    return segment == 44 ? 0 : segment == 49 ? 1 : 2;
}

EncounterTable EncounterTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    EncounterTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "encounters");
    for (auto& cell : table.cell_order) {
        cell = reader.read<std::uint8_t>();
    }
    table.quiet_boxes = read_boxes(reader);
    table.empty_boxes = read_boxes(reader);
    for (auto& block : table.overworld) {
        block = reader.read<std::uint8_t>();
    }
    const auto level_count = reader.read<std::uint32_t>();
    const auto table_count = reader.read<std::uint32_t>();
    if (level_count > max_levels || table_count > max_tables) {
        throw FormatError("encounters: too many boxes, levels or tables");
    }
    table.levels.resize(level_count);
    for (auto& level : table.levels) {
        level.segment = reader.read<std::uint8_t>();
        level.level = read_level(reader);
        level.table = reader.read<std::uint8_t>();
    }
    table.tables.resize(table_count);
    for (auto& monsters : table.tables) {
        read_rows(reader, monsters);
    }
    for (auto& monsters : table.water_tables) {
        read_rows(reader, monsters);
    }
    if (!reader.at_end()) {
        throw FormatError("encounters: more data than the tables take");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> EncounterTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    for (const auto cell : cell_order) {
        append(file, cell, 1);
    }
    append_boxes(file, quiet_boxes);
    append_boxes(file, empty_boxes);
    for (const auto block : overworld) {
        append(file, block, 1);
    }
    append(file, levels.size(), 4);
    append(file, tables.size(), 4);
    for (const auto& level : levels) {
        append_place(file, level.segment, level.level);
        append(file, level.table, 1);
    }
    for (const auto& monsters : tables) {
        append_rows(file, monsters);
    }
    for (const auto& monsters : water_tables) {
        append_rows(file, monsters);
    }
    return file;
}

} // namespace odl::data
