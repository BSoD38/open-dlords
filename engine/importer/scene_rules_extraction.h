#pragma once

#include "engine/data/scene_rules.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds each table by the shape of its rows, in the one place whose address the code holds.
// The source is left unset.
data::SceneRules extract_scene_rules(const PeImage& image);

} // namespace odl::importer
