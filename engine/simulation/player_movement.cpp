#include "engine/simulation/player_movement.h"

#include "engine/level/creatures.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace odl::simulation {

namespace {

using formats::Vec3;

constexpr float max_time_step = 1.0F / 60.0F;

// World units a second (1.5C `00490ad0`).
constexpr float forward_speed = 2688.0F;
constexpr float running = 1.75F;
constexpr float back_speed = 960.0F;
constexpr float sideways_speed = 1500.0F;
constexpr float sideways_on_the_move = 0.5F;
// Each of the two speeds of a diagonal, as a share of the forward speed (Steam `00405b90`, `00405f00`).
constexpr float share_on_a_diagonal = 0.7071F * 0.9F;
// How far the body turns towards the direction of movement, in units of angle (1.5C `00404050`, Steam `00405f00`).
constexpr float body_turn_going_forward = 48.0F;
constexpr float body_turn_going_back = 64.0F;
constexpr float body_turn_on_a_diagonal = 128.0F;
// The body turn rate, in units of angle per second. On a diagonal, the rate is `body_turn_ease_on_a_diagonal` times
// the remaining angle, if that is faster (1.5C `00404830`, Steam `00406ba0`).
constexpr float body_turn_rate = 256.0F;
constexpr float body_turn_ease_on_a_diagonal = 8.0F;
// The swimming animation climbs, so the body leans forward by this much more than the pitch (1.5C `00490760`, Steam
// `004af370`). The tilt changes at `body_turn_rate`.
constexpr float tilt_at_level_pitch = 64.0F;
constexpr float max_tilt = 256.0F;
// The minimum speed when it starts to move: 16 units per frame at 30 frames per second.
constexpr float min_speed = 480.0F;
constexpr float next_to_nothing = 1.0F;
// With no movement key held, it still counts as walking while faster than this, or twice this after a run.
constexpr float stands_below = 150.0F;
// How fast a speed approaches the wanted speed: the share of the difference per second.
constexpr float ease_on_the_ground = 5.0F;
constexpr float ease_in_the_air = 6.0F;
constexpr float ease_of_a_descent = 2.0F;
constexpr float ease_of_a_roll = 10.0F;
constexpr float in_water = 0.66F;
constexpr float push_in_water = 0.5F;

// Even at low speed, it stays on a floor that drops by up to this much.
constexpr float keeps_to_the_floor = 32.0F;

// Jumps: the upward speeds, in world units per second, and the shares of `drop_in_a_jump` that pull a jump down.
constexpr float rise_of_a_jump = 2560.0F;
constexpr float rise_of_a_running_jump = 3200.0F;
constexpr float speed_of_a_running_jump = 1.35F;
constexpr float drag_of_a_jump = 0.8F;
constexpr float drag_of_a_running_jump = 0.65F;
constexpr float drop_in_a_jump = 4096.0F;
constexpr float jumps_from = 256.0F;

// The levels of Athletics that the moves take (1.5C `004043b0`, `00404830`).
constexpr int athletics_of_a_hop = 1;
constexpr int athletics_of_a_forward_roll = 2;
constexpr int athletics_of_a_side_roll = 3;
constexpr int athletics_of_a_backflip = 4;

constexpr float rise_of_a_hop = 512.0F;
constexpr float drag_of_a_hop = 0.4F;
constexpr float speed_of_a_hop = 6.0F * sideways_speed;
constexpr float ease_of_a_rising_hop = 3.5F;
constexpr float ease_of_a_descending_hop = 10.0F;
constexpr float rise_of_a_backflip = 5120.0F;
constexpr float drag_of_a_backflip = 1.0F;
constexpr float speed_of_a_backflip = 4.0F * back_speed;

constexpr float seconds_of_a_roll = 1.0F;
constexpr float speed_of_a_side_roll = 1.5F * sideways_speed;
// For so long after a roll the speeds still ease as in the roll.
constexpr float seconds_after_a_roll = 0.2F;

// It slides on ground that is steeper than 45 degrees.
constexpr float steepest = 0.7071F;
constexpr float slide_speed = 8192.0F;
constexpr float max_slide_seconds = 0.5F;

// It swims when the water surface is higher than this share of its height.
constexpr float swims_from = 0.8F;
constexpr float drift = 500.0F;
// Only a player that looks far down swims down faster than this (1.5C `005419f0`, Steam `00575b10`).
constexpr float rise_at_the_surface = 3.0F * drift;
constexpr float jump_in_water = 3072.0F;
constexpr float ease_of_a_jump_in_water = 2.0F;
// A player that already swims keeps swimming until the water is this much lower. This stops rounding from switching it
// between standing and swimming.
constexpr float slack_of_a_swimmer = 128.0F;
constexpr float over_lava = 16.0F;

// After a step up, it is drawn at most this far below its feet, and this is how fast it catches up.
constexpr float max_behind = 192.0F;
constexpr float min_catch_up_distance = 1556.0F;
constexpr float catching_up = 1.5F;

constexpr float recognised_as_a_fall = 512.0F;
constexpr float out_of_the_world = 65536.0F;

float eased(float value, float target, float ease, float seconds) {
    return target + (value - target) * std::exp(-ease * seconds);
}

// The speed factor for moving backwards and for moving only sideways (1.5C `00403f30`, `00404200`).
float nimbleness(const Agility& agility) {
    const int tenths = 1 + agility.athletics + (agility.is_an_acrobat ? 1 : 0);
    return std::min(1.0F + 0.1F * static_cast<float>(tenths), 1.5F);
}

} // namespace

PlayerMovement::PlayerMovement(const Vec3& feet, float heading, const Body& body)
    : feet_(feet), body_(body), heading_(heading), highest_(feet.y), last_footing_(feet) {}

Vec3 PlayerMovement::velocity() const {
    const float angle = heading_ * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const float x = std::sin(angle);
    const float z = std::cos(angle);
    return {x * forward_speed_ + z * sideways_speed_, 0.0F, z * forward_speed_ - x * sideways_speed_};
}

void PlayerMovement::ease_speeds(float seconds, const Steering& steering) {
    if (steering.charges_to && !jump_ && !in_the_air()) {
        constexpr float speed_of_a_charge = 24576.0F;
        const auto& to = *steering.charges_to;
        heading_ = heading_towards(feet_, to);
        forward_speed_ = std::min(std::hypot(to.x - feet_.x, to.z - feet_.z) / seconds, speed_of_a_charge);
        sideways_speed_ = 0.0F;
        charges_ = true;
        rolling_.reset();
        return;
    }
    if (std::exchange(charges_, false)) {
        forward_speed_ = 0.0F;
    }
    float forward = 0.0F;
    float sideways = 0.0F;
    float ease = ease_on_the_ground;
    if (jump_ || in_the_air()) {
        const bool rises = jump_ && drop_between(jump_->drag, in_the_air_for_, in_the_air_for_ + seconds) <
                                        jump_->rise * seconds;
        ease = !jump_ ? ease_of_a_descent : rises ? jump_->ease_rising : jump_->ease_descending;
        forward = rises ? jump_->forward : 0.0F;
        sideways = rises ? jump_->sideways : 0.0F;
    } else if (rolls()) {
        ease = ease_of_a_roll;
        forward = rolling_->forward * (steering.forward && can_run(steering) ? running : 1.0F) * steering.pace;
        sideways = rolling_->sideways * steering.pace;
    } else {
        const float nimble = nimbleness(steering.agility);
        ease = rolling_ ? ease_of_a_roll : ease_on_the_ground;
        const bool on_the_move = steering.forward != steering.back;
        if (on_the_move) {
            forward = steering.back ? -back_speed * nimble : forward_speed * (can_run(steering) ? running : 1.0F);
        }
        if (steering.left != steering.right) {
            const bool diagonal = steering.runs_diagonally && on_the_move && !steering.back;
            if (diagonal) {
                forward *= share_on_a_diagonal;
            }
            const float speed = diagonal ? forward : sideways_speed * (on_the_move ? sideways_on_the_move : nimble);
            sideways = steering.right ? speed : -speed;
        }
        forward *= steering.pace;
        sideways *= steering.pace;
    }
    const auto ease_one = [&](float& speed, float target) {
        speed = eased(speed, target, ease, seconds);
        const float min = std::min(min_speed, std::abs(target));
        if (speed * target >= 0.0F && std::abs(speed) < min) {
            speed = std::copysign(min, target);
        } else if (std::abs(speed) < next_to_nothing) {
            speed = 0.0F;
        }
    };
    ease_one(forward_speed_, forward);
    ease_one(sideways_speed_, sideways);
}

void PlayerMovement::turn_the_body(float seconds, const Steering& steering) {
    const bool diagonal = steering.runs_diagonally && !steering.back;
    float wanted = 0.0F;
    if (!jump_ && !rolls() && !in_the_air() && steering.left != steering.right && steering.forward != steering.back) {
        const float forwards = diagonal ? body_turn_on_a_diagonal : body_turn_going_forward;
        const float to_its_side = steering.back ? -body_turn_going_back : forwards;
        wanted = steering.right ? to_its_side : -to_its_side;
    }
    const float left = wanted - body_turn_;
    const float ease = diagonal ? body_turn_ease_on_a_diagonal * std::abs(left) : 0.0F;
    const float max_step = std::max(body_turn_rate, ease) * seconds;
    body_turn_ += std::clamp(left, -max_step, max_step);
}

void PlayerMovement::tilt_the_body(float seconds, const Steering& steering) {
    float wanted = 0.0F;
    if (submerged_ && steering.forward) {
        wanted = std::clamp(pitch_ + tilt_at_level_pitch, 0.0F, max_tilt);
    } else if (submerged_ && steering.tilts_under_water) {
        wanted = pitch_;
    }
    const float max_step = body_turn_rate * seconds;
    tilt_ += std::clamp(wanted - tilt_, -max_step, max_step);
}

Vec3 PlayerMovement::across(const Vec3& by, float max_step_height, const Paths& paths) const {
    const auto to = slide(paths, body_, feet_, by, max_step_height);
    return out_of_the_way(paths, level::player_number, body_, feet_, to, max_step_height).value_or(feet_);
}

void PlayerMovement::leave_the_ground() {
    grounded_ = false;
    in_the_air_for_ = 0.0F;
    highest_ = feet_.y;
    sliding_ = 0.0F;
}

void PlayerMovement::land(const Floor& floor) {
    if (!grounded_) {
        landed_after_ = std::max(highest_ - floor.height, 0.0F);
    }
    feet_.y = floor.height;
    floor_normal_ = floor.normal;
    grounded_ = true;
    jump_.reset();
}

void PlayerMovement::keep_speed_towards(float forward, float sideways) {
    forward_speed_ = forward_speed_ * forward > 0.0F ? forward_speed_ : 0.0F;
    sideways_speed_ = sideways_speed_ * sideways > 0.0F ? sideways_speed_ : 0.0F;
}

void PlayerMovement::take_off(const Steering& steering, const Paths& paths) {
    if (jump_ || rolls() || (!grounded_ && !floor_near(paths, feet_, 0.0F, jumps_from))) {
        return;
    }
    // A standing jump also goes forward.
    Jump jump{.rise = rise_of_a_jump,
              .drag = drop_in_a_jump * drag_of_a_jump,
              .forward = forward_speed,
              .ease_rising = ease_in_the_air,
              .ease_descending = ease_of_a_descent};
    int asks_for = 0;
    if (steering.forward) {
        if (can_run(steering)) {
            jump.rise = rise_of_a_running_jump;
            jump.drag = drop_in_a_jump * drag_of_a_running_jump;
            jump.forward = forward_speed * running * speed_of_a_running_jump;
        }
    } else if (steering.left != steering.right) {
        asks_for = athletics_of_a_hop;
        jump = {.rise = rise_of_a_hop,
                .drag = drop_in_a_jump * drag_of_a_hop,
                .sideways = steering.right ? speed_of_a_hop : -speed_of_a_hop,
                .ease_rising = ease_of_a_rising_hop,
                .ease_descending = ease_of_a_descending_hop,
                .motion = steering.right ? Motion::HopsRight : Motion::HopsLeft};
    } else if (steering.back) {
        asks_for = athletics_of_a_backflip;
        jump.rise = rise_of_a_backflip;
        jump.drag = drop_in_a_jump * drag_of_a_backflip;
        jump.forward = -speed_of_a_backflip;
        jump.motion = Motion::Backflips;
    }
    if (steering.agility.athletics < asks_for) {
        return;
    }
    leave_the_ground();
    jump_ = jump;
    keep_speed_towards(jump.forward, jump.sideways);
}

void PlayerMovement::start_roll(Roll way, const Agility& agility) {
    const int asks_for = way == Roll::Forward ? athletics_of_a_forward_roll : athletics_of_a_side_roll;
    if (!grounded_ || rolls() || agility.athletics < asks_for) {
        return;
    }
    Rolling roll{.left = seconds_of_a_roll};
    switch (way) {
    case Roll::Forward: roll.forward = forward_speed; break;
    case Roll::Left:
        roll.motion = Motion::RollsLeft;
        roll.sideways = -speed_of_a_side_roll;
        break;
    case Roll::Right:
        roll.motion = Motion::RollsRight;
        roll.sideways = speed_of_a_side_roll;
        break;
    }
    rolling_ = roll;
    keep_speed_towards(roll.forward, roll.sideways);
}

void PlayerMovement::walk(float seconds, const Paths& paths) {
    auto by = velocity() * seconds + push_.step(seconds);
    const auto& up = floor_normal_;
    // By how much the ground rises on the way.
    const float rise = -(by.x * up.x + by.z * up.z) / up.y;
    const float length = std::hypot(by.x, by.z);
    if (length > 0.0F && (rise > 0.0F || paths.level() != nullptr)) {
        by = by * (length / std::hypot(length, rise));
    }
    if (up.y <= steepest) {
        sliding_ = std::min(sliding_ + seconds, max_slide_seconds);
        const float slid = slide_speed * 2.0F * sliding_ * steepest * seconds;
        const float slope = std::hypot(up.x, up.z);
        by = by + Vec3{up.x, 0.0F, up.z} * (slid / slope);
    } else {
        sliding_ = 0.0F;
    }
    const auto from = feet_;
    feet_ = across(by, Walk::max_step_height, paths);
    const float below = std::max(std::hypot(feet_.x - from.x, feet_.z - from.z) / std::max(up.y, steepest / 2.0F),
                                 keeps_to_the_floor);
    const auto floor = floor_near(paths, feet_, Walk::max_step_height, below);
    if (!floor) {
        leave_the_ground();
        return;
    }
    if (const float step = floor->height - feet_.y; headroom(paths, body_, feet_, step) < step - next_to_nothing) {
        feet_ = from;
        return;
    }
    land(*floor);
    last_footing_ = feet_;
}

void PlayerMovement::fly(float seconds, const Paths& paths) {
    const float from = in_the_air_for_;
    in_the_air_for_ += seconds;
    feet_ = across(velocity() * seconds + push_.step(seconds), max_step_height_in_the_air, paths);
    const float climb = jump_ ? jump_->rise * seconds - drop_between(jump_->drag, from, in_the_air_for_)
                              : -drop_between(drop_in_a_fall, from, in_the_air_for_);
    const auto moved = climbed(paths, body_, feet_, climb, max_step_height_in_the_air);
    if (moved.floor) {
        land(*moved.floor);
        return;
    }
    feet_ = moved.feet;
    highest_ = std::max(highest_, feet_.y);
    if (moved.hits_its_head) {
        jump_.reset();
        in_the_air_for_ = 0.0F;
    }
    if (highest_ - feet_.y > recognised_as_a_fall) {
        rolling_.reset();
    }
    if (highest_ - feet_.y > out_of_the_world) {
        feet_ = last_footing_;
        land({feet_.y});
        landed_after_.reset();
    }
}

void PlayerMovement::swim(float seconds, float depth, const Paths& paths) {
    const float float_at = feet_.y + depth - body_.height * swims_from;
    // shortcut: a jump takes it out of the water onto a bank as high as the jump goes; have it pull itself up once it
    // can climb ledges.
    const float reaches = buoyed_up_ > 0.0F ? jump_in_water / ease_of_a_jump_in_water : Walk::max_step_height;
    feet_ = across(velocity() * (in_water * seconds) + push_.step(seconds) * push_in_water, reaches, paths);
    float climb = -pitch_ * forward_speed_ / 256.0F * seconds;
    if (!submerged_) {
        climb = std::min(climb + rise_at_the_surface * seconds, std::max(float_at - feet_.y, -drift * seconds));
    } else if (std::hypot(forward_speed_, sideways_speed_) < stands_below) {
        climb -= drift * seconds;
    }
    climb += buoyed_up_ * seconds;
    buoyed_up_ = eased(buoyed_up_, 0.0F, ease_of_a_jump_in_water, seconds);
    if (buoyed_up_ < drift) {
        buoyed_up_ = 0.0F;
    }
    if (climb > 0.0F) {
        feet_.y += headroom(paths, body_, feet_, climb);
    } else if (const auto floor = floor_near(paths, feet_, 0.0F, -climb)) {
        feet_.y = floor->height;
    } else {
        feet_.y += climb;
    }
    highest_ = feet_.y;
    last_footing_ = feet_;
}

PlayerMovement::Motion PlayerMovement::motion_now(const Steering& steering) const {
    if (swims_) {
        const bool goes = steering.forward != steering.back || steering.left != steering.right;
        return goes ? Motion::Swims : Motion::Stands;
    }
    if (jump_) {
        return jump_->motion;
    }
    if (!grounded_) {
        return highest_ - feet_.y > recognised_as_a_fall ? Motion::Falls : motion_;
    }
    if (rolls()) {
        return rolling_->motion;
    }
    if (steering.forward != steering.back) {
        return steering.back ? Motion::StepsBack : can_run(steering) ? Motion::Runs : Motion::Walks;
    }
    if (steering.left != steering.right) {
        return steering.right ? Motion::StepsRight : Motion::StepsLeft;
    }
    const bool walked = motion_ == Motion::Walks || motion_ == Motion::Runs || motion_ == Motion::StepsBack ||
                        motion_ == Motion::StepsLeft || motion_ == Motion::StepsRight;
    const float coasts_from = motion_ == Motion::Runs ? 2.0F * stands_below : stands_below;
    return walked && std::hypot(forward_speed_, sideways_speed_) > coasts_from ? motion_ : Motion::Stands;
}

void PlayerMovement::step(float seconds, const Steering& steering, const Paths& paths) {
    ease_speeds(seconds, steering);
    const float depth = depth_in(Liquid::Water, paths, body_, feet_);
    in_water_ = depth > 0.0F;
    const bool swam = swims_;
    swims_ = depth >= body_.height * swims_from - (swam ? slack_of_a_swimmer : 0.0F);
    submerged_ = depth >= body_.height;
    if (swims_) {
        if (!swam) {
            jump_.reset();
            rolling_.reset();
            buoyed_up_ = 0.0F;
        }
        grounded_ = false;
        swim(seconds, depth, paths);
    } else {
        if (swam) {
            leave_the_ground();
        }
        const auto from = feet_;
        grounded_ ? walk(seconds, paths) : fly(seconds, paths);
        // A roll ends at what stops it.
        if (rolls() && std::hypot(feet_.x - from.x, feet_.z - from.z) < stands_below * seconds) {
            rolling_->left = 0.0F;
        }
    }
    if (rolling_ && (rolling_->left -= seconds) <= -seconds_after_a_roll) {
        rolling_.reset();
    }
    if (const float lava = depth_in(Liquid::Lava, paths, body_, feet_); lava > 0.0F) {
        land({feet_.y + lava + over_lava});
    }
}

void PlayerMovement::update(float seconds, const Steering& steering, const Paths& paths) {
    landed_after_.reset();
    pitch_ = std::clamp(pitch_ + steering.pitch, min_pitch, max_pitch);
    if (can_turn()) {
        heading_ = std::fmod(heading_ + steering.turn + 2.0F * heading_units_per_turn, heading_units_per_turn);
    }
    if (steering.rolls) {
        start_roll(*steering.rolls, steering.agility);
    }
    if (steering.jumps) {
        if (swims_) {
            buoyed_up_ = jump_in_water;
        } else {
            take_off(steering, paths);
        }
    }
    for (float left = seconds; left > 0.0F;) {
        const float taken = std::min(left, max_time_step);
        left -= taken;
        const float height = feet_.y;
        step(taken, steering, paths);
        turn_the_body(taken, steering);
        tilt_the_body(taken, steering);
        if (grounded_) {
            behind_ = std::clamp(behind_ + feet_.y - height, 0.0F, max_behind);
        }
        behind_ = std::max(behind_ - std::max(behind_, min_catch_up_distance) * catching_up * taken, 0.0F);
    }
    motion_ = motion_now(steering);
}

} // namespace odl::simulation
