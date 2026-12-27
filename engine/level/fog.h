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
    // The share of its fog that a wall takes, from 0 to 1 (1.5C `00604b88`).
    float wall_opacity = 1;

    // What a point keeps of its own colour at fog coordinate `along`: all of it up to the start,
    // linearly less from there, nothing from the end on. The game's formula leaves everything
    // unfogged when the end is before the start.
    static float factor(float start, float end, float along);
    // What a wall keeps of its own colour where the whole fog would leave it `factor`.
    float on_wall(float factor) const { return 1.0F - (1.0F - factor) * wall_opacity; }

    bool operator==(const Fog&) const = default;
};

// The Collector's Edition scales the fog end of a level's walls with the view distance, the
// Steam release takes it as the settings give it.
enum class WallFogEnd { AsSet, ByViewDistance };

Fog fog_of(const data::SegmentSettings& settings, const Colour& colour, WallFogEnd wall_end);

// The rule that colours the fog while the camera is under water, in a level and on the overworld.
inline constexpr std::uint8_t fog_colour_under_water = 4;

// The fog of a level while the camera is under water, in place of its own (1.5C `00442b90`, Steam
// `00451a40`).
Fog fog_under_water(const data::SegmentSettings& of_level, const Colour& colour, WallFogEnd wall_end);

} // namespace odl::level
