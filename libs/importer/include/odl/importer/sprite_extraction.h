#pragma once

#include "odl/data/sprite_kind_table.h"
#include "odl/importer/pe_image.h"

namespace odl::importer {

// Finds the game's table of sprite kinds through the routine that builds the path of a
// kind's picture, and reads the table up to its first record without a name. The source is
// left unset.
data::SpriteKindTable extract_sprite_kinds(const PeImage& image);

} // namespace odl::importer
