#pragma once

#include "engine/data/font_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that loads the fonts, by the name of one of their files, and runs it to read what it gives
// the loaders: the file of each bitmap font, its palette and the slot that it is kept in, and with the file of
// each atlas font what that file does not hold. A game without atlas fonts has none in the table. The source
// is left unset.
data::FontTable extract_fonts(const PeImage& image);

} // namespace odl::importer
