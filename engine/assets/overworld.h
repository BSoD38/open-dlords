#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/formats/terrain_files.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/rules.h"

#include <optional>

namespace odl::assets {

// Throws for a game without an overworld.
formats::TerrainFiles overworld_files(const Install& install);

// What the overworld's scenery, ground cover and inhabitants are created from. Everything passed in
// must outlive the loader that uses the result. Empty for a game without prop kinds.
std::optional<terrain::ScenerySource> scenery_source(const Install& install, const Tables& tables,
                                                     const ModelLibrary& models, const terrain::Rules& rules);

} // namespace odl::assets
