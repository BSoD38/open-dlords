#pragma once

#include "engine/data/icon_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the loops that load the icons of the items, the classes, the skills, the heraldries and the quick keys, by the
// patterns that they build the paths of the icons with, and reads the table of file names that each goes through. A
// list is empty for a game without its pattern. The source is left unset.
data::IconTable extract_icons(const PeImage& image);

} // namespace odl::importer
