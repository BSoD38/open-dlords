#pragma once

#include "engine/data/item_model_table.h"
#include "engine/data/model_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Finds the routine that loads a model by its number and runs it for one number after
// another, up to the first one after 0 that has no file. A model's scale comes from the
// table that the routine takes the names from. The source is left unset.
data::ModelTable extract_models(const PeImage& image);

// The same for the routine that loads the model of an item: the table of those models has
// names and scales alone.
data::ItemModelTable extract_item_models(const PeImage& image);

} // namespace odl::importer
