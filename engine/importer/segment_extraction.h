#pragma once

#include "engine/data/segment_table.h"
#include "engine/importer/pe_image.h"

namespace odl::importer {

// Runs the game's segment loader once for every segment number, with each routine it calls
// replaced, and notes what it asks for. Then runs the routines that place the player and colour the fog. The source is
// left unset.
data::SegmentTable extract_segment_table(const PeImage& image);

} // namespace odl::importer
