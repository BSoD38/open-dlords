#pragma once

#include "engine/data/source_id.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// A box of a segment that keeps the creatures made at random out. In cells of 1024 world
// units from the origin of its level, or of the world where it has no level. The low sides
// are inside and the high sides are not.
struct EncounterBox {
    std::uint8_t segment = 0;
    // Counted from 1. None for a place outside every level.
    std::optional<std::uint8_t> level;
    formats::Vec3 min;
    formats::Vec3 max;

    // `position` is in world units from the same origin.
    bool holds(const formats::Vec3& position) const;

    bool operator==(const EncounterBox&) const = default;
};

struct LevelEncounters {
    std::uint8_t segment = 0;
    // None stands for every level of the segment and for the outside of them.
    std::optional<std::uint8_t> level;
    // 0 for no creatures.
    std::uint8_t table = 0;

    bool operator==(const LevelEncounters&) const = default;
};

// What the creatures that the game makes around the party at random are drawn from (1.5C
// `00464540`), which the importer takes from the game executable.
struct EncounterTable {
    static constexpr std::string_view file_name = "encounters.odl";
    static constexpr std::uint8_t overworld_segment = 0;
    static constexpr std::size_t cells_per_side = 5;
    static constexpr std::size_t cell_count = cells_per_side * cells_per_side;
    static constexpr std::size_t blocks_per_side = 16;
    static constexpr float block_size = 128.0F * 1024.0F;
    static constexpr std::size_t columns = 3;
    static constexpr std::size_t rows = 6;
    static constexpr std::size_t water_rows = 4;
    static constexpr std::size_t water_table_count = 3;
    static constexpr std::size_t max_boxes = 256;
    static constexpr std::size_t max_levels = 1024;
    static constexpr std::size_t max_tables = 256;

    // Monster numbers, 0 for none: the common one, the uncommon one and the rare one.
    using Row = std::array<std::uint16_t, columns>;
    using Table = std::array<Row, rows>;
    using WaterTable = std::array<Row, water_rows>;

    SourceId source;
    // The order in which the creatures of an encounter take the cells of a square of five by
    // five. A cell's number is its column plus five times its row.
    std::array<std::uint8_t, cell_count> cell_order{};
    // No encounter starts while the party is in one of these.
    std::vector<EncounterBox> quiet_boxes;
    // No encounter is put in one of these.
    std::vector<EncounterBox> empty_boxes;
    // The table of each block of the overworld, row after row from the highest z down, each
    // row from the lowest x up.
    std::array<std::uint8_t, blocks_per_side * blocks_per_side> overworld{};
    std::vector<LevelEncounters> levels;
    // Table 0 is never rolled on.
    std::vector<Table> tables;
    // For the creatures made in water.
    std::array<WaterTable, water_table_count> water_tables{};

    // The table of a place, 0 for none. The position is in world units.
    std::uint8_t table_at(std::uint8_t segment, std::optional<std::uint8_t> level, float x, float z) const;
    // The column of a row for a number drawn below 100.
    static std::size_t column_for(std::int32_t roll);
    static std::size_t water_table_of(std::uint8_t segment);

    static EncounterTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;

    bool operator==(const EncounterTable&) const = default;
};

// Whether a box of the level holds the position, which is in world units from the level's origin.
bool any_box_holds(std::span<const EncounterBox> boxes, std::uint8_t segment, std::optional<std::uint8_t> level,
                   const formats::Vec3& position);

} // namespace odl::data
