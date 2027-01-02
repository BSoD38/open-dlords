#include "engine/simulation/simulation.h"

#include <algorithm>
#include <array>

// Galdryn's Horn (docs/systems/inventory.md, "Galdryn's Horn"; 1.5C `00424070`, Steam `00435460`).
namespace odl::simulation {

namespace {

using formats::Vec3;

struct HornCall {
    std::int32_t segment;
    // World flags of the segment: the horn calls while `ready` is 1 and `called` is 0, and sets `called`.
    std::int32_t ready;
    std::int32_t called;
    // The number of the NPC script of the creature that it calls.
    std::int32_t script;
};
constexpr std::array horn_calls{HornCall{6, 11, 13, 52}, HornCall{0, 33, 32, 104}};

} // namespace

void Simulation::blow_horn() {
    constexpr std::uint8_t glow = 128;
    constexpr std::int32_t blast = 9;
    constexpr float busy = 1.8F;
    constexpr float aim_share = 0.75F;
    constexpr float reach = 8192.0F;
    const auto& movement = player_->movement;
    const Vec3 rise{0.0F, aim_share * movement.body().height, 0.0F};
    const auto from = movement.feet() + rise;
    start_sound(blast, from);
    const std::int32_t segment = events_ != nullptr ? events_->segment() : 0;
    const auto call = std::ranges::find(horn_calls, segment, &HornCall::segment);
    if (call == horn_calls.end() || flags_->get(segment, call->ready) != 1 || flags_->get(segment, call->called) != 0) {
        player_->use_item(busy);
    } else {
        flags_->set(segment, call->called, 1);
        const auto called = std::ranges::find_if(actors_, [&](const Actor& actor) {
            const auto* script = actor.life.script();
            return script != nullptr && script->number() == call->script;
        });
        if (called != actors_.end() && !called->life.gone()) {
            const auto to = called->life.position() + Vec3{0.0F, aim_share * called->life.body_height(), 0.0F};
            pending_effects_.push_back({glow, from, to, called->creature.number, {}, level::player_number});
            return;
        }
    }
    auto ahead = from + direction_of(movement.heading()) * reach;
    ahead = paths_.meets(from, ahead).value_or(ahead);
    pending_effects_.push_back(
        {glow, from, place_on_ground(ahead).value_or(ahead) + rise, {}, {}, level::player_number});
}

} // namespace odl::simulation
