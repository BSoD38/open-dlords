#pragma once

#include "engine/data/character_rules.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds each table by the shape of its rows, in the one place whose address the code holds.
// The source is left unset.
data::CharacterRules extract_character_rules(const PeImage& image);

} // namespace odl::importer
