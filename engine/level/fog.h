#pragma once

#include "engine/data/segment_table.h"
#include "engine/level/lighting.h"

namespace odl::level {

// The fog that a segment's settings make in a level, in level units. The game fogs walls by a
// point's view-space depth, and everything else by the point's distance from the camera.
struct Fog {
    Colour colour{};
    float wall_start = 0;
    float wall_end = 0;
    float start = 0;
    float end = 0;

    // What a point keeps of its own colour at fog coordinate `along`: all of it up to the start,
    // linearly less from there, nothing from the end on. The game's formula leaves everything
    // unfogged when the end is before the start.
    static float factor(float start, float end, float along);

    bool operator==(const Fog&) const = default;
};

// The Collector's Edition scales the fog end of a level's walls with the view distance, the
// Steam release takes it as the settings give it.
enum class WallFogEnd { AsSet, ByViewDistance };

Fog fog_of(const data::SegmentSettings& settings, const Colour& colour, WallFogEnd wall_end);

} // namespace odl::level
