#pragma once

#include "engine/data/character_rules.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds each table by the layout of its rows: the only matching place whose address the code holds. Finds
// the starting items of a new character by running the one routine that gives them. The source is left unset.
data::CharacterRules extract_character_rules(const PeImage& image);

} // namespace odl::importer
