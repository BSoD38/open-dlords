#include "engine/simulation/spinners.h"

#include "engine/level/props.h"
#include "engine/rules/dice.h"
#include "engine/simulation/simulation.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace odl::simulation {

namespace {

float seconds_of(std::uint32_t milliseconds) { return static_cast<float>(milliseconds) / 1000.0F; }

float seconds_below(std::uint32_t milliseconds, std::minstd_rand& random) {
    return seconds_of(static_cast<std::uint32_t>(rules::below(random, static_cast<int>(milliseconds))));
}

} // namespace

data::LevelState::Spinner new_spinner(const data::Spinner& row, float heading, std::minstd_rand& random) {
    return {.prop = row.prop.record(), .heading = heading, .seconds_left = seconds_below(row.extra_spin_time, random)};
}

bool spin(data::LevelState::Spinner& spinner, const data::Spinner& row, float seconds, std::minstd_rand& random) {
    constexpr float full_turn = 1024.0F;
    constexpr float quarter_turn = 256.0F;
    // In units of angle a second: what it slows down to before it stops, and how near that is near enough.
    constexpr float stopping_speed = 256.0F;
    constexpr float near_enough = 1.1F;
    const auto turn_at = [&](float wanted_speed) {
        spinner.speed += (wanted_speed - spinner.speed) * std::min(seconds, 1.0F);
        spinner.heading = std::fmod(spinner.heading + spinner.speed * seconds, full_turn);
    };
    if (spinner.seconds_left > seconds) {
        spinner.seconds_left -= seconds;
        if (!spinner.is_open) {
            turn_at(row.top_speed);
        }
        return false;
    }
    spinner.seconds_left = 0.0F;
    if (spinner.is_open) {
        spinner.is_open = false;
        spinner.seconds_left = seconds_of(row.spin_time) + seconds_below(row.extra_spin_time, random);
        return false;
    }
    turn_at(stopping_speed);
    spinner.is_stopping = spinner.is_stopping || spinner.speed <= stopping_speed * near_enough;
    // It stops within the turn of one update before a quarter turn, and is not put on the quarter turn.
    const float left_to_quarter = quarter_turn - std::fmod(std::trunc(spinner.heading), quarter_turn);
    if (!spinner.is_stopping || left_to_quarter > stopping_speed * seconds) {
        return false;
    }
    spinner.is_stopping = false;
    spinner.is_open = true;
    spinner.seconds_left = seconds_of(row.open_time);
    return true;
}

// 1.5C `0045f7d0`, Steam `0046ea70`.
void Simulation::turn_spinners(float seconds, double now) {
    // An effect goes this far, a quarter turn further round for each socket.
    constexpr float reach = 2048.0F;
    constexpr float radians_per_unit = 2.0F * std::numbers::pi_v<float> / 1024.0F;
    if (scene_rules_ == nullptr) {
        return;
    }
    for (const auto& row : scene_rules_->spinners) {
        const auto object = row.prop.record();
        const auto standing = standing_props_.find(object);
        const auto found =
            std::ranges::find_if(props_, [&](const ActiveProp& prop) { return prop.prop().object == object; });
        if (row.segment != segment_ || row.prop != id_of(object) || standing == standing_props_.end() ||
            found == props_.end()) {
            continue;
        }
        auto known = std::ranges::find(spinners_, object, &data::LevelState::Spinner::prop);
        if (known == spinners_.end()) {
            known = spinners_.insert(known, new_spinner(row, standing->second.heading, random_));
        }
        auto& spinner = *known;
        const bool is_set = row.flag == 0 || flags_->get(static_cast<std::int32_t>(segment_), row.flag) != 0;
        const bool has_opened = is_set && spin(spinner, row, seconds, random_);
        auto& prop = standing->second;
        // Nobody can use it while it is shut (1.5C `0045f490`).
        prop.usable = spinner.is_open;
        if (prop.heading != spinner.heading) {
            prop.heading = spinner.heading;
            const auto& angles = found->prop().angles;
            found->put(prop.position, formats::Vec3{angles.x, spinner.heading, angles.z});
            walked_props_.push_back(object);
        }
        if (found->on() != spinner.is_open) {
            found->turn(spinner.is_open, now);
        }
        if (!has_opened) {
            continue;
        }
        const auto pose = found->pose(now);
        for (std::size_t i = 0; i < row.sockets.size(); ++i) {
            const auto socket = row.sockets[i];
            const auto from = socket != 0 && socket < socket_names_.size()
                                  ? level::bone_world_position(*found->shown().drawable, pose, found->prop().transform,
                                                               socket_names_[socket])
                                  : std::nullopt;
            if (from) {
                const float towards = (spinner.heading + 256.0F * static_cast<float>(i + 1)) * radians_per_unit;
                launch_event_effect({.kind = row.effect,
                                     .sound = row.sound,
                                     .spell = row.spell,
                                     .level = level_,
                                     .from = *from,
                                     .direction = formats::Vec3{std::sin(towards), 0.0F, std::cos(towards)} * reach});
            }
        }
    }
}

} // namespace odl::simulation
