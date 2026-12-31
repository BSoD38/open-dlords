#pragma once

#include "engine/data/icon_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the loop that loads the icons of the items, by the pattern that it builds their paths with, and reads
// the table of file names that the loop goes through. A game without the pattern has no icon of an item in the
// table. The source is left unset.
data::IconTable extract_icons(const PeImage& image);

} // namespace odl::importer
