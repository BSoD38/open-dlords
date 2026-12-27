#include "engine/simulation/prop_animation.h"

#include <algorithm>
#include <span>

namespace odl::simulation {

namespace {

// Heads that talk, which the game eases from one animation to the next.
constexpr std::uint16_t eased_over_a_second[] = {502, 503};
constexpr std::uint16_t eased_over_half_a_second[] = {122, 460};
constexpr float ease_of_talk = 0.25F;

bool among(std::uint16_t kind, std::span<const std::uint16_t> kinds) {
    return std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
}

} // namespace

PropPlay play_of(PropAction action, std::uint16_t kind) {
    using namespace prop_animation;
    PropPlay play;
    switch (action) {
    case PropAction::StayOff:
        play = {off, std::nullopt, 0.0F};
        break;
    case PropAction::TurnOn:
        play = {turning_on, on, 0.0F};
        break;
    case PropAction::StayOn:
        play = {on, std::nullopt, 0.0F};
        break;
    case PropAction::TurnOff:
        play = {turning_off, off, 0.0F};
        break;
    case PropAction::TalkShort:
        play = {talk_short, on, ease_of_talk};
        break;
    case PropAction::TalkLong:
        play = {talk_long, on, ease_of_talk};
        break;
    case PropAction::TalkVeryLong:
        play = {talk_very_long, on, ease_of_talk};
        break;
    case PropAction::Twitch:
        play = {twitch, on, ease_of_talk};
        break;
    }
    if (among(kind, eased_over_a_second)) {
        play.ease = 1.0F;
        play.stops_the_rest = false;
    } else if (among(kind, eased_over_half_a_second)) {
        play.ease = 0.5F;
        play.stops_the_rest = false;
    }
    return play;
}

void act(model::Playback& playback, const model::AnimationSet& set, PropAction action, std::uint16_t kind,
         double now) {
    const auto play = play_of(action, kind);
    if (play.stops_the_rest) {
        playback.stop();
    }
    playback.play(set, play.animation, now, play.then ? 1 : 0, play.ease);
    if (play.then) {
        playback.queue(set, *play.then, now);
    }
}

} // namespace odl::simulation
