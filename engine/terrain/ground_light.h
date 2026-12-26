#pragma once

#include "engine/formats/vec3.h"
#include "engine/terrain/rules.h"

#include <array>
#include <cstdint>
#include <span>

namespace odl::terrain {

// A light that the game puts on the overworld's ground for one frame (1.5C `0052f350`, Steam
// `005612a0`), in world units from the overworld's corner.
struct GroundLight {
    formats::Vec3 position;
    float radius = 0;
    // Red, green and blue out of 255.
    std::array<float, 3> colour{};

    bool operator==(const GroundLight&) const = default;
};

// What a light source blends into the ground where the release has it tint the ground, out of
// 255.
inline constexpr std::array<float, 3> light_source_tint{81.0F, 91.8F, 191.25F};

// What a light raises the ground's shade to at its centre, where the release has it do so.
float raised_to(const GroundLight& light);

struct LitGround {
    // The point's shade, which a light raises to its own intensity there where the release has
    // lights do so.
    std::uint8_t shade = 0;
    // How much of the lights reaches the point, out of 255.
    std::uint8_t light = 0;

    bool operator==(const LitGround&) const = default;
};

// `point` is a point of the grid and `shade` its own shade.
LitGround lit(const Rules& rules, std::span<const GroundLight> lights, const formats::Vec3& point, std::uint8_t shade);

// The same for what stands at `x` and `z` on ground `ground` high, with `shade` what
// `shade_under` gives: the light of the grid's point at the corner of the position's cell. The
// nine points of `shade_under` are taken at that height and the shade is raised as a whole,
// where the game raises each point's shade before it weighs them.
LitGround lit_under(const Rules& rules, std::span<const GroundLight> lights, float x, float z, float ground,
                    std::uint8_t shade);

// The colour of a point of the ground, out of 255: `own`, as `colour_of` gives it for the
// point's lit shade, in the light of the day `day`, and where `light` of the lights reaches the
// point, blended with what the release shows there (1.5C `00536760`, Steam `00566cb0`). `hour`
// goes from 0 to 24.
std::array<float, 3> ground_colour(const Rules& rules, const std::array<float, 3>& own,
                                   const std::array<float, 3>& day, std::uint8_t light, float hour);

// Likewise the colour of a sprite of the ground cover over ground of that lit shade (1.5C
// `0052ada0`, Steam `0054f8e0`).
std::array<float, 3> cover_colour(const Rules& rules, std::uint8_t shade, const std::array<float, 3>& day,
                                  std::uint8_t light, float hour);

} // namespace odl::terrain
