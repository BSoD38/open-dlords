#include "engine/simulation/simulation.h"

#include <algorithm>
#include <cmath>
#include <limits>

// 1.5C `00494bf0`, `00417b50`; Steam `004aa4a0`, `0041d900`.

namespace odl::simulation {

namespace {

using formats::PropRecord;
using formats::Vec3;

// In world units.
constexpr float reach = 2048.0F;
constexpr float reach_of_a_corpse = 4096.0F;
constexpr float at_the_feet = 512.0F;
constexpr float usual_radius = 512.0F;
// shortcut: the game sees an item with an emitter by the bounding sphere of its model, as it does a prop; do so once an
// item behind an edge is missed.
constexpr float height_of_an_item = 256.0F;
// How far over its feet the player reaches for a prop or an item.
constexpr float reach_up = 1536.0F;
// More than the distance and the angle of an item at the feet come to.
constexpr float before_all_else = 1024.0F;

float angle_between(float heading, float other) {
    return std::abs(std::remainder(heading - other, heading_units_per_turn));
}

// Something that stands on the ground, in world units.
struct Upright {
    Vec3 feet;
    float height = 0;
    float radius = 0;
};

// 1.5C `004178b0`.
float distance_to(const Upright& thing, const Vec3& feet, float up) {
    const auto offset = thing.feet - feet;
    const float over_or_under = std::max({offset.y - up, -offset.y - thing.height, 0.0F});
    return std::max(std::hypot(offset.x, over_or_under, offset.z) - std::max(thing.radius - usual_radius, 0.0F), 0.0F);
}

} // namespace

Simulation::Interactable Simulation::interaction_target(float heading) const {
    if (!player_ || player_->dead()) {
        return {};
    }
    const auto& feet = player_->movement.feet();
    const float height = player_->movement.body().height;
    Interactable ahead;
    float lowest = std::numeric_limits<float>::infinity();
    const auto score_of = [&](const Upright& thing, float away) {
        return away + angle_between(heading, heading_towards(feet, thing.feet));
    };
    const auto sees = [&](const Vec3& others_feet, float others_height) {
        constexpr float top = 1.0F;
        return paths_.sees(feet, height, others_feet, others_height, top);
    };

    for (const auto& item : ground_items_.all()) {
        const Upright thing{item.ground_item.position, height_of_an_item};
        const float away = distance_to(thing, feet, reach_up);
        // shortcut: of several items at the feet the game takes the first of its own list; here it is the one with
        // the lowest score.
        const float score = score_of(thing, away) - (away < at_the_feet ? before_all_else : 0.0F);
        if (away <= reach && score < lowest && can_be_picked_up(item) && sees(thing.feet, thing.height)) {
            lowest = score;
            ahead = {.item = item.id};
        }
    }

    const auto is_broken = [&](std::uint32_t object) {
        return std::ranges::any_of(
            props_, [&](const ActiveProp& prop) { return prop.broken() && prop.prop().object == object; });
    };
    const auto faces_the_player = [&](const StandingProp& prop) {
        constexpr std::size_t segment_of_narrow_fronts = 46;
        const float front = segment_ == segment_of_narrow_fronts ? 96.0F : 256.0F;
        return angle_between(prop.heading, heading_towards(prop.position, feet)) <= front;
    };
    for (const auto& [object, prop] : standing_props_) {
        const auto has = [&](PropRecord::Flag flag) { return (prop.flags & flag) != 0; };
        const bool is_wide = has(PropRecord::Sized) && !has(PropRecord::Passable);
        const Upright thing{prop.position, prop.middle * 2.0F, is_wide ? prop.radius : 0.0F};
        const float away = distance_to(thing, feet, reach_up);
        if (!has(PropRecord::Usable) || away > reach) {
            continue;
        }
        const float score = score_of(thing, away);
        if (score < lowest && is_usable(object) && !(has(PropRecord::Breakable) && is_broken(object)) &&
            (!prop.used_from_the_front || faces_the_player(prop)) &&
            (prop.used_unseen || sees(prop.position, prop.seen_middle * 2.0F))) {
            lowest = score;
            ahead = {.prop = object};
        }
    }

    for (std::size_t i = 0; i < actors_.size(); ++i) {
        const auto& actor = actors_[i];
        const auto& life = actor.life;
        const auto* script = life.script();
        const bool listens = script != nullptr && script->listens() && actor.is_seen() && !life.dead() &&
                             !life.behaviour().provoked;
        if (!listens && !actor.can_be_searched()) {
            continue;
        }
        const Upright thing{actor.creature.position, life.body_height(), life.record_radius()};
        const float away = distance_to(thing, feet, 0.0F);
        const float score = score_of(thing, away);
        // Script 24 is heard so while flag 1 of segment 36 is set.
        const bool heard_unseen = script != nullptr && (script->hears_unseen() ||
                                                        (script->number() == 24 && flags_->get(36, 1) == 1));
        if (away <= (script != nullptr ? script->hears_within() : reach_of_a_corpse) && score < lowest &&
            (heard_unseen || sees(thing.feet, thing.height))) {
            lowest = score;
            ahead = {.creature = i};
        }
    }
    return ahead;
}

// By the rules of `ActingCreature::hit_score_from`.
std::optional<std::uint32_t> Simulation::breakable_within(float reach) const {
    const auto& movement = player_->movement;
    const auto& feet = movement.feet();
    const float within = reach + std::max(movement.body().radius, usual_radius);
    std::optional<std::uint32_t> met;
    float lowest = std::numeric_limits<float>::infinity();
    for (const auto& active : props_) {
        const auto object = active.prop().object;
        const auto* prop = active.can_break() && is_usable(object) ? standing_prop(id_of(object)) : nullptr;
        if (prop == nullptr) {
            continue;
        }
        const float away = distance_to({prop->position, prop->middle * 2.0F, prop->radius}, feet, reach_up);
        const float aside = angle_between(movement.heading(), heading_towards(feet, prop->position));
        const float score = 2.0F * aside + away;
        if (away <= within && aside < half_the_arc_of_an_attack && score < lowest &&
            paths_.sees(feet, movement.body().height, prop->position, prop->seen_middle * 2.0F, 1.0F)) {
            lowest = score;
            met = object;
        }
    }
    return met;
}

std::optional<Simulation::PropInScene> Simulation::prop_in_scene(std::uint32_t object) const {
    const auto id = id_of(object);
    const auto* prop = standing_prop(id);
    return prop != nullptr ? std::optional(PropInScene{id, prop->kind, prop->position}) : std::nullopt;
}

} // namespace odl::simulation
