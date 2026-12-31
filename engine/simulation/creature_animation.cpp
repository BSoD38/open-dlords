#include "engine/simulation/creature_animation.h"

#include "engine/level/creatures.h"

#include <algorithm>
#include <initializer_list>

namespace odl::simulation {

namespace {

using model::Playback;
using Role = Playback::Role;
using PlaybackMode = data::ActionTable::PlaybackMode;

bool among(std::uint8_t number, std::initializer_list<std::uint8_t> numbers) {
    return std::find(numbers.begin(), numbers.end(), number) != numbers.end();
}

bool is_fighting_stance(std::uint8_t stance) {
    return among(stance, {creature_stance::fighting, creature_stance::fighting_with_bow});
}

// Idle animations: looking around and turning on the spot.
bool passes_the_time(std::uint8_t number) {
    return among(number, {70, 71, 73, 74, 75, 85, 86});
}

bool steps_in_a_fight(std::uint8_t number) {
    return among(number, {45, 46});
}

// Before an animation over the body, the game takes the body out of the fighting stance and fighting steps.
void leave_fighting_stance(Playback& playback, const model::AnimationSet& set, const data::ActionTable& table,
                           const Performer& creature, double now) {
    const auto* base = playback.find(Role::Base);
    if (base == nullptr) {
        return;
    }
    const auto* next = playback.find(Role::Next);
    if (is_fighting_stance(base->number) || passes_the_time(base->number) ||
        (next != nullptr && is_fighting_stance(next->number))) {
        auto at_ease = creature;
        if (is_fighting_stance(creature.stance)) {
            at_ease.stance = creature_stance::at_ease;
        }
        act(playback, set, table, level::creature_action::stand, at_ease, now);
    } else if (steps_in_a_fight(base->number)) {
        act(playback, set, table, level::creature_action::walk, creature, now);
    }
}

} // namespace

std::set<std::uint8_t> animations_of(const std::set<std::size_t>& actions, std::size_t body_type,
                                     const data::ActionTable& table) {
    std::set<std::uint8_t> numbers;
    for (const auto action : actions) {
        for (const auto& play : table.plays(action, body_type)) {
            const auto at_ease = creature_stance::at_ease;
            numbers.insert(
                {play.animation.value_or(at_ease), play.mirrored.value_or(at_ease), play.next.value_or(at_ease)});
        }
    }
    return numbers;
}

bool act(Playback& playback, const model::AnimationSet& set, const data::ActionTable& table, std::size_t action,
         const Performer& creature, double now, float chance, float speed) {
    const auto& plays = table.plays(action, creature.body_type);
    if (plays.empty()) {
        return false;
    }
    const auto picked = static_cast<std::size_t>(std::clamp(chance, 0.0F, 1.0F) * static_cast<float>(plays.size()));
    const auto& play = plays[std::min(picked, plays.size() - 1)];
    const auto animation = (creature.mirrored ? play.mirrored : play.animation).value_or(creature.stance);
    switch (play.mode) {
    case PlaybackMode::Loop: return playback.play(set, animation, now, 0, play.ease, speed);
    case PlaybackMode::Once: {
        const bool played = playback.play(set, animation, now, 1, play.ease, speed);
        playback.queue(set, play.next.value_or(creature.stance), now, play.next_ease);
        return played;
    }
    case PlaybackMode::Overlay:
        leave_fighting_stance(playback, set, table, creature, now);
        return playback.play_over(set, animation, now, play.ease, speed);
    case PlaybackMode::OverlayLoop:
        leave_fighting_stance(playback, set, table, creature, now);
        return playback.hold_over(set, animation, now, play.ease, speed);
    }
    return false;
}

void update(Playback& playback, const model::AnimationSet& set, const data::ActionTable& table,
            const Performer& creature, double now) {
    playback.update(now);
    const auto* base = playback.find(Role::Base);
    const bool acts_over_it = playback.find(Role::Overlay) != nullptr || playback.find(Role::OverlayLoop) != nullptr;
    if (!acts_over_it && base != nullptr && base->number != creature.stance &&
        among(base->number, {creature_stance::at_ease, creature_stance::fighting, creature_stance::fighting_with_bow,
                             creature_stance::hovering, creature_stance::swimming})) {
        act(playback, set, table, level::creature_action::stand, creature, now);
    }
}

} // namespace odl::simulation
