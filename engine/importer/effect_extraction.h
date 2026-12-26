#pragma once

#include "engine/data/effect_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that names the file of an effect texture by its number, through the routine
// that keeps the textures and says so when it cannot load one, and runs it for one number after
// another. Finds the routine that sets up the kinds of particle emitter, a run of stores without
// a call or a branch, and runs it. The source is left unset.
data::EffectTable extract_effects(const PeImage& image);

} // namespace odl::importer
