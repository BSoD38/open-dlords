#pragma once

#include "engine/data/sky_model_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that chooses the model of the sky, which compares the clock with the three
// times of day at which the sky changes and takes a file name from a table, and reads the table up
// to its first entry that names no file. A game without such a routine has no sky of models, and
// its table is empty. The source is left unset.
data::SkyModelTable extract_sky_models(const PeImage& image);

} // namespace odl::importer
