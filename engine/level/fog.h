#pragma once

#include "engine/data/segment_table.h"
#include "engine/level/lighting.h"

namespace odl::level {

// The fog that a segment's settings make in a level, in level units. The game fogs walls by how
// deep into the view a point lies, and everything else by how far the point is from the eye.
struct Fog {
    Colour colour{};
    float wall_start = 0;
    float wall_end = 0;
    float start = 0;
    float end = 0;

    // What a point keeps of its own colour `along` the measure that its fog goes by: all of it up
    // to the start, evenly less from there, nothing from the end on. The game's sum leaves
    // everything clear when the end is before the start.
    static float left(float start, float end, float along);

    bool operator==(const Fog&) const = default;
};

// The Collector's Edition ends the fog on a level's walls nearer the shorter the view is, the
// Steam release where the settings say.
enum class WallFogEnd { AsSet, ByViewDistance };

Fog fog_of(const data::SegmentSettings& settings, const Colour& colour, WallFogEnd wall_end);

} // namespace odl::level
