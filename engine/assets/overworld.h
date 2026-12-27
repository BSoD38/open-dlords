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

// What the scenery of the overworld is made by, with its ground cover and its inhabitants. All it
// is made from has to outlive the loader that it is for. Nothing for a game without kinds of props.
std::optional<terrain::ScenerySource> scenery_source(const Install& install, const Tables& tables,
                                                     const ModelLibrary& models, const terrain::Rules& rules);

} // namespace odl::assets
