#pragma once

#include "engine/data/texture_rules.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that derives a texture's traits from its name. Records the names it compares against
// and what it gives for each, then runs it on made-up names, which it must all read as `TextureRules` does.
// The source is left unset.
data::TextureRules extract_texture_rules(const PeImage& image);

} // namespace odl::importer
