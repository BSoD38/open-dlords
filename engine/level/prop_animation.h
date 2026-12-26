#pragma once

#include "engine/model/playback.h"

#include <cstdint>
#include <optional>

namespace odl::level {

// What the game has a prop do with the animations of its model, by the number it asks for it
// with (1.5C `0044a830`, Steam `0045b410`). A prop is off as the game makes it: a chest shut, a
// lever up, a crate whole.
enum class PropAction : std::uint8_t {
    StayOff = 18,
    TurnOn = 19,
    StayOn = 20,
    TurnOff = 21,
    TalkShort = 22,
    TalkLong = 23,
    TalkVeryLong = 24,
    Twitch = 25,
};

// The numbers that the game plays the animations of a prop's model by.
namespace prop_animation {
inline constexpr std::uint8_t talk_short = 90;
inline constexpr std::uint8_t talk_long = 91;
inline constexpr std::uint8_t talk_very_long = 92;
inline constexpr std::uint8_t twitch = 93;
inline constexpr std::uint8_t off = 100;
inline constexpr std::uint8_t turning_on = 101;
inline constexpr std::uint8_t on = 102;
inline constexpr std::uint8_t turning_off = 103;
} // namespace prop_animation

// How the game plays an action.
struct PropPlay {
    std::uint8_t animation = 0;
    // The animation is played once and this one loops after it. Without it the animation loops.
    std::optional<std::uint8_t> then;
    // The seconds over which the animation is eased in.
    float ease = 0;
    // Whether the game stops what the prop plays before it starts the animation. Otherwise the
    // prop goes on with that when its model lacks the animation, and is eased out of it.
    bool stops_the_rest = true;

    bool operator==(const PropPlay&) const = default;
};

// `kind` is the prop's record of D6PROP.DAT.
PropPlay play_of(PropAction action, std::uint16_t kind);

// Has a prop do an action at `now`. One whose model lacks the animation of the action plays
// nothing afterwards where the game stops what it played, and goes on with that otherwise.
// Nothing is eased.
void act(model::Playback& playback, const model::AnimationSet& set, PropAction action, std::uint16_t kind, double now);

} // namespace odl::level
