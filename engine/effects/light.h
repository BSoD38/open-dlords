#pragma once

#include "engine/formats/vec3.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"
#include "engine/terrain/ground_light.h"
#include "engine/terrain/object_light.h"

#include <array>
#include <cstdint>
#include <optional>
#include <random>

namespace odl::effects {

// The kinds of effect that light what is around them (1.5C `0044f740`, Steam `00463610`), by the
// game's numbers.
enum class LitKind : std::uint8_t {
    Burst = 102,
    FireMissile = 111,
    Bolt = 115,
    Flare = 116,
    Orb = 117,
    Swirl = 121,
    ShadowMissile = 126,
    ShadowFlare = 127,
};

std::optional<LitKind> lit_kind(unsigned number);

// A kind of effect, by the game's number.
struct EffectKind {
    std::uint8_t number = 0;

    constexpr EffectKind() = default;
    constexpr explicit EffectKind(std::uint8_t of) : number(of) {}
    constexpr EffectKind(LitKind lit) : number(static_cast<std::uint8_t>(lit)) {}

    bool operator==(const EffectKind&) const = default;
};

// Random values that the game rolls every frame for the light of an effect, each in [0, 1).
struct Flicker {
    float tint = 0;
    float shade = 0;
    float radius = 0;
    float extra = 0;

    template <std::uniform_random_bit_generator Random>
    static Flicker drawn(Random& random) {
        std::uniform_real_distribution<float> unit_random(0.0F, 1.0F);
        const float tint = unit_random(random);
        const float shade = unit_random(random);
        const float radius = unit_random(random);
        return {tint, shade, radius, unit_random(random)};
    }
};

struct Light {
    // Out of 255.
    std::array<float, 3> colour{};
    // In level units, as `level::MovingLight` has them.
    float radius = 0;
    float extra = 0;

    // Each takes the effect's position in world units and gives the light in the units of what
    // it lights: level units in a level, world units over the overworld.
    level::MovingLight on_walls(const formats::Vec3& position) const;
    level::PointLight on_level_objects(const formats::Vec3& position) const;
    terrain::GroundLight on_ground(const formats::Vec3& position) const;
    terrain::ObjectLight on_overworld_objects(const formats::Vec3& position) const;

    bool operator==(const Light&) const = default;
};

// `brightness` goes from 0 to 1: `Effect::brightness`. Returns nothing at 0.
std::optional<Light> light_of(LitKind kind, float brightness, const Flicker& flicker);

} // namespace odl::effects
