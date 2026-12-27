#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <optional>

namespace odl::effects {

// A model of the effect table as an effect shows it, in world units.
struct EffectModel {
    // Of a model that is animated as a prop is: whether it is turned on, or off again, and for
    // how long it has been.
    struct Turned {
        bool on = false;
        float seconds = 0;

        bool operator==(const Turned&) const = default;
    };

    std::uint16_t number = 0;
    formats::Vec3 position;
    // As `model::world_transform` takes them.
    formats::Vec3 angles;
    float scale = 1.0F;
    float opacity = 1.0F;
    // Of a model on a socket of a body: its world transform, as `model::world_transform` gives
    // one, in place of the position, the angles and the scale.
    std::optional<std::array<float, 16>> transform{};
    // The id of the effect that shows it.
    std::uint32_t effect = 0;
    std::optional<Turned> turned{};

    bool operator==(const EffectModel&) const = default;
};

} // namespace odl::effects
