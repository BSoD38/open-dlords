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
    // The length of the curve that the texture covers once.
    float texture_length = 1.0F;
    // The texture coordinate at its start.
    float texture_start = 0;
    // From 0 to 1.
    float opacity = 1.0F;
    // Of its core, and of its glow at its start.
    std::array<float, 3> colour{};
    // Of its glow at its end.
    std::array<float, 3> end_colour{};
};

} // namespace odl::effects
