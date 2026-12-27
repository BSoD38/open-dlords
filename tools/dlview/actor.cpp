#include "actor.h"

#include "engine/formats/npc_script.h"
#include "engine/level/creature_animation.h"

#include <algorithm>
#include <exception>
#include <iostream>
#include <utility>

using namespace odl;

bool acts(const level::Creature& creature) {
    const bool stays = creature.dead || (creature.dormant && creature.action == level::creature_action::stand);
    return !creature.unseen && !stays;
}

std::optional<level::CharacterScript> script_of(const level::Creature& creature, const CreatureTables& tables,
                                                std::set<std::uint8_t>& played) {
    namespace action = level::creature_action;
    std::set<std::size_t> actions{action::stand, action::walk, action::run, creature.action};
    std::optional<level::CharacterScript> script;
    const auto kind = formats::MonsterRecord::parse(tables.monsters.record(creature.kind));
    if (kind.npc != 0 && tables.scripts && !creature.dormant) {
        try {
            auto code = formats::disassemble_npc_script(tables.scripts->bytecode(kind.npc));
            script.emplace(std::move(code), static_cast<std::int32_t>(creature.instance));
            actions.merge(script->actions());
        } catch (const std::exception& error) {
            std::cerr << "dlview: the script of monster " << creature.kind << ": " << error.what() << '\n';
        }
    }
    for (const auto number : actions) {
        for (const auto& play : tables.actions.plays(number, creature.body)) {
            const auto at_ease = level::creature_stance::at_ease;
            played.insert(
                {play.animation.value_or(at_ease), play.mirrored.value_or(at_ease), play.next.value_or(at_ease)});
        }
    }
    return script;
}

Actor::Actor(const level::Creature& which, const CreatureTables& tables, float radius,
             std::optional<level::CharacterScript> script)
    : creature(which), action(which.action) {
    if (!creature.dormant) {
        life.emplace(creature, formats::MonsterRecord::parse(tables.monsters.record(creature.kind)), radius,
                     std::move(script));
    }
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

bool Actor::update(float seconds, double now, const level::Paths& paths, std::int32_t level,
                   const model::AnimationSet& animations, const data::ActionTable& actions,
                   std::minstd_rand& random) {
    constexpr float longest_step = 1.0F / 30.0F;
    const level::Performer performer{creature.body, creature.mirrored};
    for (float left = seconds; left > 0.0F;) {
        const float step = std::min(left, longest_step);
        left -= step;
        const double then = now - left;
        if (life) {
            life->update(step, paths, level, random);
            if (const auto next = life->take_action()) {
                action = *next;
                level::act(playback, animations, actions, action, performer, then);
            }
        }
        level::update(playback, animations, actions, performer, then);
    }
    if (!life || (life->position() == creature.position && life->heading() == creature.heading)) {
        return false;
    }
    creature.position = life->position();
    creature.heading = life->heading();
    return true;
}
