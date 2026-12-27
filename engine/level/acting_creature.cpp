#include "engine/level/acting_creature.h"

#include "engine/level/creature_animation.h"

#include <algorithm>

namespace odl::level {

namespace {

using formats::MonsterRecord;
using formats::Vec3;

constexpr float time_between_choices = 1.0F;
// A creature that strolls sets out again before it is quite there.
constexpr float almost_there = 1024.0F;
constexpr float time_to_stand = 0.25F;
// World units a second.
constexpr float climbing_speed = 2048.0F;

Medium medium_of(const MonsterRecord& kind) {
    if ((kind.flags & MonsterRecord::Amphibious) != 0) {
        return Medium::Both;
    }
    return (kind.flags & MonsterRecord::Swims) != 0 ? Medium::Water : Medium::Land;
}

} // namespace

ActingCreature::ActingCreature(const Creature& creature, const MonsterRecord& kind, float radius,
                               std::optional<CharacterScript> script)
    : script_(std::move(script)), can_run_((kind.flags & MonsterRecord::NeverRuns) == 0) {
    walk_.position = creature.position;
    height_ = creature.position.y;
    walk_.heading = creature.heading;
    walk_.speed = static_cast<float>(kind.speed);
    walk_.radius = radius;
    walk_.body = body_of(kind);
    walk_.number = creature.number;
    walk_.turn_rate = turn_rate_of(creature.body);
    walk_.medium = medium_of(kind);
}

std::optional<Vec3> ActingCreature::destination(const Paths& paths, std::int32_t level) const {
    const auto& destination = script_ ? script_->orders().destination : std::nullopt;
    if (!destination || destination->level != level) {
        return std::nullopt;
    }
    if (!destination->waypoint) {
        return destination->position;
    }
    const auto waypoint = paths.with_id(*destination->waypoint);
    return waypoint ? std::optional(paths.position(*waypoint)) : std::nullopt;
}

void ActingCreature::choose_way(const Paths& paths, const std::optional<Vec3>& destination, std::minstd_rand& random) {
    if (destination) {
        if (!walk_.on_its_way() && walk_.distance_to(*destination) > Walk::arrival) {
            walk_.go_to(*destination, paths);
        }
        return;
    }
    const bool strolls =
        !script_ || (script_->orders().mode == CharacterScript::goes_about && !script_->orders().destination);
    if (!strolls || walk_.left_to_go() >= almost_there) {
        return;
    }
    const auto from = paths.nearest(walk_.eyes(), walk_.medium);
    if (const auto to = from ? paths.stroll(*from, walk_.medium, random) : std::nullopt) {
        walk_.go_to(paths.position(*to), paths);
    }
}

void ActingCreature::update(float seconds, const Paths& paths, std::int32_t level, std::minstd_rand& random) {
    if (script_) {
        const auto sent_to = destination(paths, level);
        const bool sent_away = script_->orders().destination && !sent_to;
        script_->update(
            seconds,
            [&](float range) {
                return !sent_away && (sent_to ? walk_.distance_to(*sent_to) : walk_.left_to_go()) <= range;
            },
            random);
        walk_.runs = can_run_ && script_->orders().runs;
        if (!gait_) {
            action_ = script_->take_action();
        }
    }
    if (walk_.speed > 0.0F) {
        const auto sent_to = destination(paths, level);
        until_choice_ -= seconds;
        if (sent_to != sent_to_) {
            sent_to_ = sent_to;
            walk_.stay();
            until_choice_ = 0.0F;
        }
        if (until_choice_ <= 0.0F) {
            until_choice_ = time_between_choices;
            choose_way(paths, sent_to, random);
        }
    }
    const bool on_its_way = walk_.on_its_way();
    if (on_its_way) {
        const bool patient = walk_.update(seconds, paths);
        const float climbed = climbing_speed * seconds;
        height_ += std::clamp(walk_.position.y - height_, -climbed, climbed);
        if (!walk_.on_its_way()) {
            until_choice_ = patient ? 0.0F : time_between_choices;
        }
    }
    if (on_its_way && !walk_.held()) {
        const auto gait = walk_.runs ? creature_action::run : creature_action::walk;
        if (gait_ != gait) {
            gait_ = gait;
            action_ = gait;
        }
        until_standing_ = time_to_stand;
        return;
    }
    if (gait_) {
        until_standing_ -= seconds;
        if (until_standing_ <= 0.0F) {
            gait_.reset();
            action_ = creature_action::stand;
        }
    }
    if (!on_its_way && script_ && script_->orders().facing) {
        walk_.turn_to(*script_->orders().facing, seconds);
    }
}

} // namespace odl::level
