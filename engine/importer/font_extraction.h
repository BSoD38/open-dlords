#pragma once

#include "engine/data/font_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that loads the atlas fonts, by the name of one of their files, and runs it as far as the
// last of them to read what it gives the loader with each file. A game without atlas fonts has an empty
// table. The source is left unset.
data::FontTable extract_fonts(const PeImage& image);

} // namespace odl::importer
