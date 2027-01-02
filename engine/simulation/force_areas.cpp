#include "engine/simulation/simulation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace odl::simulation {

namespace {

using data::ForceArea;
using formats::Vec3;
using Kind = ForceArea::Kind;

bool contains(const ForceArea& area, const Vec3& feet) {
    return feet.x >= area.min.x && feet.x <= area.max.x && feet.y >= area.min.y && feet.y <= area.max.y &&
           feet.z >= area.min.z && feet.z <= area.max.z;
}

float distance_over_ground(const Vec3& from, const Vec3& to) { return std::hypot(to.x - from.x, to.z - from.z); }

Vec3 middle_of(const PlayerMovement& movement) {
    return movement.feet() + Vec3{0.0F, movement.body().height / 2.0F, 0.0F};
}

// The speed of a whirl or of a push, `distance` from its middle: none at its radius.
float speed_at(float distance, const ForceArea& area) {
    constexpr float min_speed = 4.0F;
    const float nearness = (area.radius - distance) / area.radius;
    return std::max((nearness + 1.0F) * nearness * area.speed, min_speed);
}

// 1.5C `00456ca0`, Steam `0046aea0`: it goes by the middle of the body.
void carry_towards(PlayerMovement& movement, const Vec3& to, float speed, float seconds, bool turns,
                   const Paths& paths) {
    // shortcut: it turns at its full speed at once, where the game takes a second to get there (1.5C `00493560`);
    // build that once the difference shows.
    constexpr float turn_speed = 1536.0F;
    const auto from = middle_of(movement);
    const auto way = to - from;
    const float distance = length(way);
    if (distance <= 0.0F) {
        return;
    }
    movement.carry(way * (std::min(speed * seconds, distance) / distance), paths);
    if (turns && distance_over_ground(from, to) > 0.0F) {
        const float turn = std::remainder(heading_towards(from, to) - movement.heading(), heading_units_per_turn);
        const float step = turn_speed * seconds;
        movement.face(std::fmod(movement.heading() + std::clamp(turn, -step, step) + heading_units_per_turn,
                                heading_units_per_turn));
    }
}

} // namespace

// 1.5C `0045d520`, Steam `0046c640`. A fall with Levitation: 1.5C `005419f0`, Steam `00575b10`.
void Simulation::apply_forces_to_player(float seconds) {
    // Within this of its waypoint a throw ends, and beyond `max_throw` of it too.
    constexpr float throw_end = 1024.0F;
    constexpr float max_throw = 8192.0F;
    constexpr float push_after_throw = 2560.0F;
    constexpr float rooted_after_throw = 1.0F;
    // A whirl keeps the player this far from its middle, and drives it out at this speed there, less further out.
    constexpr float whirl_core = 512.0F;
    constexpr float whirl_push = 4096.0F;
    constexpr float min_whirl_push = 128.0F;
    constexpr float turn_share_in_whirl = 1.5F;

    auto& movement = player_->movement;
    PlayerMovement::Forces forces;
    forces.levitates =
        player_->character != nullptr && player_->character->status_effects.has(data::Status::Levitates);
    const float pulled_for = std::exchange(pull_seconds_, 0.0F);
    if (scene_rules_ == nullptr || player_->dead()) {
        movement.set_forces(forces);
        return;
    }
    const auto& areas = scene_rules_->force_areas;
    const auto is_here = [&](const ForceArea& area) { return area.segment == segment_ && area.level == level_; };
    for (std::size_t row = 0; row < areas.size(); ++row) {
        const auto& area = areas[row];
        const auto feet = movement.feet();
        if (!is_here(area) || !contains(area, feet)) {
            continue;
        }
        switch (area.kind) {
        case Kind::Carry:
            if (const auto waypoint = paths_.with_id(area.waypoint); waypoint && !thrown_by_) {
                carry_towards(movement, paths_.position(*waypoint), area.speed, seconds, true, paths_);
                forces.is_carried = true;
            }
            break;
        case Kind::Throw:
            if (!thrown_by_) {
                thrown_by_ = static_cast<std::uint32_t>(row);
                start_sound(area.sound, feet);
            }
            break;
        case Kind::Downdraft:
            // The time in the air runs 3 times as fast in the Collector's Edition and 5 times as fast in Steam.
            if (!thrown_by_) {
                movement.hasten_fall((movement.is_steam_version() ? 4.0F : 2.0F) * seconds);
            }
            break;
        case Kind::Whirl: {
            const auto middle = (area.min + area.max) * 0.5F;
            const float distance = distance_over_ground(middle, feet);
            if (distance >= area.radius) {
                break;
            }
            forces.is_in_whirl = true;
            const float turned = speed_at(distance, area) * seconds;
            const float kept_at = std::max(distance, whirl_core);
            const float nearness = (area.radius - kept_at) / area.radius;
            const auto outwards = direction_of(heading_towards(middle, feet) + turned);
            movement.carry({middle.x + outwards.x * kept_at - feet.x, 0.0F, middle.z + outwards.z * kept_at - feet.z},
                           paths_);
            movement.set_push(outwards * (nearness * whirl_push + min_whirl_push));
            movement.face(std::fmod(movement.heading() + nearness * turned * turn_share_in_whirl,
                                    heading_units_per_turn));
            break;
        }
        case Kind::Pull:
            pull_seconds_ = pulled_for + seconds;
            forces.is_pulled_under = true;
            carry_towards(movement, {area.point.x, feet.y + area.point.y, area.point.z},
                          pull_seconds_ * 0.5F * area.speed, seconds, false, paths_);
            break;
        case Kind::Repel: {
            const float distance = distance_over_ground(area.point, feet);
            if (distance > 0.0F && distance < area.radius) {
                const float share = speed_at(distance, area) * seconds / distance;
                movement.carry({(feet.x - area.point.x) * share, 0.0F, (feet.z - area.point.z) * share}, paths_);
            }
            break;
        }
        }
    }
    // A saved game can name any row.
    const auto row = std::exchange(thrown_by_, std::nullopt);
    const auto* thrower = row && *row < areas.size() ? &areas[*row] : nullptr;
    const auto waypoint = thrower != nullptr && thrower->kind == Kind::Throw && is_here(*thrower)
                              ? paths_.with_id(thrower->waypoint)
                              : std::nullopt;
    if (waypoint) {
        const auto& to = paths_.position(*waypoint);
        carry_towards(movement, to, thrower->speed, seconds, true, paths_);
        forces.is_carried = true;
        if (const float left = distance_over_ground(movement.feet(), to); left >= throw_end && left <= max_throw) {
            thrown_by_ = row;
        } else {
            player_->root(rooted_after_throw);
            const auto way = to - middle_of(movement);
            movement.set_push(way * (push_after_throw / std::max(length(way), 1.0F)));
        }
    }
    movement.set_forces(forces);
}

} // namespace odl::simulation
