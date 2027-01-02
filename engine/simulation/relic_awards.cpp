#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

// The awards for the relics of segment 12 (docs/systems/scene-logic.md, "The relics of Talendor"; 1.5C `0045d1e0` and
// `004ece90`, Steam `0046c410` and `004fe1c0`).
namespace odl::simulation {

void Simulation::give_relic_award() {
    constexpr std::int32_t shrine = 12;
    constexpr std::int32_t award_due = 11;
    struct Show {
        std::uint8_t effect;
        std::int32_t cue;
    };
    constexpr Show given{96, 34};
    constexpr Show withheld{125, 38};
    if (events_->segment() != shrine || flags_->get(shrine, award_due) == 0) {
        return;
    }
    flags_->set(shrine, award_due, 0);
    auto* character = player_character();
    if (character == nullptr || !growth_) {
        return;
    }
    const auto show = growth_->give_relic_award(*character) ? given : withheld;
    const auto body = side_of(*player_);
    pending_effects_.push_back(hit_effect_between(body, body, show.effect));
    start_sound(show.cue, body.feet);
}

} // namespace odl::simulation
