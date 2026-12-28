#pragma once

#include "engine/data/encounter_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that makes the creatures of a random encounter through the order in
// which they take their cells, and reads the tables that it, the routines it calls and the
// routine that calls it go by. The source is left unset.
data::EncounterTable extract_encounters(const PeImage& image);

} // namespace odl::importer
