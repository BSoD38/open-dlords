#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>

namespace odl::effects {

// The effect texture of lightning. The core of a bolt is its upper half and the glow around it
// its lower half, and it repeats along the bolt.
inline constexpr std::uint16_t lightning_texture = 12;

// A bolt of lightning at one moment, in world units: a strip along a cubic Hermite curve, turned
// about it to face the camera (docs/systems/effect-drawing.md#lightning).
struct Lightning {
    formats::Vec3 start;
    formats::Vec3 end;
    formats::Vec3 start_tangent;
    formats::Vec3 end_tangent;
    // The length of curve that one repeat of the texture covers.
    float texture_length = 1.0F;
    // The texture coordinate at its start.
    float texture_start = 0;
    // From 0 to 1.
    float opacity = 1.0F;
    // The colour of the core, and of the glow at the start.
    std::array<float, 3> colour{};
    // The colour of the glow at the end.
    std::array<float, 3> end_colour{};
};

} // namespace odl::effects
