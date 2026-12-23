#pragma once

#include "engine/data/segment_table.h"
#include "engine/importer/fog_colours.h"
#include "engine/importer/pe_image.h"

#include <cstdint>
#include <vector>

namespace odl::importer {

// What the loader's runs tell about the routine that changes the settings while a segment
// runs.
struct FrameCode {
    std::uint32_t segment_variable = 0;
    // The loader calls the colour routine too, between these two addresses.
    std::uint32_t loader_start = 0;
    std::uint32_t loader_end = 0;
    FogColourCode colour;
    // The routine that sets the view distance and those it has do so, each given the one
    // number.
    std::vector<std::uint32_t> view_distance_routines;
    // The fog routine, which takes the colour rule in ECX, and those it hands its five
    // numbers on to.
    std::uint32_t fog_routine = 0;
    std::vector<std::uint32_t> fog_number_routines;
};

// Finds the routine that calls the colour routine every frame and runs it for every level
// of every segment, as if the party stood on that level. A level on which it changes the
// view distance or the fog gets settings of its own.
void add_level_settings(const PeImage& image, const FrameCode& code, data::SegmentTable& table);

} // namespace odl::importer
