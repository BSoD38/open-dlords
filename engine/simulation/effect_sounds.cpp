#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <utility>
#include <vector>

// What casts, spells and effects sound like (docs/systems/audio.md, "Casts and effects").
namespace odl::simulation {

using formats::Vec3;

void Simulation::start_sound_of(Combatant who, std::int32_t number) {
    const auto body = side(who);
    start_sound(number, body.feet, body.number);
}

std::int32_t Simulation::spell_hit_sound() { return rules::spell_hit_sound + rules::below(random_, 2); }

// 1.5C `00421380`, Steam `004245e0`.
void Simulation::start_sounds_of_hand_emitters() {
    constexpr std::int32_t flares_up = 17;
    std::vector<std::pair<std::uint32_t, std::uint8_t>> lit;
    for (const auto& emitter : hand_emitters()) {
        const std::pair hand{emitter.creature, emitter.socket};
        const auto who = find_combatant(emitter.creature);
        if (!emitter.silent && who && std::ranges::find(lit_hands_, hand) == lit_hands_.end() &&
            std::ranges::find(lit, hand) == lit.end()) {
            start_sound_of(*who, flares_up);
        }
        lit.push_back(hand);
    }
    lit_hands_ = std::move(lit);
}

// 1.5C `0053b210`, Steam `0056e290`.
void Simulation::start_sound_of_a_find(const Vec3& from) {
    sounds_.push_back({.number = find_sound,
                       .from = from,
                       .full_within = SoundStart::full_near_a_prop,
                       .silent_beyond = SoundStart::silent_far_from_a_prop});
}

} // namespace odl::simulation
