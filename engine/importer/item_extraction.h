#pragma once

#include "engine/importer/pe_image.h"

#include <cstddef>
#include <span>
#include <vector>

namespace odl::importer {

// The item table as the executable lays it out, without the unused record 0.
struct RawItemTable {
    std::size_t record_size = 0;
    std::size_t count = 0;
    std::vector<std::byte> records;

    std::span<const std::byte> record(std::size_t number) const;
};

// Finds the routine in the executable that builds the item table and runs it.
RawItemTable extract_item_table(const PeImage& image);

} // namespace odl::importer
