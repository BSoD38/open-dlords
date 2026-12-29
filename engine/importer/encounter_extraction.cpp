#include "engine/importer/encounter_extraction.h"

#include "engine/data/segment_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/importer/code.h"
#include "engine/importer/code_search.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <set>

namespace odl::importer {

using data::EncounterBox;
using data::EncounterTable;
using data::LevelEncounters;
using data::SegmentTable;
using formats::FormatError;

namespace {

constexpr std::uint32_t farthest_cell_from_entry = 0x1000;
// The layouts that the importer knows, the same in both releases. A list ends at a record whose segment is
// −1. The level of a place outside every level is −1 too.
constexpr std::uint32_t none = 0xFFFFFFFF;
constexpr std::uint32_t box_record_size = 32;
constexpr std::uint32_t level_record_size = 40;

// Every address of 25 consecutive numbers that name each cell exactly once.
std::vector<std::uint32_t> cell_orders(const PeImage& image) {
    constexpr std::uint32_t every_cell = (1U << EncounterTable::cell_count) - 1;
    std::vector<std::uint32_t> found;
    for (const auto& section : image.sections()) {
        const auto data = image.file_data(section);
        for (std::size_t start = 0; start + 4 * EncounterTable::cell_count <= data.size(); ++start) {
            std::uint32_t seen = 0;
            for (std::size_t at = start; seen != every_cell; at += 4) {
                const bool is_a_cell = data[at] < std::byte{EncounterTable::cell_count} && data[at + 1] == std::byte{0} &&
                                       data[at + 2] == std::byte{0} && data[at + 3] == std::byte{0};
                const auto cell = is_a_cell ? 1U << std::to_integer<std::uint32_t>(data[at]) : 0U;
                if (!is_a_cell || (seen & cell) != 0) {
                    break;
                }
                seen |= cell;
            }
            if (seen == every_cell) {
                found.push_back(section.address + static_cast<std::uint32_t>(start));
            }
        }
    }
    return found;
}

struct Place {
    std::uint8_t segment = 0;
    std::optional<std::uint8_t> level;
};

std::optional<Place> place_at(const PeImage& image, std::uint32_t address) {
    const auto segment = image.number_at(address);
    const auto level = image.number_at(address + 4);
    if (segment >= SegmentTable::segment_count || (level != none && (level < 1 || level > SegmentTable::max_levels))) {
        return std::nullopt;
    }
    return Place{static_cast<std::uint8_t>(segment),
                 level == none ? std::nullopt : std::optional(static_cast<std::uint8_t>(level))};
}

// Each of these returns nothing if the address does not hold such data.

std::optional<std::vector<EncounterBox>> boxes_at(const PeImage& image, std::uint32_t address) {
    try {
        std::vector<EncounterBox> boxes;
        for (; image.number_at(address) != none; address += box_record_size) {
            const auto place = place_at(image, address);
            if (!place || boxes.size() == EncounterTable::max_boxes) {
                return std::nullopt;
            }
            auto& box = boxes.emplace_back();
            box.segment = place->segment;
            box.level = place->level;
            std::uint32_t at = address + 8;
            for (float* number : {&box.min.x, &box.min.y, &box.min.z, &box.max.x, &box.max.y, &box.max.z}) {
                *number = std::bit_cast<float>(image.number_at(at));
                at += 4;
            }
            const auto spans = [](float low, float high) {
                return std::isfinite(low) && std::isfinite(high) && low < high;
            };
            if (!spans(box.min.x, box.max.x) || !spans(box.min.y, box.max.y) || !spans(box.min.z, box.max.z)) {
                return std::nullopt;
            }
        }
        return boxes.empty() ? std::nullopt : std::optional(boxes);
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

std::optional<std::vector<LevelEncounters>> levels_at(const PeImage& image, std::uint32_t address) {
    try {
        std::vector<LevelEncounters> levels;
        for (; image.number_at(address) != none; address += level_record_size) {
            const auto place = place_at(image, address);
            const auto table = image.number_at(address + 8);
            // A record can hold a box of its own. No record of either release does, so this is not
            // supported.
            const bool boxed = image.number_at(address + 12) != 0;
            if (!place || table >= EncounterTable::max_tables || boxed || levels.size() == EncounterTable::max_levels) {
                return std::nullopt;
            }
            levels.push_back({place->segment, place->level, static_cast<std::uint8_t>(table)});
        }
        return levels.empty() ? std::nullopt : std::optional(levels);
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

std::optional<decltype(EncounterTable::overworld)> blocks_at(const PeImage& image, std::uint32_t address) {
    try {
        decltype(EncounterTable::overworld) blocks{};
        for (auto& block : blocks) {
            const auto table = image.number_at(address);
            if (table >= EncounterTable::max_tables) {
                return std::nullopt;
            }
            block = static_cast<std::uint8_t>(table);
            address += 4;
        }
        return blocks;
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

template <typename Rows>
void read_rows(const PeImage& image, std::uint32_t& address, Rows& rows) {
    for (auto& row : rows) {
        for (auto& monster : row) {
            monster = static_cast<std::uint16_t>(image.number_at(address, 2));
            if (monster > 0x7FFF) {
                throw FormatError("encounters: a table with a monster that makes no sense");
            }
            address += 2;
        }
    }
}

bool starts_with_an_empty_table(const PeImage& image, std::uint32_t address) {
    EncounterTable::Table table;
    read_rows(image, address, table);
    return table == EncounterTable::Table{};
}

std::set<std::uint32_t> without_repeats(const std::vector<std::uint32_t>& addresses) {
    return {addresses.begin(), addresses.end()};
}

// The tables that the routine at `maker` uses, if it is the one that spawns the creatures.
std::optional<EncounterTable> table_made_by(Code& code, std::uint32_t maker, std::uint32_t order) {
    const auto& image = code.image();
    const auto word_tables = without_repeats(code.flow(maker).indexed_word_tables);
    if (word_tables.size() != 2) {
        return std::nullopt;
    }

    EncounterTable table;
    std::optional<std::uint32_t> empty_boxes;
    bool has_levels = false;
    for (const auto callee : code.routines_called_by(maker)) {
        const auto& called = code.flow(callee);
        for (const auto global : without_repeats(called.consulted_globals)) {
            if (auto boxes = boxes_at(image, global); boxes && !empty_boxes) {
                table.empty_boxes = std::move(*boxes);
                empty_boxes = global;
            }
            auto levels = levels_at(image, global);
            for (const auto indexed : called.indexed_tables) {
                if (const auto blocks = blocks_at(image, indexed); blocks && levels && !has_levels) {
                    table.overworld = *blocks;
                    table.levels = std::move(*levels);
                    has_levels = true;
                }
            }
        }
    }
    if (!empty_boxes || !has_levels) {
        return std::nullopt;
    }

    // The caller that decides whether an encounter happens checks boxes of its own before it calls this
    // routine.
    std::set<std::uint32_t> quiet_boxes;
    for (const auto& [caller, sites] : code.callers_of(maker)) {
        for (const auto callee : code.routines_called_by(caller)) {
            for (const auto global : code.flow(callee).consulted_globals) {
                if (global != *empty_boxes && boxes_at(image, global)) {
                    quiet_boxes.insert(global);
                }
            }
        }
    }
    if (quiet_boxes.size() != 1) {
        return std::nullopt;
    }
    table.quiet_boxes = *boxes_at(image, *quiet_boxes.begin());

    // The game never rolls on table 0. The tables of the land start with an empty table and those of the
    // water do not, which tells them apart.
    auto land = *word_tables.begin();
    auto water = *word_tables.rbegin();
    if (starts_with_an_empty_table(image, water)) {
        std::swap(land, water);
    }
    if (!starts_with_an_empty_table(image, land) || starts_with_an_empty_table(image, water)) {
        throw FormatError("encounters: tables of monsters laid out in a way the importer does not know");
    }
    std::uint8_t last = *std::max_element(table.overworld.begin(), table.overworld.end());
    for (const auto& level : table.levels) {
        last = std::max(last, level.table);
    }
    table.tables.resize(std::size_t{last} + 1);
    for (auto& monsters : table.tables) {
        read_rows(image, land, monsters);
    }
    for (auto& monsters : table.water_tables) {
        read_rows(image, water, monsters);
    }
    for (auto& cell : table.cell_order) {
        cell = image.byte_at(order);
        order += 4;
    }
    return table;
}

} // namespace

EncounterTable extract_encounters(const PeImage& image) {
    Code code(image);
    for (const auto order : cell_orders(image)) {
        // The game also addresses the order from its second cell (`order + 4`).
        for (const auto& mention : routines_mentioning(image, {order, order + 4}, farthest_cell_from_entry)) {
            if (auto table = table_made_by(code, mention.entry, order)) {
                return std::move(*table);
            }
        }
    }
    throw FormatError("encounters: no routine in the executable makes the creatures of a random encounter");
}

} // namespace odl::importer
