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
// How much the night takes from red and green, and by how much the water's light is lifted.
constexpr float night_shift = 32.0F;
// The ground fog distances are in units of ten world units (`00551c30`).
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

data::SegmentSettings under_water(const Rules& rules, data::SegmentSettings of_segment) {
    const bool by_the_segment = rules.device_fog_under_water == 0.0F;
    of_segment.fog_colour = level::fog_colour_under_water;
    of_segment.fog_start = 0.0F;
    of_segment.fog_end = rules.fog_end_under_water;
    of_segment.device_fog_start = -rules.device_fog_under_water;
    of_segment.device_fog_end = by_the_segment ? of_segment.device_fog_end / 2.0F : rules.device_fog_under_water;
    return of_segment;
}

level::Fog fog_of(const data::SegmentSettings& settings, const level::Colour& colour) {
    return {colour, settings.fog_start * world_units_per_ground_fog_unit,
            settings.fog_end * world_units_per_ground_fog_unit, settings.device_fog_start, settings.device_fog_end};
}

float share_of_the_day(float hour) {
    constexpr float hours_a_day = 24.0F;
    const float clock = std::clamp(hour, 0.0F, hours_a_day);
    return std::min(clock, hours_a_day - clock) / hours_a_day;
}

Sun sun_of(const Rules& rules, const std::array<float, 3>& day, float hour, const data::LightFactors& factors) {
    constexpr float ambient_share = 0.33F;
    constexpr std::array<float, 3> sky{81.0F, 91.8F, 255.75F};

    const float of_the_day = share_of_the_day(hour);
    const float of_the_sky = 1.0F - of_the_day;

    Sun sun;
    sun.offset_per_radius = {-4.0F, 0.0F, -4.0F};
    sun.offset = {0.0F, 4096.0F, 0.0F};
    sun.range_per_radius = 32.0F;
    for (std::size_t part = 0; part < 3; ++part) {
        const float reaching = rules.sky_lights_objects
                                   ? of_the_day * day[part] + of_the_sky * 0.5F * (day[part] + sky[part])
                                   : day[part];
        sun.colour[part] = factors.diffuse * reaching / full;
        sun.ambient[part] = ambient_share * factors.ambient * reaching / full;
    }
    const float blue = day[2] / full;
    const float lift = rules.sky_lights_objects ? blue * (0.8F + 0.2F * of_the_sky) : 0.5F * blue * blue;
    sun.ambient_boost_in_shade = lift * 32.0F / full;
    sun.ambient_boost_by_light = lift * 0.25F;
    return sun;
}

Sunlight sunlight(const Sun& sun, const formats::Vec3& centre, float radius, std::uint8_t shade) {
    const float lit = static_cast<float>(shade) / full;
    Sunlight light;
    light.position = {centre.x + sun.offset_per_radius.x * radius + sun.offset.x,
                      centre.y + sun.offset_per_radius.y * radius + sun.offset.y,
                      centre.z + sun.offset_per_radius.z * radius + sun.offset.z};
    light.range = std::max(sun.range_per_radius * radius, 1.0F);
    const float lift = std::clamp(sun.ambient_boost_in_shade + sun.ambient_boost_by_light * lit, 0.0F, 1.0F);
    for (std::size_t part = 0; part < 3; ++part) {
        light.colour[part] = sun.colour[part] * lit;
        light.ambient[part] = sun.ambient[part] * lit + lift;
    }
    return light;
}

Sunlight sunlight(const Rules& rules, const std::array<float, 3>& day, float hour, const formats::Vec3& centre,
                  float radius, std::uint8_t shade, const data::LightFactors& factors) {
    return sunlight(sun_of(rules, day, hour, factors), centre, radius, shade);
}

level::Fog stretched(level::Fog fog, float times) {
    fog.wall_start *= times;
    fog.wall_end *= times;
    fog.start *= times;
    fog.end *= times;
    return fog;
}

} // namespace odl::terrain
