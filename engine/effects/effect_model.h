#pragma once

#include "engine/formats/vec3.h"

#include <cstdint>

namespace odl::effects {

// A model of the effect table as an effect shows it, in world units.
struct EffectModel {
    std::uint16_t number = 0;
    formats::Vec3 position;
    // As `model::world_transform` takes them.
    formats::Vec3 angles;
    float scale = 1.0F;
    float opacity = 1.0F;

    bool operator==(const EffectModel&) const = default;
};

} // namespace odl::effects
