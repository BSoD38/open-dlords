#pragma once

#include "engine/data/texture_rules.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that reads a texture's traits from its name, takes the names it lists
// with what it gives each, and tries made-up names on it: it has to read every one as
// TextureRules does. The source is left unset.
data::TextureRules extract_texture_rules(const PeImage& image);

} // namespace odl::importer
