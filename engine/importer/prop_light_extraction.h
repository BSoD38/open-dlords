#pragma once

#include "engine/data/prop_light_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Runs the game's routine that makes a prop, once and again for every kind of prop, and records
// the lights it gives the prop and how their positions follow the prop's position, its
// rotation, its height and a bone of its model. The source is left unset.
data::PropLightTable extract_prop_lights(const PeImage& image);

} // namespace odl::importer
