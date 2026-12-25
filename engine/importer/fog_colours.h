#pragma once

#include "engine/data/segment_table.h"
#include "engine/importer/pe_image.h"

#include <array>
#include <cstdint>
#include <vector>

namespace odl::importer {

struct FogColourCode {
    // The routine that computes the colour of the fog and passes it to Direct3D.
    std::uint32_t routine = 0;
    // The global that holds the number of the colour rule.
    std::uint32_t rule_variable = 0;
};

struct FogColours {
    // The numbers the colour routine is run with. The last stands for every number that
    // has no rule.
    static constexpr std::uint32_t rule_numbers = 256;

    std::vector<data::FogColour> by_rule;
    std::array<float, data::SegmentTable::hours_per_day> daylight{};
};

// Runs the colour routine for every rule number, without daylight and in full daylight,
// and the routine it asks for the daylight for every hour.
FogColours extract_fog_colours(const PeImage& image, const FogColourCode& code);

} // namespace odl::importer
