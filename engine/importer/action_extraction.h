#pragma once

#include "engine/data/action_table.h"
#include "engine/importer/pe_image.h"

#include <cstddef>

namespace odl::importer {

// Finds the two routines that make a creature perform an action, and runs them for every action, for each
// of the first `body_type_count` body types and for one that the game does not know. The source is left unset.
data::ActionTable extract_actions(const PeImage& image, std::size_t body_type_count);

} // namespace odl::importer
