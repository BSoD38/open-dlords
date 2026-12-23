#pragma once

#include "engine/data/segment_table.h"
#include "engine/level/fog.h"
#include "engine/terrain/rules.h"

#include <array>

namespace odl::terrain {

// What the game lights the overworld by at a time of day, red, green and blue of 255.
struct DayColours {
    std::array<float, 3> ground{255.0F, 255.0F, 255.0F};
    // The same lifted a little towards white, which the water takes.
    std::array<float, 3> water{255.0F, 255.0F, 255.0F};

    bool operator==(const DayColours&) const = default;
};

// The south-west of the overworld, where the game has another sky and lights the ground red.
bool under_red_sky(double x, double z);

// `daylight` goes from 0 to 1, as the segment table has it for an hour.
DayColours day_colours(const Rules& rules, float daylight, bool red_sky);

// A colour of 255 in a light of 255, cut to a whole number as the game cuts it.
std::array<float, 3> in_daylight(const std::array<float, 3>& colour, const std::array<float, 3>& day);

// What the game makes of a terrain segment's settings while the party is under the red sky
// (1.5C `00442b90`).
data::SegmentSettings under_red_sky(data::SegmentSettings of_segment);

// The fog of a terrain segment in world units: on the ground by how deep into the view a point
// lies, on everything else by how far it is from the eye.
level::Fog fog_of(const data::SegmentSettings& settings, const level::Colour& colour);

// The fog of a view that reaches `times` as far as the game's: it starts and ends that many
// times as far, so as much of the view is clear as in the game.
level::Fog stretched(level::Fog fog, float times);

} // namespace odl::terrain
