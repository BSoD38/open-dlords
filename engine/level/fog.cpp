#include "engine/level/fog.h"

#include "engine/level/props.h"

#include <algorithm>

namespace odl::level {

namespace {

// The fog distances of the walls are in units of ten world units (`00551c30`).
constexpr float world_units_per_wall_fog_unit = 10.0F;
// The view distance at which the Collector's Edition leaves the walls' fog end as the settings
// give it (`00439460`).
constexpr float full_view_distance = 71680.0F;

} // namespace

float Fog::factor(float start, float end, float along) {
    if (!(along > start) || end < start) {
        return 1.0F;
    }
    return end > start ? std::clamp(1.0F - (along - start) / (end - start), 0.0F, 1.0F) : 0.0F;
}

Fog fog_of(const data::SegmentSettings& settings, const Colour& colour, WallFogEnd wall_end) {
    const float walls = world_units_per_wall_fog_unit / world_units_per_level_unit;
    const float end = wall_end == WallFogEnd::ByViewDistance
                          ? settings.fog_end * settings.view_distance / full_view_distance
                          : settings.fog_end;
    return {colour, settings.fog_start * walls, end * walls, settings.device_fog_start / world_units_per_level_unit,
            settings.device_fog_end / world_units_per_level_unit};
}

Fog fog_under_water(const data::SegmentSettings& level_settings, const Colour& colour, WallFogEnd wall_end) {
    auto settings = level_settings;
    settings.fog_start = 0.0F;
    settings.fog_end = 640.0F;
    settings.device_fog_start = -25600.0F;
    settings.device_fog_end = 25600.0F;
    auto fog = fog_of(settings, colour, wall_end);
    fog.wall_opacity = 170.0F / 255.0F;
    return fog;
}

} // namespace odl::level
