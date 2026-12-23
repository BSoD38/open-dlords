#pragma once

#include "engine/data/item_table.h"
#include "engine/importer/item_extraction.h"

#include <cstddef>
#include <span>

namespace odl::importer {

constexpr std::size_t collectors_item_record_size = 204;
constexpr std::size_t steam_item_record_size = 236;

// Throws FormatError for a record of neither size.
data::ItemRecord decode_item_record(std::span<const std::byte> record);

// The result carries no source id.
data::ItemTable decode_item_table(const RawItemTable& raw);

} // namespace odl::importer
