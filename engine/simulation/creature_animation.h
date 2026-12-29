#pragma once

#include "engine/data/action_table.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <set>

namespace odl::simulation {

// The animation that a creature plays while it does nothing, by stance.
namespace creature_stance {
inline constexpr std::uint8_t at_ease = 0;
inline constexpr std::uint8_t fighting = 9;
inline constexpr std::uint8_t fighting_with_bow = 62;
inline constexpr std::uint8_t hovering = 152;
inline constexpr std::uint8_t swimming = 170;
} // namespace creature_stance

// The blend-out time, in seconds, with which the game releases a held animation over the body.
inline constexpr float ease_of_letting_go = 0.35F;

// What decides which animations a creature does an action with.
struct Performer {
    std::size_t body_type = 0;
    bool mirrored = false;
    std::uint8_t stance = creature_stance::at_ease;
};

// The ids of the animations that a creature of this body type plays for the actions.
std::set<std::uint8_t> animations_of(const std::set<std::size_t>& actions, std::size_t body_type,
                                     const data::ActionTable& table);

// Makes a creature do an action of the table at `now` (1.5C `00449550` and `00449fb0`). `chance`, from 0 to 1, picks
// one of the variants of the action. `speed` is the playback rate of a full-body animation (Steam `0045bb60`). False
// when the number is no creature action or the model lacks the animation.
bool act(model::Playback& playback, const model::AnimationSet& set, const data::ActionTable& table, std::size_t action,
         const Performer& creature, double now, float chance = 0, float speed = 1);

// Call every frame. Advances the animations of a creature to `now`, and puts a standing creature into its stance
// (1.5C `00497cc0`).
void update(model::Playback& playback, const model::AnimationSet& set, const data::ActionTable& table,
            const Performer& creature, double now);

} // namespace odl::simulation
