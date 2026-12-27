#include "actor.h"

#include "engine/formats/npc_script.h"
#include "engine/level/creature_animation.h"

#include <exception>
#include <iostream>
#include <utility>

using namespace odl;

bool acts(const level::Creature& creature) { return !creature.unseen && !creature.dead; }

std::optional<level::CharacterScript> script_of(const level::Creature& creature, const CreatureTables& tables,
                                                std::set<std::uint8_t>& played) {
    namespace action = level::creature_action;
    std::set<std::size_t> actions{action::stand, action::walk, action::run, action::stalk, creature.action};
    std::optional<level::CharacterScript> script;
    const auto kind = formats::MonsterRecord::parse(tables.monsters.record(creature.kind));
    if (kind.npc != 0 && tables.scripts) {
        try {
            auto code = formats::disassemble_npc_script(tables.scripts->bytecode(kind.npc));
            script.emplace(std::move(code), static_cast<std::int32_t>(creature.instance), kind.npc);
            actions.merge(script->actions());
        } catch (const std::exception& error) {
            std::cerr << "dlview: the script of monster " << creature.kind << ": " << error.what() << '\n';
        }
    }
    played.insert(level::creature_stance::fighting);
    for (const auto number : actions) {
        for (const auto& play : tables.actions.plays(number, creature.body)) {
            const auto at_ease = level::creature_stance::at_ease;
            played.insert(
                {play.animation.value_or(at_ease), play.mirrored.value_or(at_ease), play.next.value_or(at_ease)});
        }
    }
    return script;
}

level::Member member_at(const formats::Vec3& feet) { return {feet, level::body_of(formats::MonsterRecord{})}; }

Actor::Actor(const level::Creature& which, const CreatureTables& tables, float radius,
             std::optional<level::CharacterScript> script)
    : creature(which), life(creature, formats::MonsterRecord::parse(tables.monsters.record(creature.kind)), radius,
                            std::move(script)),
      action(which.action), random(which.number) {
    creature.position = life.position();
}

void Actor::start(const model::AnimationSet& animations, const data::ActionTable& actions, double now) {
    as_made.play(animations, level::creature_stance::at_ease, 0.0);
    if (action == level::creature_action::stand) {
        playback = as_made;
        return;
    }
    // It is in the pose from the start: the easing is over.
    constexpr double already = 1.0;
    level::act(playback, animations, actions, action, {creature.body, creature.mirrored}, now - already);
}

bool Actor::update(float seconds, double now, const level::Surroundings& around,
                   const model::AnimationSet& animations, const data::ActionTable& actions) {
    life.update(seconds, around);
    const level::Performer performer{creature.body, creature.mirrored,
                                     life.fights() ? level::creature_stance::fighting
                                                   : level::creature_stance::at_ease};
    if (const auto next = life.take_action()) {
        action = *next;
        const auto does = [&](std::size_t number) {
            return level::act(playback, animations, actions, number, performer, now);
        };
        // Most bodies have no animation for stalking.
        const bool played = does(action) || (action == level::creature_action::stalk &&
                                             does(level::creature_action::walk));
        const auto* base = playback.find(model::Playback::Role::Base);
        done_at = played && base != nullptr ? base->ends : now;
    }
    if (done_at && *done_at <= now) {
        done_at.reset();
        life.finish(action);
    }
    level::update(playback, animations, actions, performer, now);
    if (life.position() == creature.position && life.heading() == creature.heading) {
        return false;
    }
    creature.position = life.position();
    creature.heading = life.heading();
    return true;
}

void Actor::stand_in_the_way(level::Obstacles& obstacles) const {
    if (is_seen()) {
        obstacles.set_creature(creature.number, life.body(), creature.position);
    } else {
        obstacles.drop_creature(creature.number);
    }
}

formats::SceneObjectId Actor::id(std::uint32_t level) const {
    return {level * formats::SceneObjectId::ids_per_level + creature.object};
}

level::SceneEvents::Occupant Actor::occupant(std::uint32_t level) const {
    const auto& feet = creature.position;
    return {{feet.x, feet.y + life.body().height / 2.0F, feet.z}, id(level)};
}

std::optional<float> Actor::seen_along(const formats::Vec3& eye, const formats::Vec3& ahead) const {
    const float radius = life.body().height / 2.0F;
    const auto to_middle = creature.position + formats::Vec3{0.0F, radius, 0.0F} - eye;
    const float along = dot(to_middle, ahead);
    const bool is_met = is_seen() && along > 0.0F && length(to_middle - ahead * along) <= radius;
    return is_met ? std::optional(along) : std::nullopt;
}
