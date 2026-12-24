#pragma once

#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/fog.h"
#include "engine/terrain/rules.h"

#include <array>
#include <cstdint>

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

// The light of the day on the things of the overworld, as far as it is the same for them all.
// The game makes each thing a light of its own from it, which stands by the ball the thing is
// taken for and is dimmed by the shade the thing stands in (1.5C `0048d480`, Steam `004a4800`).
struct Sun {
    // Where a thing's light stands from the middle of the thing's ball, in world units:
    // `aside_by_radius` for each unit of the ball's radius, and `raised`.
    formats::Vec3 aside_by_radius;
    formats::Vec3 raised;
    // How far the light reaches for each unit of the ball's radius: one world unit at the least.
    float reach_by_radius = 0;
    // What a thing in no shade takes of the light where it is at full strength, and the ambient
    // light that comes with it. A thing in shade takes as much less of both.
    level::Colour colour{};
    level::Colour ambient{};
    // Added to each part of the ambient light, 1 at the most: `lift_in_shade` in full shade, and
    // `lift_by_light` more in none.
    float lift_in_shade = 0;
    float lift_by_light = 0;

    bool operator==(const Sun&) const = default;
};

// `day` is what the game lights the ground by, `hour` goes from 0 to 24, and `factors` are what
// a thing takes of the light on it.
Sun sun_of(const Rules& rules, const std::array<float, 3>& day, float hour, const data::LightFactors& factors);

// The light of the day on one thing of the overworld.
struct Sunlight {
    // In world units.
    formats::Vec3 place;
    float range = 0;
    // What the thing takes of the light where it is at full strength, and the ambient light
    // that comes with it.
    level::Colour colour{};
    level::Colour ambient{};

    bool operator==(const Sunlight&) const = default;
};

// `centre` and `radius` are the thing's ball in world units and `shade` what `shade_under` gives
// at its centre.
Sunlight sunlight(const Sun& sun, const formats::Vec3& centre, float radius, std::uint8_t shade);
Sunlight sunlight(const Rules& rules, const std::array<float, 3>& day, float hour, const formats::Vec3& centre,
                  float radius, std::uint8_t shade, const data::LightFactors& factors);

// The fog of a view that reaches `times` as far as the game's: it starts and ends that many
// times as far, so as much of the view is clear as in the game.
level::Fog stretched(level::Fog fog, float times);

} // namespace odl::terrain
