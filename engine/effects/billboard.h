#pragma once

#include "engine/data/effect_table.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>

namespace odl::effects {

using Blend = data::EmitterKind::Blend;

// A frame of an effect texture on a quad, in world units
// (docs/systems/effect-drawing.md#billboards). The quad faces the camera unless it is given the
// two directions that it lies along.
struct Billboard {
    formats::Vec3 centre;
    float half_width = 0;
    float half_height = 0;
    // The number of the effect texture, or 0 for none: the quad is of its colour alone.
    std::uint16_t texture = 0;
    std::uint16_t frame = 0;
    // From 0 to 1.
    float opacity = 1.0F;
    Blend blend = Blend::Additive;
    // A particle fades out over the last fifth of the distance that effects are drawn to.
    bool fades_far_away = false;
    // What the colour of its texture is multiplied by: the light on a particle that is lit.
    std::array<float, 3> colour{1.0F, 1.0F, 1.0F};
    // Unit vectors along its width and up its height, for a quad that lies flat or runs along a
    // beam. Both zero for one that faces the camera.
    formats::Vec3 across{};
    formats::Vec3 up{};

    bool operator==(const Billboard&) const = default;
};

} // namespace odl::effects
