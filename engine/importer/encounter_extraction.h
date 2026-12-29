#pragma once

#include "engine/data/encounter_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that spawns the creatures of a random encounter, by searching for the order in which
// they fill their cells. Reads the tables that this routine, its callees and its caller use. The source is
// left unset.
data::EncounterTable extract_encounters(const PeImage& image);

} // namespace odl::importer
