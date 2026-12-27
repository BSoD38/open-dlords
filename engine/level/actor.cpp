#include "engine/level/actor.h"

#include "engine/level/creature_animation.h"

#include <utility>

namespace odl::level {

namespace {

const model::AnimationSet no_animations;

std::set<std::uint8_t> animations_of(const Creature& creature, const std::optional<CharacterScript>& script,
                                     const data::ActionTable& table) {
    namespace action = creature_action;
    std::set<std::size_t> actions{action::stand, action::walk, action::run, action::stalk, creature.action};
    if (script) {
        actions.merge(script->actions());
    }
    std::set<std::uint8_t> numbers{creature_stance::fighting};
    for (const auto number : actions) {
        for (const auto& play : table.plays(number, creature.body)) {
            const auto at_ease = creature_stance::at_ease;
            numbers.insert(
                {play.animation.value_or(at_ease), play.mirrored.value_or(at_ease), play.next.value_or(at_ease)});
        }
    }
    return numbers;
}

} // namespace

bool acts(const Creature& creature) { return !creature.unseen && !creature.dead; }

Actor::Actor(const Creature& which, const formats::MonsterRecord& kind, std::optional<CharacterScript> script,
             const data::ActionTable& actions)
    : creature(which), life(creature, kind, 0.0F, script), actions_(&actions), animations_(&no_animations),
      numbers_(animations_of(creature, script, actions)), action_(which.action), random_(which.number) {
    creature.position = life.position();
}

void Actor::start(const model::AnimationSet& animations, float radius, double now) {
    animations_ = &animations;
    life.set_radius(radius);
    as_made_.play(animations, creature_stance::at_ease, 0.0);
    if (action_ == creature_action::stand) {
        playback_ = as_made_;
        return;
    }
    // It is in the pose from the start: the easing is over.
    constexpr double already = 1.0;
    act(playback_, animations, *actions_, action_, {creature.body, creature.mirrored}, now - already);
}

void Actor::update(float seconds, double now, const Paths& paths, std::int32_t level, WorldFlags& flags,
                   const std::optional<Member>& member) {
    const bool was_seen = is_seen();
    life.update(seconds, {paths, level, flags, random_, member});
    const Performer performer{creature.body, creature.mirrored,
                              life.fights() ? creature_stance::fighting : creature_stance::at_ease};
    if (const auto next = life.take_action()) {
        action_ = *next;
        const auto does = [&](std::size_t number) {
            return act(playback_, *animations_, *actions_, number, performer, now);
        };
        // Most bodies have no animation for stalking.
        const bool played = does(action_) || (action_ == creature_action::stalk && does(creature_action::walk));
        const auto* base = playback_.find(model::Playback::Role::Base);
        done_at_ = played && base != nullptr ? base->ends : now;
    }
    if (done_at_ && *done_at_ <= now) {
        done_at_.reset();
        life.finish(action_);
    }
    level::update(playback_, *animations_, *actions_, performer, now);
    if (life.position() != creature.position || life.heading() != creature.heading || is_seen() != was_seen) {
        creature.position = life.position();
        creature.heading = life.heading();
        moved = true;
    }
}

formats::Vec3 Actor::middle() const {
    return creature.position + formats::Vec3{0.0F, life.body().height / 2.0F, 0.0F};
}

void Actor::stand_in_the_way(Obstacles& obstacles) const {
    if (is_seen()) {
        obstacles.set_creature(creature.number, life.body(), creature.position);
    } else {
        obstacles.drop_creature(creature.number);
    }
}

} // namespace odl::level
