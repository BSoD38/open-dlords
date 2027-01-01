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

// Each of the two speeds of a diagonal, as a share of the forward speed (Steam `00405b90`, `00405f00`).
constexpr float share_on_a_diagonal = 0.7071F * 0.9F;
constexpr float body_turn_on_a_diagonal = 128.0F;
// The body turn rate, in units of angle per second. On a diagonal, the rate is `body_turn_ease_on_a_diagonal` times
// the remaining angle, if that is faster (1.5C `00404830`, Steam `00406ba0`).
constexpr float body_turn_rate = 256.0F;
constexpr float body_turn_ease_on_a_diagonal = 8.0F;
// The swimming animation climbs, so the body leans forward by this much more than the pitch (1.5C `00490760`, Steam
// `004af370`). The tilt changes at `body_turn_rate`.
constexpr float tilt_at_level_pitch = 64.0F;
// The minimum speed when it starts to move: 16 units per frame at 30 frames per second.
constexpr float min_speed = 480.0F;
constexpr float next_to_nothing = 1.0F;
// With no movement key held, it still counts as walking while faster than this, or twice this after a run.
constexpr float stands_below = 150.0F;
// How fast a speed approaches the wanted speed: the share of the difference per second.
constexpr float ease_in_the_air = 6.0F;
constexpr float ease_of_a_descent = 2.0F;
constexpr float push_in_water = 0.5F;

// Even at low speed, it stays on a floor that drops by up to this much.
constexpr float keeps_to_the_floor = 32.0F;

// Jumps: the upward speeds, in world units per second, and the shares of `drop_in_a_jump` that pull a jump down.
constexpr float rise_of_a_jump = 2560.0F;
constexpr float rise_of_a_running_jump = 3200.0F;
constexpr float speed_of_a_running_jump = 1.35F;
constexpr float drag_of_a_running_jump = 0.65F;
constexpr float drop_in_a_jump = 4096.0F;

constexpr int athletics_of_a_hop = 1;
constexpr float rise_of_a_hop = 512.0F;
constexpr float drag_of_a_hop = 0.4F;
constexpr float speed_of_a_hop = 9000.0F;
constexpr float ease_of_a_rise_to_the_side = 3.5F;
constexpr float ease_of_a_descending_hop = 10.0F;
constexpr float rise_of_a_backflip = 5120.0F;
// The speed of a jump to the side in the Steam release, as a share of the forward speed.
constexpr float share_of_a_jump_aside = 0.9F;

constexpr float seconds_of_a_roll = 1.0F;
// For so long after a roll the speeds still ease as in the roll.
constexpr float seconds_after_a_roll = 0.2F;

// Ledges (1.5C `0048ffa0`). In the first pose of the climb the hands are this high over the feet. A jump goes on while
// they are higher over the ledge than `hands_over_a_ledge`, unless the player is as close to the ground.
constexpr float reach_of_the_hands = 1490.0F;
constexpr float rise_to_a_ledge = 3200.0F;
// The seconds of the climb between which the feet go up, and then onto the ledge.
constexpr float climbs_up_from = 0.5333F;
constexpr float climbs_onto_from = 1.2F;
constexpr float seconds_of_a_climb = 1.8667F;

// Ladders (1.5C `00439500`, `0048fb00`, Steam `00445e70`, `004aeeb0`).
constexpr float speed_on_a_ladder = 2560.0F;
constexpr float over_or_under_a_ladder = 512.0F;
constexpr float ease_of_turning_to_a_ladder = 8.0F;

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
// A jump or a drop from less than this over a liquid is no fall into it.
constexpr float falls_into_a_liquid_from = 512.0F;

// After a step up, it is drawn at most this far below its feet, and this is how fast it catches up.
constexpr float max_behind = 192.0F;
constexpr float min_catch_up_distance = 1556.0F;
constexpr float catching_up = 1.5F;

// A fall ends a roll once it is this deep, and looks like a fall from the second depth on.
constexpr float ends_a_roll = 512.0F;
constexpr float looks_like_a_fall = 1536.0F;
constexpr float out_of_the_world = 65536.0F;

// Whether something was in the way of a body that was to go `by` over the ground and got from `from` to `to`.
bool stopped_short(const Vec3& from, const Vec3& by, const Vec3& to) {
    return std::hypot(from.x + by.x - to.x, from.z + by.z - to.z) > next_to_nothing;
}

float eased(float value, float target, float ease, float seconds) {
    return target + (value - target) * std::exp(-ease * seconds);
}

// From 0 at `from` to 1 at `to`, setting off and arriving gently.
float share_between(float from, float to, float now) {
    const float share = std::clamp((now - from) / (to - from), 0.0F, 1.0F);
    return share * share * (3.0F - 2.0F * share);
}

// The speed factor for moving backwards and for moving only sideways (1.5C `00403f30`, `00404200`, Steam `00405d50`,
// `00405f00`).
float nimbleness(const Agility& agility) {
    const int tenths = 1 + agility.athletics + (agility.is_an_acrobat ? 1 : 0);
    return std::min(1.0F + 0.1F * static_cast<float>(tenths), 1.5F);
}

} // namespace

// The numbers that the two releases do not share, in world units, seconds and units of angle.
struct PlayerMovement::Numbers {
    // The speeds. Athletics and The Acrobat add a share to the forward speed, `max_forward_share` in all.
    float forward;
    float running;
    float forward_share_of_athletics;
    float forward_share_of_an_acrobat;
    float max_forward_share;
    float back;
    // The factor of the speed back while it also goes to the side.
    float back_and_aside;
    float sideways;
    float sideways_going_forward;
    float sideways_going_back;
    // Forward and sideways together go at 45 degrees, whatever `Steering::runs_diagonally` says.
    bool goes_diagonally;
    // How far the body turns to the side that it goes to.
    float body_turn_going_forward;
    float body_turn_going_back;
    float body_turn_going_aside;
    // How fast a speed approaches that of a key that is held, 0 once none is, and that of a roll.
    float ease_of_a_key;
    float ease_without_a_key;
    float ease_of_a_roll;
    float in_water;
    float max_tilt;
    float min_pitch;
    float max_pitch;
    float pitch_on_arriving;
    // The forward speed of a jump that no key steers.
    float forward_in_a_standing_jump;
    float drag_of_a_jump;
    float drag_of_a_backflip;
    float speed_of_a_backflip;
    // How far over the ground it can still jump.
    float jumps_from;
    // A jump to the side is a low hop. Without that it is like a jump from a run, with the body turned.
    bool hops;
    float speed_of_a_side_roll;
    int athletics_of_a_forward_roll;
    int athletics_of_a_side_roll;
    int athletics_of_a_backflip;
    float drop_in_a_fall;
    float drop_in_a_fall_on_the_overworld;
    float hands_over_a_ledge;
    float pull_on_a_rise_to_a_ledge;
};

// 1.5C `00490ad0`, `00404050`, `004043b0`, `00404830`.
constexpr PlayerMovement::Numbers PlayerMovement::numbers_of_collectors{
    .forward = 2688.0F,
    .running = 1.75F,
    .forward_share_of_athletics = 0.0F,
    .forward_share_of_an_acrobat = 0.0F,
    .max_forward_share = 0.0F,
    .back = 960.0F,
    .back_and_aside = 1.0F,
    .sideways = 1500.0F,
    .sideways_going_forward = 750.0F,
    .sideways_going_back = 750.0F,
    .goes_diagonally = false,
    .body_turn_going_forward = 48.0F,
    .body_turn_going_back = 64.0F,
    .body_turn_going_aside = 0.0F,
    .ease_of_a_key = 5.0F,
    .ease_without_a_key = 5.0F,
    .ease_of_a_roll = 10.0F,
    .in_water = 0.66F,
    .max_tilt = 256.0F,
    .min_pitch = -192.0F,
    .max_pitch = 224.0F,
    .pitch_on_arriving = 60.0F,
    .forward_in_a_standing_jump = 2688.0F,
    .drag_of_a_jump = 0.8F,
    .drag_of_a_backflip = 1.0F,
    .speed_of_a_backflip = 3840.0F,
    .jumps_from = 256.0F,
    .hops = true,
    .speed_of_a_side_roll = 2250.0F,
    .athletics_of_a_forward_roll = 2,
    .athletics_of_a_side_roll = 3,
    .athletics_of_a_backflip = 4,
    .drop_in_a_fall = simulation::drop_in_a_fall,
    .drop_in_a_fall_on_the_overworld = simulation::drop_in_a_fall,
    .hands_over_a_ledge = 128.0F,
    .pull_on_a_rise_to_a_ledge = 1433.6F,
};

// Steam `00406ba0`, `00405b90`, `00405d50`, `00405f00`, `004064b0`, `004af370`, `00575b10`, `004a6ee0`.
constexpr PlayerMovement::Numbers PlayerMovement::numbers_of_steam{
    .forward = 3072.0F,
    .running = 1.685F,
    .forward_share_of_athletics = 0.025F,
    .forward_share_of_an_acrobat = 0.1F,
    .max_forward_share = 0.35F,
    .back = 1440.0F,
    .back_and_aside = 0.7071F,
    .sideways = 3072.0F,
    .sideways_going_forward = 0.0F,
    .sideways_going_back = 1082.0F,
    .goes_diagonally = true,
    .body_turn_going_forward = body_turn_on_a_diagonal,
    .body_turn_going_back = 128.0F,
    .body_turn_going_aside = 256.0F,
    .ease_of_a_key = 8.0F,
    .ease_without_a_key = 16.0F,
    .ease_of_a_roll = 8.0F,
    .in_water = 0.85F,
    .max_tilt = 248.0F,
    .min_pitch = -248.0F,
    .max_pitch = 248.0F,
    .pitch_on_arriving = 45.0F,
    .forward_in_a_standing_jump = 0.0F,
    .drag_of_a_jump = 0.75F,
    .drag_of_a_backflip = 0.85F,
    .speed_of_a_backflip = 5760.0F,
    .jumps_from = 384.0F,
    .hops = false,
    .speed_of_a_side_roll = 2550.0F,
    .athletics_of_a_forward_roll = 3,
    .athletics_of_a_side_roll = 2,
    .athletics_of_a_backflip = 5,
    .drop_in_a_fall = 8192.0F,
    .drop_in_a_fall_on_the_overworld = 2048.0F,
    .hands_over_a_ledge = 64.0F,
    .pull_on_a_rise_to_a_ledge = 358.4F,
};

PlayerMovement::PlayerMovement(const Vec3& feet, float heading, const Body& body)
    : feet_(feet), body_(body), heading_(heading), highest_(feet.y), last_footing_(feet) {
    move_as_in(false);
}

void PlayerMovement::move_as_in(bool steam_version) {
    numbers_ = steam_version ? &numbers_of_steam : &numbers_of_collectors;
    pitch_ = numbers_->pitch_on_arriving;
}

bool PlayerMovement::is_steam_version() const { return numbers_ == &numbers_of_steam; }

float PlayerMovement::forward_speed(const Agility& agility) const {
    const float share = numbers_->forward_share_of_athletics * static_cast<float>(agility.athletics) +
                        (agility.is_an_acrobat ? numbers_->forward_share_of_an_acrobat : 0.0F);
    return numbers_->forward * (1.0F + std::min(share, numbers_->max_forward_share));
}

bool PlayerMovement::goes_diagonally(const Steering& steering) const {
    return (numbers_->goes_diagonally || steering.runs_diagonally) && steering.forward && !steering.back &&
           steering.left != steering.right;
}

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
    std::optional<float> ease;
    if (jump_ || in_the_air()) {
        const bool rises = jump_ && drop_between(jump_->drag, in_the_air_for_, in_the_air_for_ + seconds) <
                                        jump_->rise * seconds;
        ease = !jump_ ? ease_of_a_descent : rises ? jump_->ease_rising : jump_->ease_descending;
        forward = rises ? jump_->forward : 0.0F;
        sideways = rises ? jump_->sideways : 0.0F;
    } else if (rolls()) {
        ease = numbers_->ease_of_a_roll;
        forward = rolling_->forward * (steering.forward && can_run(steering) ? numbers_->running : 1.0F) * steering.pace;
        sideways = rolling_->sideways * steering.pace;
    } else {
        const float nimble = nimbleness(steering.agility);
        if (rolling_) {
            ease = numbers_->ease_of_a_roll;
        }
        const bool on_the_move = steering.forward != steering.back;
        const bool aside = steering.left != steering.right;
        if (on_the_move && steering.back) {
            forward = -numbers_->back * nimble * (aside ? numbers_->back_and_aside : 1.0F);
        } else if (on_the_move) {
            forward = forward_speed(steering.agility) * (can_run(steering) ? numbers_->running : 1.0F);
        }
        if (aside) {
            float speed = numbers_->sideways * nimble;
            if (goes_diagonally(steering)) {
                speed = forward *= share_on_a_diagonal;
            } else if (on_the_move) {
                speed = steering.back ? numbers_->sideways_going_back : numbers_->sideways_going_forward;
            }
            sideways = steering.right ? speed : -speed;
        }
        forward *= steering.pace;
        sideways *= steering.pace;
    }
    const auto ease_one = [&](float& speed, float target) {
        const float of_a_key = target != 0.0F ? numbers_->ease_of_a_key : numbers_->ease_without_a_key;
        speed = eased(speed, target, ease.value_or(of_a_key), seconds);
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

float PlayerMovement::body_turn_towards(const Steering& steering) const {
    if (steering.left == steering.right) {
        return 0.0F;
    }
    float turn = numbers_->body_turn_going_aside;
    if (goes_diagonally(steering)) {
        turn = body_turn_on_a_diagonal;
    } else if (steering.forward != steering.back) {
        turn = steering.back ? -numbers_->body_turn_going_back : numbers_->body_turn_going_forward;
    }
    return steering.right ? turn : -turn;
}

void PlayerMovement::turn_the_body(float seconds, const Steering& steering) {
    float wanted = 0.0F;
    if (jump_) {
        wanted = jump_->body_turn;
    } else if (!rolls() && !in_the_air()) {
        wanted = body_turn_towards(steering);
    }
    const float left = wanted - body_turn_;
    const bool eases = numbers_->goes_diagonally || (steering.runs_diagonally && !steering.back);
    const float ease = eases ? body_turn_ease_on_a_diagonal * std::abs(left) : 0.0F;
    const float max_step = std::max(body_turn_rate, ease) * seconds;
    body_turn_ += std::clamp(left, -max_step, max_step);
}

void PlayerMovement::tilt_the_body(float seconds, const Steering& steering) {
    float wanted = 0.0F;
    if (submerged_ && steering.forward) {
        wanted = std::clamp(pitch_ + tilt_at_level_pitch, 0.0F, numbers_->max_tilt);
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

void PlayerMovement::break_off() {
    rolling_.reset();
    if (climb_ || ladder_) {
        climb_.reset();
        ladder_.reset();
        jump_.reset();
        motion_ = Motion::Stands;
        leave_the_ground();
    }
}

void PlayerMovement::set_position(const Vec3& feet) {
    feet_ = feet;
    highest_ = feet.y;
    if (climb_ || ladder_) {
        break_off();
    }
}

bool PlayerMovement::can_climb(const Ladder& ladder, float reach) const {
    const auto is_near = [&](const Vec3& place) {
        return std::hypot(place.x - feet_.x, place.z - feet_.z) <= reach;
    };
    return !stands_firm() && feet_.y <= ladder.top.y + over_or_under_a_ladder &&
           feet_.y >= ladder.bottom.y - body_.height - over_or_under_a_ladder &&
           (is_near(ladder.bottom) || (is_high_on(ladder) && is_near(ladder.beside_the_top)));
}

void PlayerMovement::climb(const Ladder& ladder) {
    using Stage = LadderClimb::Stage;
    if (ladder_) {
        ladder_->up = !ladder_->up;
        ladder_->stage = ladder_->stage == Stage::OnIt ? Stage::OnIt : Stage::GoesToIt;
        return;
    }
    ladder_ = LadderClimb{.ladder = ladder, .up = !is_high_on(ladder)};
    forward_speed_ = 0.0F;
    sideways_speed_ = 0.0F;
    push_ = {};
    buoyed_up_ = 0.0F;
    in_water_ = swims_ = submerged_ = false;
    grounded_ = false;
    jump_.reset();
    rolling_.reset();
}

void PlayerMovement::leave_the_ladder(const Paths& paths) {
    ladder_.reset();
    leave_the_ground();
    if (const auto floor = floor_near(paths, feet_, Walk::max_step_height, keeps_to_the_floor)) {
        land(*floor);
        landed_after_.reset();
        last_footing_ = feet_;
    }
}

void PlayerMovement::climb_the_ladder(float seconds, const Steering& steering, const Paths& paths) {
    using Stage = LadderClimb::Stage;
    auto& [ladder, up, stage] = *ladder_;
    const bool walks_on =
        steering.forward && stage == Stage::LeavesItsTop && floor_near(paths, feet_, 0.0F, keeps_to_the_floor);
    if ((walks_on || steering.back || steering.left || steering.right) &&
        headroom(paths, {body_.radius, 0.0F}, feet_, body_.height) >= body_.height - next_to_nothing) {
        leave_the_ladder(paths);
        return;
    }
    if (stage != Stage::LeavesItsTop) {
        const float turn = std::remainder(ladder.heading - heading_, heading_units_per_turn);
        heading_ = std::fmod(heading_ + turn - eased(turn, 0.0F, ease_of_turning_to_a_ladder, seconds) +
                                 heading_units_per_turn,
                             heading_units_per_turn);
    }
    if (stage == Stage::OnIt && up) {
        const float left = ladder.top.y - feet_.y;
        feet_.y += headroom(paths, body_, feet_, std::min(speed_on_a_ladder * seconds, left));
        stage = feet_.y >= ladder.top.y - next_to_nothing ? Stage::LeavesItsTop : stage;
        return;
    }
    if (stage == Stage::OnIt) {
        const float step = speed_on_a_ladder * seconds;
        const auto floor = floor_near(paths, feet_, 0.0F, step);
        feet_.y = floor ? floor->height : feet_.y - step;
        // The lower end of a ladder can hang over the ground.
        const bool is_past_its_end = feet_.y < ladder.bottom.y && !floor_near(paths, feet_, 0.0F, body_.height);
        if (floor || is_past_its_end) {
            leave_the_ladder(paths);
        }
        return;
    }
    Vec3 to{ladder.bottom.x, feet_.y, ladder.bottom.z};
    if (stage == Stage::LeavesItsTop) {
        to = ladder.beside_the_top;
        const Vec3 over{to.x, to.y + keeps_to_the_floor, to.z};
        const auto floor = floor_near(paths, over, 0.0F, body_.height);
        to.y = floor ? floor->height : to.y;
    }
    const auto way = to - feet_;
    const float step = numbers_->forward * seconds;
    if (length(way) > step) {
        feet_ = feet_ + way * (step / length(way));
        return;
    }
    feet_ = to;
    if (stage == Stage::GoesToIt) {
        stage = Stage::OnIt;
    } else {
        leave_the_ladder(paths);
    }
}

void PlayerMovement::reach_for_a_ledge(float step, const Paths& paths) {
    const auto to = ledge_ahead(paths, level::player_number, body_, feet_, heading_, step);
    if (!to) {
        return;
    }
    const float rise = to->y - reach_of_the_hands - feet_.y;
    if (const float over = numbers_->hands_over_a_ledge;
        !swims_ && rise < -over && !floor_near(paths, feet_, 0.0F, over)) {
        return;
    }
    // The drop catches up with the rise at this time in the air, and takes the hands no higher.
    const float pull = numbers_->pull_on_a_rise_to_a_ledge;
    const float rises_until = std::sqrt(rise_to_a_ledge / pull) / 2.0F;
    const float since = swims_ ? 0.0F : std::min(in_the_air_for_, rises_until);
    const float max_rise = rise_to_a_ledge * (rises_until - since) - drop_between(pull, since, rises_until);
    if (rise > max_rise || headroom(paths, body_, feet_, rise) < rise - next_to_nothing) {
        return;
    }
    climb_ = Climbing{feet_, *to};
    in_the_air_for_ = since;
    forward_speed_ = 0.0F;
    sideways_speed_ = 0.0F;
    push_ = {};
    buoyed_up_ = 0.0F;
    in_water_ = swims_ = submerged_ = false;
}

// shortcut: when a door carries the ledge off meanwhile, the player still ends where the ledge was; have it go along once
// a door of a level is climbed.
void PlayerMovement::climb_on(float seconds, const Paths& paths) {
    auto& climb = *climb_;
    if (!climb.seconds) {
        const float left = climb.to.y - reach_of_the_hands - feet_.y;
        if (left > next_to_nothing) {
            const float from = in_the_air_for_;
            in_the_air_for_ += seconds;
            const float drop = drop_between(numbers_->pull_on_a_rise_to_a_ledge, from, in_the_air_for_);
            const float rise = std::min(rise_to_a_ledge * seconds - drop, left);
            const float room = headroom(paths, body_, feet_, rise);
            feet_.y += room;
            if (room < rise - next_to_nothing || rise <= 0.0F) {
                break_off();
            }
            return;
        }
        climb.from = feet_;
        climb.seconds = 0.0F;
        jump_.reset();
    }
    *climb.seconds += seconds;
    const float up = share_between(climbs_up_from, climbs_onto_from, *climb.seconds);
    const float onto = share_between(climbs_onto_from, seconds_of_a_climb, *climb.seconds);
    feet_ = {std::lerp(climb.from.x, climb.to.x, onto), std::lerp(climb.from.y, climb.to.y, up),
             std::lerp(climb.from.z, climb.to.z, onto)};
    if (*climb.seconds >= seconds_of_a_climb) {
        land({climb.to.y});
        landed_after_.reset();
        last_footing_ = feet_;
        motion_ = Motion::Stands;
        climb_.reset();
    }
}

void PlayerMovement::keep_speed_towards(float forward, float sideways) {
    forward_speed_ = forward_speed_ * forward > 0.0F ? forward_speed_ : 0.0F;
    sideways_speed_ = sideways_speed_ * sideways > 0.0F ? sideways_speed_ : 0.0F;
}

void PlayerMovement::take_off(const Steering& steering, const Paths& paths) {
    if (jump_ || ladder_ || rolls() || (!grounded_ && !floor_near(paths, feet_, 0.0F, numbers_->jumps_from))) {
        return;
    }
    Jump jump{.rise = rise_of_a_jump,
              .drag = drop_in_a_jump * numbers_->drag_of_a_jump,
              .forward = steering.forward ? numbers_->forward : numbers_->forward_in_a_standing_jump,
              .ease_rising = ease_in_the_air,
              .ease_descending = ease_of_a_descent};
    int asks_for = 0;
    const bool aside = steering.left != steering.right;
    const float running = can_run(steering) ? numbers_->running : 1.0F;
    if (steering.forward && can_run(steering)) {
        jump.rise = rise_of_a_running_jump;
        jump.drag = drop_in_a_jump * drag_of_a_running_jump;
        jump.forward *= running * speed_of_a_running_jump;
    }
    if (aside && !numbers_->hops) {
        const float speed = numbers_->forward * share_of_a_jump_aside * running;
        jump.rise = rise_of_a_running_jump;
        jump.drag = drop_in_a_jump * drag_of_a_running_jump;
        jump.forward *= share_on_a_diagonal;
        jump.sideways = steering.right ? speed : -speed;
        jump.ease_rising = steering.forward ? ease_in_the_air : ease_of_a_rise_to_the_side;
        jump.body_turn = body_turn_towards(steering);
    } else if (aside && !steering.forward) {
        asks_for = athletics_of_a_hop;
        jump = {.rise = rise_of_a_hop,
                .drag = drop_in_a_jump * drag_of_a_hop,
                .sideways = steering.right ? speed_of_a_hop : -speed_of_a_hop,
                .ease_rising = ease_of_a_rise_to_the_side,
                .ease_descending = ease_of_a_descending_hop,
                .motion = steering.right ? Motion::HopsRight : Motion::HopsLeft};
    } else if (steering.back && !steering.forward) {
        asks_for = numbers_->athletics_of_a_backflip;
        jump.rise = rise_of_a_backflip;
        jump.drag = drop_in_a_jump * numbers_->drag_of_a_backflip;
        jump.forward = -numbers_->speed_of_a_backflip;
        jump.motion = Motion::Backflips;
    }
    jump.forward *= steering.pace;
    jump.sideways *= steering.pace;
    if (steering.agility.athletics < asks_for) {
        return;
    }
    leave_the_ground();
    jump.from = feet_.y;
    jump_ = jump;
    keep_speed_towards(jump.forward, jump.sideways);
}

void PlayerMovement::start_roll(Roll way, const Agility& agility) {
    const int asks_for =
        way == Roll::Forward ? numbers_->athletics_of_a_forward_roll : numbers_->athletics_of_a_side_roll;
    if (!grounded_ || rolls() || agility.athletics < asks_for) {
        return;
    }
    Rolling roll{.left = seconds_of_a_roll};
    switch (way) {
    case Roll::Forward: roll.forward = forward_speed(agility); break;
    case Roll::Left:
        roll.motion = Motion::RollsLeft;
        roll.sideways = -numbers_->speed_of_a_side_roll;
        break;
    case Roll::Right:
        roll.motion = Motion::RollsRight;
        roll.sideways = numbers_->speed_of_a_side_roll;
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
    const auto by = velocity() * seconds + push_.step(seconds);
    const auto to = across(by, max_step_height_in_the_air, paths);
    const bool is_stopped = stopped_short(feet_, by, to);
    feet_ = to;
    const float drop =
        paths.level() != nullptr ? numbers_->drop_in_a_fall : numbers_->drop_in_a_fall_on_the_overworld;
    const float climb = jump_ ? jump_->rise * seconds - drop_between(jump_->drag, from, in_the_air_for_)
                              : -drop_between(drop, from, in_the_air_for_);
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
    if (highest_ - feet_.y > ends_a_roll) {
        rolling_.reset();
    }
    if (highest_ - feet_.y > out_of_the_world) {
        feet_ = last_footing_;
        land({feet_.y});
        landed_after_.reset();
    }
    if (is_stopped && jump_ && jump_->motion == Motion::Jumps) {
        reach_for_a_ledge(std::hypot(by.x, by.z), paths);
    }
}

void PlayerMovement::swim(float seconds, float depth, const Paths& paths) {
    const float float_at = feet_.y + depth - body_.height * swims_from;
    // Nobody climbs on the overworld, so there a jump takes it straight onto a bank as high as the jump goes.
    const float reaches = buoyed_up_ > 0.0F && paths.level() == nullptr ? jump_in_water / ease_of_a_jump_in_water
                                                                        : Walk::max_step_height;
    const auto by = velocity() * (numbers_->in_water * seconds) + push_.step(seconds) * push_in_water;
    const auto to = across(by, reaches, paths);
    const bool is_stopped = stopped_short(feet_, by, to);
    feet_ = to;
    if (is_stopped && buoyed_up_ > 0.0F && !submerged_ && goes_ahead()) {
        reach_for_a_ledge(std::hypot(by.x, by.z), paths);
        if (climb_) {
            return;
        }
    }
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
    if (climb_ && climb_->seconds) {
        return Motion::Climbs;
    }
    if (ladder_) {
        return ladder_->stage == LadderClimb::Stage::OnIt ? Motion::ClimbsALadder : Motion::Walks;
    }
    if (swims_) {
        const bool goes = steering.forward != steering.back || steering.left != steering.right;
        return goes ? Motion::Swims : Motion::Stands;
    }
    if (!grounded_) {
        // The way down of a backflip alone is deeper than a fall that looks like one.
        const bool falls = highest_ - feet_.y > looks_like_a_fall && (!jump_ || feet_.y < jump_->from);
        return falls ? Motion::Falls : jump_ ? jump_->motion : motion_;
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
    if (climb_) {
        climb_on(seconds, paths);
        return;
    }
    if (ladder_) {
        climb_the_ladder(seconds, steering, paths);
        return;
    }
    ease_speeds(seconds, steering);
    const float depth = depth_in(Liquid::Water, paths, body_, feet_);
    in_water_ = depth > 0.0F;
    const bool swam = swims_;
    swims_ = depth >= body_.height * swims_from - (swam ? slack_of_a_swimmer : 0.0F);
    submerged_ = depth >= body_.height;
    const bool falls = !grounded_ && !swam && !in_water_;
    const float fell_from = highest_;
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
    const float lava = depth_in(Liquid::Lava, paths, body_, feet_);
    if (const float into = falls ? std::max(lava, depth_in(Liquid::Water, paths, body_, feet_)) : 0.0F;
        into > 0.0F && fell_from - (feet_.y + into) >= falls_into_a_liquid_from) {
        fell_into_a_liquid_ = true;
    }
    if (lava > 0.0F) {
        land({feet_.y + lava + over_lava});
    }
}

void PlayerMovement::update(float seconds, const Steering& steering, const Paths& paths) {
    landed_after_.reset();
    fell_into_a_liquid_ = false;
    pitch_ = std::clamp(pitch_ + steering.pitch, numbers_->min_pitch, numbers_->max_pitch);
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
