#pragma once

#include "engine/data/effect_table.h"

#include <array>
#include <compare>
#include <cstdint>
#include <optional>

namespace odl::simulation {

// An emitter on a socket of a creature's body: on the hand of a creature that casts, or of one whose hands burn or
// freeze (docs/systems/effects/carried-emitters.md).
struct HandEmitter {
    // The creature's number.
    std::uint32_t creature = 0;
    std::uint8_t socket = 0;
    // A kind of emitter. Each texture that is set replaces the one of the kind at its place.
    std::uint8_t emitter = 0;
    std::array<std::optional<std::uint16_t>, data::EmitterKind::max_textures> textures{};
    bool silent = false;

    auto operator<=>(const HandEmitter&) const = default;
};

// The effect that a status keeps on a creature, at a socket of its body. The kind is one that is held
// (`effects::EffectBehaviour::held`).
struct StatusVisual {
    std::uint32_t creature = 0;
    std::uint8_t socket = 0;
    std::uint8_t kind = 0;

    auto operator<=>(const StatusVisual&) const = default;
};

} // namespace odl::simulation
