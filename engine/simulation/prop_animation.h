#pragma once

#include "engine/model/playback.h"

#include <cstdint>
#include <optional>

namespace odl::simulation {

// The animation actions of a prop, with the action numbers of the game (1.5C `0044a830`, Steam `0045b410`). A new
// prop is off: a chest shut, a lever up, a crate whole.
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

// The animation ids of a prop's model.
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
    // When set, `animation` plays once and then this one loops. Otherwise `animation` loops.
    std::optional<std::uint8_t> then;
    // The blend-in time of the animation, in seconds.
    float ease = 0;
    // Whether the game stops the prop's current animation before it starts this one. Otherwise it blends from the
    // current animation, which keeps playing when the model lacks the new one.
    bool stops_the_rest = true;

    bool operator==(const PropPlay&) const = default;
};

// `kind` is the prop's record of D6PROP.DAT.
PropPlay play_of(PropAction action, std::uint16_t kind);

// Makes a prop do an action at `now`. When the model lacks the animation of the action, the prop then plays nothing
// if the game stops the current animation, and keeps playing it otherwise.
void act(model::Playback& playback, const model::AnimationSet& set, PropAction action, std::uint16_t kind, double now);

} // namespace odl::simulation
