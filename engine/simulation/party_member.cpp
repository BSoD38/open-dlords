#include "engine/simulation/party_member.h"

#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <array>
#include <cmath>

namespace odl::simulation {

namespace {

namespace action = level::creature_action;

const model::AnimationSet no_animations;

constexpr float hard_landing = 2048.0F;
// It passes the time after two to four seconds in which it does nothing.
constexpr float least_time_until_idle = 2.0F;
constexpr std::size_t more_milliseconds_until_idle = 2000;
// The actions that pass the time, in the order of a row; after a row comes either of the two at random
// (1.5C `00490760`).
constexpr std::array<std::array<std::size_t, 4>, 2> idles{{{32, 37, 33, 39}, {38, 33, 32, 39}}};
// shortcut: no member holds anything, and the game passes over these two for one with an empty hand; ask
// the member once it can hold an item.
constexpr bool needs_a_full_hand(std::size_t idle) {
    return idle == 37 || idle == 38;
}

} // namespace

PartyMember::PartyMember(std::size_t body, const formats::Vec3& feet, float heading,
                         const data::ActionTable& actions)
    : movement(feet, heading, member_at(feet).body), body_(body), actions_(&actions), animations_(&no_animations),
      until_idle_(least_time_until_idle) {}

std::set<std::uint8_t> PartyMember::animations() const {
    std::set<std::size_t> does{action::stand,     action::walk, action::run,  action::step_right, action::step_left,
                               action::step_back, action::jump, action::land, action::swim,       action::land_hard,
                               action::fall};
    for (const auto& row : idles) {
        does.insert(row.begin(), row.end());
    }
    auto numbers = animations_of(does, body_, *actions_);
    numbers.insert({creature_stance::at_ease, creature_stance::swimming});
    return numbers;
}

void PartyMember::start(const model::AnimationSet& animations, double now) {
    animations_ = &animations;
    playback_ = {};
    playback_.play(animations, creature_stance::at_ease, now);
    action_ = action::stand;
}

std::size_t PartyMember::next_idle() {
    for (;;) {
        const auto idle = idles[idle_row_][idle_];
        if (++idle_ == idles[idle_row_].size()) {
            idle_ = 0;
            idle_row_ = random_below(random_, idles.size());
        }
        if (!needs_a_full_hand(idle)) {
            return idle;
        }
    }
}

std::size_t PartyMember::action_now() const {
    using Motion = PartyMovement::Motion;
    switch (movement.motion()) {
    case Motion::Walks: return action::walk;
    case Motion::Runs: return action::run;
    case Motion::StepsBack: return action::step_back;
    case Motion::StepsLeft: return action::step_left;
    case Motion::StepsRight: return action::step_right;
    case Motion::Jumps: return action::jump;
    case Motion::Falls: return action::fall;
    case Motion::Swims: return action::swim;
    case Motion::Stands: break;
    }
    return action::stand;
}

void PartyMember::update(float seconds, double now, const Steering& steering, const Paths& paths) {
    movement.update(seconds, steering, paths);
    const Performer performer{body_, false,
                              movement.swims() ? creature_stance::swimming : creature_stance::at_ease};
    const auto does = [&](std::size_t number) {
        return act(playback_, *animations_, *actions_, number, performer, now);
    };
    const auto next = action_now();
    const auto landed_after = movement.landed_after();
    if (next != action_ || (landed_after && next == action::stand)) {
        const bool lands = landed_after && next == action::stand;
        const auto number = !lands ? next : *landed_after > hard_landing ? action::land_hard : action::land;
        if (!does(number)) {
            does(action::stand);
        }
        action_ = next;
        until_idle_ = least_time_until_idle;
    }
    const auto* base = playback_.find(model::Playback::Role::Base);
    if (next == action::stand && base != nullptr && base->number == creature_stance::at_ease) {
        until_idle_ -= seconds;
    }
    if (until_idle_ <= 0.0F) {
        does(next_idle());
        until_idle_ = least_time_until_idle +
                      static_cast<float>(random_below(random_, more_milliseconds_until_idle)) / 1000.0F;
    }
    simulation::update(playback_, *animations_, *actions_, performer, now);
}

level::Creature PartyMember::drawn() const {
    level::Creature creature;
    creature.body = body_;
    creature.position = movement.drawn_feet();
    creature.heading = std::fmod(movement.heading() + movement.body_turn() + heading_units_per_turn,
                                 heading_units_per_turn);
    return creature;
}

} // namespace odl::simulation
