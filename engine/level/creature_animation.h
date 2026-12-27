#pragma once

#include "engine/data/action_table.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <set>

namespace odl::level {

// The numbers of the actions that the engine itself asks for.
namespace creature_action {
inline constexpr std::size_t stand = 0;
inline constexpr std::size_t walk = 1;
inline constexpr std::size_t run = 2;
inline constexpr std::size_t step_right = 3;
inline constexpr std::size_t step_left = 4;
inline constexpr std::size_t step_back = 5;
inline constexpr std::size_t jump = 6;
inline constexpr std::size_t land = 8;
inline constexpr std::size_t die = 12;
// Walks up to somebody whom it is about to fight, if its body has an animation for that.
inline constexpr std::size_t stalk = 17;
// The first of eight ways for a member of the party to pass the time.
inline constexpr std::size_t first_idle = 32;
inline constexpr std::size_t idle_count = 8;
inline constexpr std::size_t flinch = 76;
// Gets up from the ground: a dormant character that does so is awake at the end of it.
inline constexpr std::size_t get_up = 78;
// The poses of statues.
inline constexpr std::size_t statue = 81;
inline constexpr std::size_t second_statue = 83;
inline constexpr std::size_t swim = 99;
inline constexpr std::size_t land_hard = 153;
inline constexpr std::size_t fall = 158;
} // namespace creature_action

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
// 0 to 1, picks one of the ways to do it. False when the number is no action of a creature or its
// model lacks the animation.
bool act(model::Playback& playback, const model::AnimationSet& set, const data::ActionTable& table, std::size_t action,
         const Performer& creature, double now, float chance = 0);

// To be called for every frame: what a creature plays goes on to `now`, and one that stands
// goes into its stance (1.5C `00497cc0`).
void update(model::Playback& playback, const model::AnimationSet& set, const data::ActionTable& table,
            const Performer& creature, double now);

} // namespace odl::level
