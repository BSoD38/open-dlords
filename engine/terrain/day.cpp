#include "engine/terrain/day.h"

#include <algorithm>
#include <cmath>

namespace odl::terrain {

namespace {

constexpr double red_sky_east = 393216.0;
constexpr double red_sky_north = 786432.0;
constexpr std::uint8_t red_sky_fog_colour = 5;
constexpr float least_light = 32.0F;
constexpr float full = 255.0F;
// What the night takes from red and green, and what the water's light is lifted by.
constexpr float night_shift = 32.0F;
// The numbers for the ground count ten world units each (`00551c30`).
constexpr float world_units_per_ground_fog_unit = 10.0F;

} // namespace

bool under_red_sky(double x, double z) {
    return x < red_sky_east && z < red_sky_north;
}

DayColours day_colours(const Rules& rules, float daylight, bool red_sky) {
    const float day = std::clamp(daylight, 0.0F, 1.0F);
    const float night = 1.0F - day;
    const float light = std::clamp(rules.daylight_gain * day + rules.night_light, least_light, full);
    DayColours colours;
    if (red_sky) {
        const float others = rules.red_sky_light - night_shift * night;
        colours.ground = {rules.red_sky_light, others, others};
    } else {
        colours.ground = {light - night_shift * night, light - night_shift * night, light};
    }
    for (std::size_t part = 0; part < 3; ++part) {
        colours.water[part] = colours.ground[part] + night_shift * (1.0F - colours.ground[part] / full);
    }
    return colours;
}

std::array<float, 3> in_daylight(const std::array<float, 3>& colour, const std::array<float, 3>& day) {
    return {std::floor(colour[0] * day[0] / full), std::floor(colour[1] * day[1] / full),
            std::floor(colour[2] * day[2] / full)};
}

data::SegmentSettings under_red_sky(data::SegmentSettings of_segment) {
    of_segment.fog_colour = red_sky_fog_colour;
    of_segment.fog_start = 2560.0F;
    of_segment.fog_end = 6540.0F;
    of_segment.device_fog_start = 25600.0F;
    of_segment.device_fog_end = 65400.0F;
    return of_segment;
}

level::Fog fog_of(const data::SegmentSettings& settings, const level::Colour& colour) {
    return {colour, settings.fog_start * world_units_per_ground_fog_unit,
            settings.fog_end * world_units_per_ground_fog_unit, settings.device_fog_start, settings.device_fog_end};
}

level::Fog stretched(level::Fog fog, float times) {
    fog.wall_start *= times;
    fog.wall_end *= times;
    fog.start *= times;
    fog.end *= times;
    return fog;
}

} // namespace odl::terrain
