#pragma once

#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/fog.h"
#include "engine/terrain/rules.h"

#include <array>
#include <cstdint>

namespace odl::terrain {

// What the game lights the overworld by at a time of day, red, green and blue out of 255.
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

// A colour out of 255 in a light out of 255, truncated to an integer as the game truncates it.
std::array<float, 3> in_daylight(const std::array<float, 3>& colour, const std::array<float, 3>& day);

// What the game makes of a terrain segment's settings while the party is under the red sky
// (1.5C `00442b90`).
data::SegmentSettings under_red_sky(data::SegmentSettings of_segment);

// What the game makes of them while the camera is under water.
data::SegmentSettings under_water(const Rules& rules, data::SegmentSettings of_segment);

// The fog of a terrain segment in world units: on the ground by a point's view-space depth, on
// everything else by its distance from the camera.
level::Fog fog_of(const data::SegmentSettings& settings, const level::Colour& colour);

// How much of the day an hour has, from 0 to 24: nothing at midnight, half at noon (Steam
// `00574350`).
float share_of_the_day(float hour);

// The sunlight on the objects of the overworld, as far as it is the same for them all. The game
// makes each object a light of its own from it, positioned by the object's bounding sphere and
// dimmed by the shade at the object (1.5C `0048d480`, Steam `004a4800`).
struct Sun {
    // The offset of an object's light from the centre of the object's bounding sphere, in world
    // units: `offset_per_radius` for each unit of the sphere's radius, and `offset`.
    formats::Vec3 offset_per_radius;
    formats::Vec3 offset;
    // The light's range for each unit of the sphere's radius: at least one world unit.
    float range_per_radius = 0;
    // What an object in no shade takes of the light at full intensity, and the ambient light
    // that comes with it. An object in shade takes proportionally less of both.
    level::Colour colour{};
    level::Colour ambient{};
    // Added to each channel of the ambient light, at most 1: `ambient_boost_in_shade` in full
    // shade, and `ambient_boost_by_light` more in none.
    float ambient_boost_in_shade = 0;
    float ambient_boost_by_light = 0;

    bool operator==(const Sun&) const = default;
};

// `day` is what the game lights the ground by, `hour` goes from 0 to 24, and `factors` are what
// an object takes of the light on it.
Sun sun_of(const Rules& rules, const std::array<float, 3>& day, float hour, const data::LightFactors& factors);

// The sunlight on one object of the overworld.
struct Sunlight {
    // In world units.
    formats::Vec3 position;
    float range = 0;
    // What the object takes of the light at full intensity, and the ambient light that comes
    // with it.
    level::Colour colour{};
    level::Colour ambient{};

    bool operator==(const Sunlight&) const = default;
};

// `centre` and `radius` are the object's bounding sphere in world units and `shade` what
// `shade_under` gives at its centre.
Sunlight sunlight(const Sun& sun, const formats::Vec3& centre, float radius, std::uint8_t shade);
Sunlight sunlight(const Rules& rules, const std::array<float, 3>& day, float hour, const formats::Vec3& centre,
                  float radius, std::uint8_t shade, const data::LightFactors& factors);

// The fog for a view distance `times` the game's: it starts and ends that many times as far, so
// as much of the view is clear as in the game.
level::Fog stretched(level::Fog fog, float times);

} // namespace odl::terrain
