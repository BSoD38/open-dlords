#pragma once

#include "engine/data/action_table.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <set>

namespace odl::simulation {

// The animations that a creature stands in while it does nothing.
namespace creature_stance {
inline constexpr std::uint8_t at_ease = 0;
inline constexpr std::uint8_t fighting = 9;
inline constexpr std::uint8_t fighting_with_bow = 62;
inline constexpr std::uint8_t hovering = 152;
inline constexpr std::uint8_t swimming = 170;
} // namespace creature_stance

// The seconds over which the game has a creature leave what is held over its body.
inline constexpr float ease_of_letting_go = 0.35F;

// What decides which animations a creature does an action with.
struct Performer {
    std::size_t body = 0;
    bool mirrored = false;
    std::uint8_t stance = creature_stance::at_ease;
};

// The numbers of the animations that a creature of a body plays for some actions.
std::set<std::uint8_t> animations_of(const std::set<std::size_t>& actions, std::size_t body,
                                     const data::ActionTable& table);

// Has a creature do an action of the table at `now` (1.5C `00449550` and `00449fb0`). `chance`, from
// 0 to 1, picks one of the ways to do it, and an animation that the whole body is in plays at `speed`
// (Steam `0045bb60`). False when the number is no action of a creature or its model lacks the animation.
bool act(model::Playback& playback, const model::AnimationSet& set, const data::ActionTable& table, std::size_t action,
         const Performer& creature, double now, float chance = 0, float speed = 1);

// To be called for every frame: what a creature plays goes on to `now`, and one that stands
// goes into its stance (1.5C `00497cc0`).
void update(model::Playback& playback, const model::AnimationSet& set, const data::ActionTable& table,
            const Performer& creature, double now);

} // namespace odl::simulation
