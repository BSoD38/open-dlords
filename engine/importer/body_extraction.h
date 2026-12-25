#pragma once

#include "engine/data/body_table.h"
#include "engine/importer/pe_image.h"

#include <cstdint>

namespace odl::importer {

// Finds the routine that sets up the model of a creature's body and the one that gives a
// body the animations of a way of holding a weapon, and runs them for one body after
// another, up to the last body that is not set up as body 0. The source is left unset.
data::BodyTable extract_bodies(const PeImage& image);

// The entry address of the routine that sets up the model of a creature's body.
std::uint32_t body_set_up_routine(const PeImage& image);

} // namespace odl::importer
