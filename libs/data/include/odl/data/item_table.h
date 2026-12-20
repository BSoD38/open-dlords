#pragma once

#include "odl/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// The item table, imported from the game executable, which builds it in code.
// Items are numbered from 1. Names come from iname.dat, not from here.
struct ItemTable {
    static constexpr std::string_view file_name = "items.odl";
    static constexpr std::size_t dvd_record_size = 204;
    static constexpr std::size_t steam_record_size = 236;

    SourceId source;
    std::size_t record_size = 0;
    std::size_t count = 0;
    std::vector<std::byte> records;

    std::span<const std::byte> record(std::size_t number) const;

    static ItemTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

// The fields both record layouts share and whose meaning is established.
struct ItemRecord {
    bool exists = false;
    std::uint16_t category = 0;
    std::uint16_t kind = 0;
    std::uint32_t value = 0;
    std::uint32_t flags = 0;

    static ItemRecord parse(std::span<const std::byte> record);
};

} // namespace odl::data
