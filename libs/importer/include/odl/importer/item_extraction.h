#pragma once

#include "odl/data/item_table.h"
#include "odl/importer/pe_image.h"

namespace odl::importer {

// Finds the routine in the executable that builds the item table and runs it.
// The result carries no source id.
data::ItemTable extract_item_table(const PeImage& image);

} // namespace odl::importer
