#pragma once

#include "engine/data/body_texture_table.h"
#include "engine/importer/pe_image.h"

#include <cstddef>

namespace odl::importer {

// Runs the game's routine that names the textures of a kind of armour for each of
// `body_type_count` body types and for one past them, and reads the table of the variants that the
// routine which dresses a creature picks from. The source is left unset.
data::BodyTextureTable extract_body_textures(const PeImage& image, std::size_t body_type_count);

} // namespace odl::importer
