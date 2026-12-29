#pragma once

#include "byte_builder.h"

#include "engine/formats/data_tables.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

// An entry of a treasure record that always rolls the same number, or draws from one list.
struct TreasureEntry {
    std::uint16_t kind = odl::formats::TreasureRecord::Item;
    std::uint32_t number = 0;
    std::uint16_t chance = 100;
};
using TreasureEntries = std::vector<TreasureEntry>;

inline odl::formats::RecordTable table_of(const std::vector<std::vector<std::byte>>& records, std::size_t size) {
    auto file = ByteBuilder().u32(static_cast<std::uint32_t>(records.size())).pad_to(size).bytes;
    for (const auto& record : records) {
        file.insert(file.end(), record.begin(), record.end());
    }
    return odl::formats::RecordTable::parse(file, size);
}

inline odl::formats::RecordTable treasures_of(const std::vector<TreasureEntries>& records) {
    using odl::formats::TreasureRecord;
    std::vector<std::vector<std::byte>> made;
    for (const auto& entries : records) {
        ByteBuilder record;
        for (const auto& [kind, number, chance] : entries) {
            record.u16(kind).u16(chance);
            if (kind == TreasureRecord::List) {
                record.u32(number).u32(0).u32(0).u16(100).u16(0);
            } else {
                record.u32(0).u32(0).u32(number).u16(0).u16(0);
            }
        }
        made.push_back(record.pad_to(TreasureRecord::size).bytes);
    }
    return table_of(made, TreasureRecord::size);
}

// Each list is one pair: the items from the first number to the second.
inline odl::formats::RecordTable treasure_lists_of(std::initializer_list<std::vector<std::uint16_t>> lists) {
    using odl::formats::TreasureListRecord;
    std::vector<std::vector<std::byte>> made;
    for (const auto& slots : lists) {
        auto record = ByteBuilder().pad_to(20);
        for (const auto item : slots) {
            record.u16(item);
        }
        made.push_back(record.pad_to(TreasureListRecord::size).bytes);
    }
    return table_of(made, TreasureListRecord::size);
}
