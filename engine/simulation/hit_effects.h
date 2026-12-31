#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/simulation.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace odl::simulation {

// What the effects of an attack or a spell need to know about the attacker or the target.
struct Side {
    std::uint32_t number = 0;
    std::size_t body_type = 0;
    formats::Vec3 feet;
    float height = 0;
    float heading = 0;
    std::optional<std::uint8_t> shield_socket;

    // Three quarters up its body (1.5C `00426300`).
    formats::Vec3 chest() const { return feet + formats::Vec3{0.0F, 0.75F * height, 0.0F}; }
};
Side side_of(const Actor& actor);
Side side_of(const PlayerCharacter& player);

// 1.5C `00426d60`: a guard blocks an attack that comes from within an eighth of a turn to either side of where it
// faces.
bool is_at_the_guard_of(const Side& struck, const formats::Vec3& from, float half_the_arc = 128.0F);
// The unit vector from one place towards another.
formats::Vec3 direction_towards(const formats::Vec3& from, const formats::Vec3& to);

Simulation::EffectLaunch blood_of(const Side& hurt, std::uint8_t kind);
Simulation::EffectLaunch hit_effect_between(const Side& attacker, const Side& struck, std::uint8_t kind);
Simulation::EffectLaunch sparks_between(const Side& attacker, const Side& struck, bool blocked);

} // namespace odl::simulation
