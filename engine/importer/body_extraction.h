#pragma once

#include "engine/data/body_table.h"
#include "engine/importer/pe_image.h"

#include <cstdint>

namespace odl::importer {

// Finds the routine that sets up a creature's model and the one that gives the model the animations of a way
// of holding a weapon. Runs them for successive body types, up to the last one that is not set up as body
// type 0. The source is left unset.
data::BodyTable extract_bodies(const PeImage& image);

// The entry address of the routine that sets up a creature's model.
std::uint32_t body_set_up_routine(const PeImage& image);

} // namespace odl::importer
