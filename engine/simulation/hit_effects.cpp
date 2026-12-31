#include "engine/simulation/hit_effects.h"

#include <cmath>

namespace odl::simulation {

using formats::Vec3;

Side side_of(const Actor& actor) {
    const auto& creature = actor.creature;
    return {creature.number,          creature.body_type, creature.position,
            actor.life.body_height(), creature.heading,   creature.shield_socket};
}

Side side_of(const PartyMember& member) {
    const auto& movement = member.movement;
    return {level::first_party_member, member.body_type(), movement.drawn_feet(),
            movement.body().height,    movement.heading(), level::MembersShield};
}

bool is_at_the_guard_of(const Side& struck, const Vec3& from, float half_the_arc) {
    return std::abs(std::remainder(heading_towards(struck.feet, from) - struck.heading, heading_units_per_turn)) <
           half_the_arc;
}

Vec3 direction_towards(const Vec3& from, const Vec3& to) {
    const auto offset = to - from;
    const float apart = length(offset);
    return apart > 0.0F ? offset * (1.0F / apart) : Vec3{};
}

// 1.5C `0041b340`, as `0041ba50` calls it.
Simulation::EffectLaunch blood_of(const Side& hurt, std::uint8_t kind) {
    constexpr float before_it = 212.0F;
    const auto from = hurt.chest();
    return {kind, from, from + direction_of(hurt.heading) * before_it, hurt.number};
}

// 1.5C `0041b340`, as `00426780` calls it.
Simulation::EffectLaunch hit_effect_between(const Side& attacker, const Side& struck, std::uint8_t kind) {
    constexpr float apart = 512.0F;
    const auto from = struck.chest();
    return {kind, from, from + direction_towards(struck.feet, attacker.feet) * apart, struck.number};
}

// 1.5C `00426340`.
Simulation::EffectLaunch sparks_between(const Side& attacker, const Side& struck, bool blocked) {
    constexpr float up_from_a_shield_of_magic = 1024.0F;
    const auto where = rules::sparks_of(struck.body_type);
    const auto at = struck.feet + direction_towards(struck.feet, attacker.feet) * where.apart +
                    Vec3{0.0F, attacker.chest().y - attacker.feet.y - where.lower, 0.0F};
    Simulation::EffectLaunch effect{blocked ? where.kind_at_its_guard : where.kind, at, at};
    if (effect.kind != where.kind) {
        effect.to.y += up_from_a_shield_of_magic;
    }
    if (blocked && struck.shield_socket) {
        effect.shield = {struck.number, *struck.shield_socket, attacker.chest()};
    }
    return effect;
}

} // namespace odl::simulation
