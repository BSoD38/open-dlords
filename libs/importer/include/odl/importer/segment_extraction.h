#pragma once

#include "odl/data/segment_table.h"
#include "odl/importer/pe_image.h"

namespace odl::importer {

// Runs the game's segment loader once for every segment number, with each routine it calls
// replaced, and notes the levels and object files it asks for. The source is left unset.
data::SegmentTable extract_segment_table(const PeImage& image);

} // namespace odl::importer
