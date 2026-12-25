#pragma once

#include "engine/data/sprite_kind_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the game's table of sprite kinds through the routine that builds the path of a
// kind's texture, and reads the table up to its first record without a name. The source is
// left unset.
data::SpriteKindTable extract_sprite_kinds(const PeImage& image);

} // namespace odl::importer
