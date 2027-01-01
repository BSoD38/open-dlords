#pragma once

#include "engine/data/animation_sound_table.h"
#include "engine/importer/pe_image.h"

#include <cstddef>

namespace odl::importer {

// Finds the routine that fills in the sounds of the animations of one model, and runs it for each of the first
// `body_type_count` body types, once without terrain and once on terrain. The source is left unset.
data::AnimationSoundTable extract_animation_sounds(const PeImage& image, std::size_t body_type_count);

} // namespace odl::importer
