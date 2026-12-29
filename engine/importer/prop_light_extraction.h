#pragma once

#include "engine/data/prop_light_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Runs the game's routine that makes a prop, repeatedly for every kind of prop. Records the lights it gives
// the prop and how their positions depend on the prop's position, rotation, height and a bone of its model.
// The source is left unset.
data::PropLightTable extract_prop_lights(const PeImage& image);

} // namespace odl::importer
