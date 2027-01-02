#pragma once

#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/fog.h"
#include "engine/terrain/rules.h"

#include <array>
#include <cstdint>

namespace odl::terrain {

// The colours that the game lights the overworld with at a time of day, red, green and blue out of
// 255.
struct DayColours {
    std::array<float, 3> ground{255.0F, 255.0F, 255.0F};
    // The same lifted slightly towards white, used for the water.
    std::array<float, 3> water{255.0F, 255.0F, 255.0F};

    bool operator==(const DayColours&) const = default;
};

// Whether a position is in the south-west of the overworld, where the game has another sky and
// lights the ground red.
bool under_red_sky(double x, double z);

// `daylight` goes from 0 to 1, as the segment table has it for an hour.
DayColours day_colours(const Rules& rules, float daylight, bool red_sky);

// `colour` lit by `day`, both out of 255, truncated to an integer as the game does.
std::array<float, 3> in_daylight(const std::array<float, 3>& colour, const std::array<float, 3>& day);

// A terrain segment's settings as the game changes them while the player is under the red sky (1.5C `00442b90`).
data::SegmentSettings under_red_sky(data::SegmentSettings segment_settings);

// The same settings as the game changes them while the camera is under water.
data::SegmentSettings under_water(const Rules& rules, data::SegmentSettings segment_settings);

// The fog of a terrain segment in world units. Ground fog depends on a point's view-space depth,
// all other fog on the distance from the camera.
level::Fog fog_of(const data::SegmentSettings& settings, const level::Colour& colour);

// The weight of daytime at an hour from 0 to 24: 0 at midnight, 0.5 at noon (Steam `00574350`).
float day_fraction(float hour);

// The part of the sunlight that is the same for all objects of the overworld. From it the game
// gives each object its own light, positioned by the object's bounding sphere and dimmed by the
// shade at the object (1.5C `0048d480`, Steam `004a4800`).
struct Sun {
    // The offset of an object's light from the centre of its bounding sphere, in world units:
    // `offset_per_radius` times the sphere's radius, plus `offset`.
    formats::Vec3 offset_per_radius;
    formats::Vec3 offset;
    // The light's range for each unit of the sphere's radius. The range is at least one world unit.
    float range_per_radius = 0;
    // The share of the light at full intensity that an unshaded object receives, and the ambient
    // light that comes with it. A shaded object receives proportionally less of both.
    level::Colour colour{};
    level::Colour ambient{};
    // Added to each channel of the ambient light, clamped to 1: `ambient_boost_in_shade` in full
    // shade, and `ambient_boost_by_light` more in no shade.
    float ambient_boost_in_shade = 0;
    float ambient_boost_by_light = 0;

    bool operator==(const Sun&) const = default;
};

// `day` is the colour that the game lights the ground with, `hour` goes from 0 to 24, and `factors`
// are the shares of light that the object receives.
Sun sun_of(const Rules& rules, const std::array<float, 3>& day, float hour, const data::LightFactors& factors);

// The sunlight on one object of the overworld.
struct Sunlight {
    // In world units.
    formats::Vec3 position;
    float range = 0;
    // The object's share of the light at full intensity, and the ambient light that comes with it.
    level::Colour colour{};
    level::Colour ambient{};

    bool operator==(const Sunlight&) const = default;
};

// `centre` and `radius` are the object's bounding sphere in world units, and `shade` is the value
// of `shade_under` at its centre.
Sunlight sunlight(const Sun& sun, const formats::Vec3& centre, float radius, std::uint8_t shade);
Sunlight sunlight(const Rules& rules, const std::array<float, 3>& day, float hour, const formats::Vec3& centre,
                  float radius, std::uint8_t shade, const data::LightFactors& factors);

// The fog for a view distance `times` the game's: it starts and ends that many times as far, so
// as much of the view is clear as in the game.
level::Fog stretched(level::Fog fog, float times);

} // namespace odl::terrain
