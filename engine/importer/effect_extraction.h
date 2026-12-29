#pragma once

#include "engine/data/effect_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that returns the file name of an effect texture for its number. It is found through the
// routine that stores the textures, which logs a message when it cannot load one. Runs it for successive
// numbers. Also finds the routine that sets up the kinds of particle emitter, a run of stores without a
// call or a branch, and runs it. The source is left unset.
data::EffectTable extract_effects(const PeImage& image);

} // namespace odl::importer
