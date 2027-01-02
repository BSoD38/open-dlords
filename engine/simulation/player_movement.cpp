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
constexpr float diagonal_speed_share = 0.7071F * 0.9F;
constexpr float diagonal_body_turn = 128.0F;
// The body turn rate, in units of angle per second. On a diagonal, the rate is `diagonal_body_turn_ease` times
// the remaining angle, if that is faster (1.5C `00404830`, Steam `00406ba0`).
constexpr float body_turn_rate = 256.0F;
constexpr float diagonal_body_turn_ease = 8.0F;
// The swimming animation climbs, so the body leans forward by this much more than the pitch (1.5C `00490760`, Steam
// `004af370`). The tilt changes at `body_turn_rate`.
constexpr float tilt_at_level_pitch = 64.0F;
// The minimum speed when it starts to move: 16 units per frame at 30 frames per second.
constexpr float min_speed = 480.0F;
constexpr float negligible_speed = 1.0F;
// With no movement key held, it still counts as walking while faster than this, or twice this after a run.
constexpr float min_walking_speed = 150.0F;
// How fast a speed approaches the wanted speed: the share of the difference per second.
constexpr float airborne_ease = 6.0F;
constexpr float descent_ease = 2.0F;
constexpr float push_in_water = 0.5F;

// Even at low speed, it stays on a floor that drops by up to this much.
constexpr float floor_snap_distance = 32.0F;

// Jumps: the upward speeds, in world units per second, and the shares of `jump_drop` that pull a jump down.
constexpr float jump_rise = 2560.0F;
constexpr float running_jump_rise = 3200.0F;
constexpr float running_jump_speed = 1.35F;
constexpr float running_jump_drag = 0.65F;
constexpr float jump_drop = 4096.0F;

constexpr int hop_athletics = 1;
constexpr float hop_rise = 512.0F;
constexpr float hop_drag = 0.4F;
constexpr float hop_speed = 9000.0F;
constexpr float side_rise_ease = 3.5F;
constexpr float descending_hop_ease = 10.0F;
constexpr float backflip_rise = 5120.0F;
// The speed of a jump to the side in the Steam release, as a share of the forward speed.
constexpr float side_jump_share = 0.9F;

constexpr float roll_seconds = 1.0F;
// For so long after a roll the speeds still ease as in the roll.
constexpr float seconds_after_roll = 0.2F;

// Ledges (1.5C `0048ffa0`). In the first pose of the climb the hands are this high over the feet. A jump goes on while
// they are higher over the ledge than `ledge_hand_height`, unless the player is as close to the ground.
constexpr float hand_reach = 1490.0F;
constexpr float ledge_rise = 3200.0F;
// The seconds of the climb between which the feet go up, and then onto the ledge.
constexpr float climb_up_start = 0.5333F;
constexpr float climb_onto_start = 1.2F;
constexpr float climb_seconds = 1.8667F;

// Ladders (1.5C `00439500`, `0048fb00`, Steam `00445e70`, `004aeeb0`).
constexpr float ladder_speed = 2560.0F;
constexpr float ladder_margin = 512.0F;
constexpr float ladder_turn_ease = 8.0F;

// It slides on ground that is steeper than 45 degrees.
constexpr float steepest = 0.7071F;
constexpr float slide_speed = 8192.0F;
constexpr float max_slide_seconds = 0.5F;

// It swims when the water surface is higher than this share of its height.
constexpr float swim_depth_share = 0.8F;
constexpr float drift = 500.0F;
// Only a player that looks far down swims down faster than this (1.5C `005419f0`, Steam `00575b10`).
constexpr float surface_rise = 3.0F * drift;
constexpr float jump_in_water = 3072.0F;
constexpr float water_jump_ease = 2.0F;
// A player that already swims keeps swimming until the water is this much lower. This stops rounding from switching it
// between standing and swimming.
constexpr float swimmer_slack = 128.0F;
constexpr float lava_clearance = 16.0F;
// A jump or a drop from less than this over a liquid is no fall into it.
constexpr float min_fall_into_liquid = 512.0F;

// After a step up, it is drawn at most this far below its feet, and this is how fast it catches up.
constexpr float max_behind = 192.0F;
constexpr float min_catch_up_distance = 1556.0F;
constexpr float catching_up = 1.5F;

// A whirl (1.5C `005419f0`, Steam `00575b10`): `drop_between` for a fall and for a jump in it, and what is left of the
// time in the air once the player is out of it.
constexpr float whirl_drop = 409.6F;
constexpr float time_in_air_after_whirl = 0.33F;

// A fall ends a roll once it is this deep, and looks like a fall from the second depth on.
constexpr float roll_end_fall = 512.0F;
constexpr float visible_fall = 1536.0F;
constexpr float world_limit = 65536.0F;

// Whether something was in the way of a body that was to go `by` over the ground and got from `from` to `to`.
bool stopped_short(const Vec3& from, const Vec3& by, const Vec3& to) {
    return std::hypot(from.x + by.x - to.x, from.z + by.z - to.z) > negligible_speed;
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
    const int tenths = 1 + agility.athletics + (agility.is_acrobat ? 1 : 0);
    return std::min(1.0F + 0.1F * static_cast<float>(tenths), 1.5F);
}

} // namespace

// The numbers that the two releases do not share, in world units, seconds and units of angle.
struct PlayerMovement::Numbers {
    // The speeds. Athletics and The Acrobat add a share to the forward speed, `max_forward_share` in all.
    float forward;
    float running;
    float athletics_forward_share;
    float acrobat_forward_share;
    float max_forward_share;
    float back;
    // The factor of the speed back while it also goes to the side.
    float diagonal_back_factor;
    float sideways;
    float sideways_forward;
    float sideways_back;
    // Forward and sideways together go at 45 degrees, whatever `Steering::is_running_diagonally` says.
    bool is_moving_diagonally;
    // How far the body turns to the side that it goes to.
    float forward_body_turn;
    float backward_body_turn;
    float sideways_body_turn;
    // How fast a speed approaches that of a key that is held, 0 once none is, and that of a roll.
    float key_ease;
    float idle_ease;
    float roll_ease;
    float in_water;
    float max_tilt;
    float min_pitch;
    float max_pitch;
    float pitch_on_arriving;
    // The forward speed of a jump that no key steers.
    float standing_jump_forward;
    float jump_drag;
    float backflip_drag;
    float backflip_speed;
    // How far over the ground it can still jump.
    float max_jump_clearance;
    // A jump to the side is a low hop. Without that it is like a jump from a run, with the body turned.
    bool hops;
    float side_roll_speed;
    int forward_roll_athletics;
    int side_roll_athletics;
    int backflip_athletics;
    float fall_drop;
    float overworld_fall_drop;
    // In a level and on the overworld alike.
    float levitation_drop;
    float ledge_hand_height;
    float ledge_rise_pull;
};

// 1.5C `00490ad0`, `00404050`, `004043b0`, `00404830`.
constexpr PlayerMovement::Numbers PlayerMovement::numbers_of_collectors{
    .forward = 2688.0F,
    .running = 1.75F,
    .athletics_forward_share = 0.0F,
    .acrobat_forward_share = 0.0F,
    .max_forward_share = 0.0F,
    .back = 960.0F,
    .diagonal_back_factor = 1.0F,
    .sideways = 1500.0F,
    .sideways_forward = 750.0F,
    .sideways_back = 750.0F,
    .is_moving_diagonally = false,
    .forward_body_turn = 48.0F,
    .backward_body_turn = 64.0F,
    .sideways_body_turn = 0.0F,
    .key_ease = 5.0F,
    .idle_ease = 5.0F,
    .roll_ease = 10.0F,
    .in_water = 0.66F,
    .max_tilt = 256.0F,
    .min_pitch = -192.0F,
    .max_pitch = 224.0F,
    .pitch_on_arriving = 60.0F,
    .standing_jump_forward = 2688.0F,
    .jump_drag = 0.8F,
    .backflip_drag = 1.0F,
    .backflip_speed = 3840.0F,
    .max_jump_clearance = 256.0F,
    .hops = true,
    .side_roll_speed = 2250.0F,
    .forward_roll_athletics = 2,
    .side_roll_athletics = 3,
    .backflip_athletics = 4,
    .fall_drop = simulation::fall_drop,
    .overworld_fall_drop = simulation::fall_drop,
    .levitation_drop = 5324.8F,
    .ledge_hand_height = 128.0F,
    .ledge_rise_pull = 1433.6F,
};

// Steam `00406ba0`, `00405b90`, `00405d50`, `00405f00`, `004064b0`, `004af370`, `00575b10`, `004a6ee0`.
constexpr PlayerMovement::Numbers PlayerMovement::numbers_of_steam{
    .forward = 3072.0F,
    .running = 1.685F,
    .athletics_forward_share = 0.025F,
    .acrobat_forward_share = 0.1F,
    .max_forward_share = 0.35F,
    .back = 1440.0F,
    .diagonal_back_factor = 0.7071F,
    .sideways = 3072.0F,
    .sideways_forward = 0.0F,
    .sideways_back = 1082.0F,
    .is_moving_diagonally = true,
    .forward_body_turn = diagonal_body_turn,
    .backward_body_turn = 128.0F,
    .sideways_body_turn = 256.0F,
    .key_ease = 8.0F,
    .idle_ease = 16.0F,
    .roll_ease = 8.0F,
    .in_water = 0.85F,
    .max_tilt = 248.0F,
    .min_pitch = -248.0F,
    .max_pitch = 248.0F,
    .pitch_on_arriving = 45.0F,
    .standing_jump_forward = 0.0F,
    .jump_drag = 0.75F,
    .backflip_drag = 0.85F,
    .backflip_speed = 5760.0F,
    .max_jump_clearance = 384.0F,
    .hops = false,
    .side_roll_speed = 2550.0F,
    .forward_roll_athletics = 3,
    .side_roll_athletics = 2,
    .backflip_athletics = 5,
    .fall_drop = 8192.0F,
    .overworld_fall_drop = 2048.0F,
    .levitation_drop = 2662.4F,
    .ledge_hand_height = 64.0F,
    .ledge_rise_pull = 358.4F,
};

PlayerMovement::PlayerMovement(const Vec3& feet, float heading, const Body& body)
    : feet_(feet), body_(body), heading_(heading), highest_(feet.y), last_footing_(feet) {
    set_steam_movement(false);
}

void PlayerMovement::set_steam_movement(bool steam_version) {
    numbers_ = steam_version ? &numbers_of_steam : &numbers_of_collectors;
    pitch_ = numbers_->pitch_on_arriving;
}

bool PlayerMovement::is_steam_version() const { return numbers_ == &numbers_of_steam; }

float PlayerMovement::forward_speed(const Agility& agility) const {
    const float share = numbers_->athletics_forward_share * static_cast<float>(agility.athletics) +
                        (agility.is_acrobat ? numbers_->acrobat_forward_share : 0.0F);
    return numbers_->forward * (1.0F + std::min(share, numbers_->max_forward_share));
}

bool PlayerMovement::is_moving_diagonally(const Steering& steering) const {
    return (numbers_->is_moving_diagonally || steering.is_running_diagonally) && steering.forward && !steering.back &&
           steering.left != steering.right;
}

Vec3 PlayerMovement::velocity() const {
    const float angle = heading_ * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const float x = std::sin(angle);
    const float z = std::cos(angle);
    return {x * forward_speed_ + z * sideways_speed_, 0.0F, z * forward_speed_ - x * sideways_speed_};
}

void PlayerMovement::ease_speeds(float seconds, const Steering& steering) {
    if (steering.charge_destination && !jump_ && !is_airborne()) {
        constexpr float charge_speed = 24576.0F;
        const auto& to = *steering.charge_destination;
        heading_ = heading_towards(feet_, to);
        forward_speed_ = std::min(std::hypot(to.x - feet_.x, to.z - feet_.z) / seconds, charge_speed);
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
    if (jump_ || is_airborne()) {
        const bool rises = jump_ && drop_between(jump_->drag, airborne_seconds_, airborne_seconds_ + seconds) <
                                        jump_->rise * seconds;
        ease = !jump_ ? descent_ease : rises ? jump_->ease_rising : jump_->ease_descending;
        forward = rises ? jump_->forward : 0.0F;
        sideways = rises ? jump_->sideways : 0.0F;
    } else if (rolls()) {
        ease = numbers_->roll_ease;
        forward = rolling_->forward * (steering.forward && can_run(steering) ? numbers_->running : 1.0F) * steering.pace;
        sideways = rolling_->sideways * steering.pace;
    } else {
        const float nimble = nimbleness(steering.agility);
        if (rolling_) {
            ease = numbers_->roll_ease;
        }
        const bool is_moving = steering.forward != steering.back;
        const bool aside = steering.left != steering.right;
        if (is_moving && steering.back) {
            forward = -numbers_->back * nimble * (aside ? numbers_->diagonal_back_factor : 1.0F);
        } else if (is_moving) {
            forward = forward_speed(steering.agility) * (can_run(steering) ? numbers_->running : 1.0F);
        }
        if (aside) {
            float speed = numbers_->sideways * nimble;
            if (is_moving_diagonally(steering)) {
                speed = forward *= diagonal_speed_share;
            } else if (is_moving) {
                speed = steering.back ? numbers_->sideways_back : numbers_->sideways_forward;
            }
            sideways = steering.right ? speed : -speed;
        }
        forward *= steering.pace;
        sideways *= steering.pace;
    }
    const auto ease_one = [&](float& speed, float target) {
        const float default_ease = target != 0.0F ? numbers_->key_ease : numbers_->idle_ease;
        speed = eased(speed, target, ease.value_or(default_ease), seconds);
        const float min = std::min(min_speed, std::abs(target));
        if (speed * target >= 0.0F && std::abs(speed) < min) {
            speed = std::copysign(min, target);
        } else if (std::abs(speed) < negligible_speed) {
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
    float turn = numbers_->sideways_body_turn;
    if (is_moving_diagonally(steering)) {
        turn = diagonal_body_turn;
    } else if (steering.forward != steering.back) {
        turn = steering.back ? -numbers_->backward_body_turn : numbers_->forward_body_turn;
    }
    return steering.right ? turn : -turn;
}

void PlayerMovement::turn_body(float seconds, const Steering& steering) {
    float wanted = 0.0F;
    if (jump_) {
        wanted = jump_->body_turn;
    } else if (!rolls() && !is_airborne()) {
        wanted = body_turn_towards(steering);
    }
    const float left = wanted - body_turn_;
    const bool eases = numbers_->is_moving_diagonally || (steering.is_running_diagonally && !steering.back);
    const float ease = eases ? diagonal_body_turn_ease * std::abs(left) : 0.0F;
    const float max_step = std::max(body_turn_rate, ease) * seconds;
    body_turn_ += std::clamp(left, -max_step, max_step);
}

void PlayerMovement::tilt_body(float seconds, const Steering& steering) {
    float wanted = 0.0F;
    if (submerged_ && steering.forward) {
        wanted = std::clamp(pitch_ + tilt_at_level_pitch, 0.0F, numbers_->max_tilt);
    } else if (submerged_ && steering.has_underwater_tilt) {
        wanted = pitch_;
    }
    const float max_step = body_turn_rate * seconds;
    tilt_ += std::clamp(wanted - tilt_, -max_step, max_step);
}

Vec3 PlayerMovement::across(const Vec3& by, float max_step_height, const Paths& paths) const {
    const auto to = slide(paths, body_, feet_, by, max_step_height);
    return resolve_overlap(paths, level::player_number, body_, feet_, to, max_step_height).value_or(feet_);
}

void PlayerMovement::leave_ground() {
    grounded_ = false;
    airborne_seconds_ = 0.0F;
    highest_ = feet_.y;
    sliding_ = 0.0F;
}

void PlayerMovement::land(const Floor& floor) {
    if (!grounded_) {
        landed_fall_ = std::max(highest_ - floor.height, 0.0F);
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
        leave_ground();
    }
}

void PlayerMovement::set_forces(const Forces& forces) {
    if (forces_.is_in_whirl && !forces.is_in_whirl) {
        airborne_seconds_ *= time_in_air_after_whirl;
    }
    forces_ = forces;
}

// 1.5C `00456ca0` and `0045d3a0`, Steam `0046aea0` and `0046c4c0`.
// shortcut: it climbs the same step in both, where the second routine climbs only 256; tell them apart once a whirl or
// a push takes a player up a step.
void PlayerMovement::carry(const Vec3& by, const Paths& paths) {
    if (climb_ || ladder_) {
        break_off();
    }
    feet_ = across({by.x, 0.0F, by.z}, Walk::max_step_height, paths);
    if (by.y != 0.0F) {
        const auto moved = climbed(paths, body_, feet_, by.y, max_airborne_step_height);
        if (moved.floor) {
            highest_ = moved.floor->height;
            land(*moved.floor);
        } else {
            feet_ = moved.feet;
            if (grounded_) {
                leave_ground();
            }
        }
    }
    highest_ = feet_.y;
}

void PlayerMovement::hasten_fall(float seconds) {
    if (is_airborne()) {
        airborne_seconds_ += seconds;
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
    return !is_immovable() && feet_.y <= ladder.top.y + ladder_margin &&
           feet_.y >= ladder.bottom.y - body_.height - ladder_margin &&
           (is_near(ladder.bottom) || (is_high_on(ladder) && is_near(ladder.top_exit)));
}

void PlayerMovement::climb(const Ladder& ladder) {
    using Stage = LadderClimb::Stage;
    if (ladder_) {
        ladder_->up = !ladder_->up;
        ladder_->stage = ladder_->stage == Stage::OnLadder ? Stage::OnLadder : Stage::Approaching;
        return;
    }
    ladder_ = LadderClimb{.ladder = ladder, .up = !is_high_on(ladder)};
    forward_speed_ = 0.0F;
    sideways_speed_ = 0.0F;
    push_ = {};
    buoyancy_speed_ = 0.0F;
    in_water_ = swims_ = submerged_ = false;
    grounded_ = false;
    jump_.reset();
    rolling_.reset();
}

void PlayerMovement::leave_ladder(const Paths& paths) {
    ladder_.reset();
    leave_ground();
    if (const auto floor = floor_near(paths, feet_, Walk::max_step_height, floor_snap_distance)) {
        land(*floor);
        landed_fall_.reset();
        last_footing_ = feet_;
    }
}

void PlayerMovement::climb_ladder(float seconds, const Steering& steering, const Paths& paths) {
    using Stage = LadderClimb::Stage;
    auto& [ladder, up, stage] = *ladder_;
    const bool keeps_walking =
        steering.forward && stage == Stage::LeavingTop && floor_near(paths, feet_, 0.0F, floor_snap_distance);
    if ((keeps_walking || steering.back || steering.left || steering.right) &&
        headroom(paths, {body_.radius, 0.0F}, feet_, body_.height) >= body_.height - negligible_speed) {
        leave_ladder(paths);
        return;
    }
    if (stage != Stage::LeavingTop) {
        const float turn = std::remainder(ladder.heading - heading_, heading_units_per_turn);
        heading_ = std::fmod(heading_ + turn - eased(turn, 0.0F, ladder_turn_ease, seconds) +
                                 heading_units_per_turn,
                             heading_units_per_turn);
    }
    if (stage == Stage::OnLadder && up) {
        const float left = ladder.top.y - feet_.y;
        feet_.y += headroom(paths, body_, feet_, std::min(ladder_speed * seconds, left));
        stage = feet_.y >= ladder.top.y - negligible_speed ? Stage::LeavingTop : stage;
        return;
    }
    if (stage == Stage::OnLadder) {
        const float step = ladder_speed * seconds;
        const auto floor = floor_near(paths, feet_, 0.0F, step);
        feet_.y = floor ? floor->height : feet_.y - step;
        // The lower end of a ladder can hang over the ground.
        const bool is_past_end = feet_.y < ladder.bottom.y && !floor_near(paths, feet_, 0.0F, body_.height);
        if (floor || is_past_end) {
            leave_ladder(paths);
        }
        return;
    }
    Vec3 to{ladder.bottom.x, feet_.y, ladder.bottom.z};
    if (stage == Stage::LeavingTop) {
        to = ladder.top_exit;
        const Vec3 over{to.x, to.y + floor_snap_distance, to.z};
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
    if (stage == Stage::Approaching) {
        stage = Stage::OnLadder;
    } else {
        leave_ladder(paths);
    }
}

void PlayerMovement::try_ledge_grab(float step, const Paths& paths) {
    const auto to = ledge_ahead(paths, level::player_number, body_, feet_, heading_, step);
    if (!to) {
        return;
    }
    const float rise = to->y - hand_reach - feet_.y;
    if (const float over = numbers_->ledge_hand_height;
        !swims_ && rise < -over && !floor_near(paths, feet_, 0.0F, over)) {
        return;
    }
    // The drop catches up with the rise at this time in the air, and takes the hands no higher.
    const float pull = numbers_->ledge_rise_pull;
    const float rise_seconds = std::sqrt(ledge_rise / pull) / 2.0F;
    const float since = swims_ ? 0.0F : std::min(airborne_seconds_, rise_seconds);
    const float max_rise = ledge_rise * (rise_seconds - since) - drop_between(pull, since, rise_seconds);
    if (rise > max_rise || headroom(paths, body_, feet_, rise) < rise - negligible_speed) {
        return;
    }
    climb_ = Climbing{feet_, *to};
    airborne_seconds_ = since;
    forward_speed_ = 0.0F;
    sideways_speed_ = 0.0F;
    push_ = {};
    buoyancy_speed_ = 0.0F;
    in_water_ = swims_ = submerged_ = false;
}

// shortcut: when a door carries the ledge off meanwhile, the player still ends where the ledge was; have it go along once
// a door of a level is climbed.
void PlayerMovement::climb_on(float seconds, const Paths& paths) {
    auto& climb = *climb_;
    if (!climb.seconds) {
        const float left = climb.to.y - hand_reach - feet_.y;
        if (left > negligible_speed) {
            const float from = airborne_seconds_;
            airborne_seconds_ += seconds;
            const float drop = drop_between(numbers_->ledge_rise_pull, from, airborne_seconds_);
            const float rise = std::min(ledge_rise * seconds - drop, left);
            const float room = headroom(paths, body_, feet_, rise);
            feet_.y += room;
            if (room < rise - negligible_speed || rise <= 0.0F) {
                break_off();
            }
            return;
        }
        climb.from = feet_;
        climb.seconds = 0.0F;
        jump_.reset();
    }
    *climb.seconds += seconds;
    const float up = share_between(climb_up_start, climb_onto_start, *climb.seconds);
    const float onto = share_between(climb_onto_start, climb_seconds, *climb.seconds);
    feet_ = {std::lerp(climb.from.x, climb.to.x, onto), std::lerp(climb.from.y, climb.to.y, up),
             std::lerp(climb.from.z, climb.to.z, onto)};
    if (*climb.seconds >= climb_seconds) {
        land({climb.to.y});
        landed_fall_.reset();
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
    if (jump_ || ladder_ || rolls() || (!grounded_ && !floor_near(paths, feet_, 0.0F, numbers_->max_jump_clearance))) {
        return;
    }
    Jump jump{.rise = jump_rise,
              .drag = jump_drop * numbers_->jump_drag,
              .forward = steering.forward ? numbers_->forward : numbers_->standing_jump_forward,
              .ease_rising = airborne_ease,
              .ease_descending = descent_ease};
    int required_athletics = 0;
    const bool aside = steering.left != steering.right;
    const float running = can_run(steering) ? numbers_->running : 1.0F;
    if (steering.forward && can_run(steering)) {
        jump.rise = running_jump_rise;
        jump.drag = jump_drop * running_jump_drag;
        jump.forward *= running * running_jump_speed;
    }
    if (aside && !numbers_->hops) {
        const float speed = numbers_->forward * side_jump_share * running;
        jump.rise = running_jump_rise;
        jump.drag = jump_drop * running_jump_drag;
        jump.forward *= diagonal_speed_share;
        jump.sideways = steering.right ? speed : -speed;
        jump.ease_rising = steering.forward ? airborne_ease : side_rise_ease;
        jump.body_turn = body_turn_towards(steering);
    } else if (aside && !steering.forward) {
        required_athletics = hop_athletics;
        jump = {.rise = hop_rise,
                .drag = jump_drop * hop_drag,
                .sideways = steering.right ? hop_speed : -hop_speed,
                .ease_rising = side_rise_ease,
                .ease_descending = descending_hop_ease,
                .motion = steering.right ? Motion::HopsRight : Motion::HopsLeft};
    } else if (steering.back && !steering.forward) {
        required_athletics = numbers_->backflip_athletics;
        jump.rise = backflip_rise;
        jump.drag = jump_drop * numbers_->backflip_drag;
        jump.forward = -numbers_->backflip_speed;
        jump.motion = Motion::Backflips;
    }
    jump.forward *= steering.pace;
    jump.sideways *= steering.pace;
    if (steering.agility.athletics < required_athletics) {
        return;
    }
    leave_ground();
    jump.from = feet_.y;
    jump_ = jump;
    keep_speed_towards(jump.forward, jump.sideways);
}

void PlayerMovement::start_roll(Roll way, const Agility& agility) {
    const int required_athletics =
        way == Roll::Forward ? numbers_->forward_roll_athletics : numbers_->side_roll_athletics;
    if (!grounded_ || rolls() || agility.athletics < required_athletics) {
        return;
    }
    Rolling roll{.left = roll_seconds};
    switch (way) {
    case Roll::Forward: roll.forward = forward_speed(agility); break;
    case Roll::Left:
        roll.motion = Motion::RollsLeft;
        roll.sideways = -numbers_->side_roll_speed;
        break;
    case Roll::Right:
        roll.motion = Motion::RollsRight;
        roll.sideways = numbers_->side_roll_speed;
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
                                 floor_snap_distance);
    const auto floor = floor_near(paths, feet_, Walk::max_step_height, below);
    if (!floor) {
        leave_ground();
        return;
    }
    if (const float step = floor->height - feet_.y; headroom(paths, body_, feet_, step) < step - negligible_speed) {
        feet_ = from;
        return;
    }
    land(*floor);
    last_footing_ = feet_;
}

void PlayerMovement::fly(float seconds, const Paths& paths) {
    const float from = airborne_seconds_;
    airborne_seconds_ += seconds;
    const auto by = velocity() * seconds + push_.step(seconds);
    const auto to = across(by, max_airborne_step_height, paths);
    const bool is_stopped = stopped_short(feet_, by, to);
    feet_ = to;
    float drop = paths.level() != nullptr ? numbers_->fall_drop : numbers_->overworld_fall_drop;
    if (forces_.is_in_whirl) {
        drop = whirl_drop;
    } else if (jump_) {
        drop = jump_->drag;
    } else if (forces_.levitates) {
        drop = numbers_->levitation_drop;
    }
    const float climb = (jump_ ? jump_->rise * seconds : 0.0F) - drop_between(drop, from, airborne_seconds_);
    const auto moved = climbed(paths, body_, feet_, climb, max_airborne_step_height);
    if (moved.floor) {
        land(*moved.floor);
        return;
    }
    feet_ = moved.feet;
    highest_ = std::max(highest_, feet_.y);
    if (moved.hits_head) {
        jump_.reset();
        airborne_seconds_ = 0.0F;
    }
    if (highest_ - feet_.y > roll_end_fall) {
        rolling_.reset();
    }
    if (highest_ - feet_.y > world_limit) {
        feet_ = last_footing_;
        land({feet_.y});
        landed_fall_.reset();
    }
    if (is_stopped && jump_ && jump_->motion == Motion::Jumps) {
        try_ledge_grab(std::hypot(by.x, by.z), paths);
    }
}

void PlayerMovement::swim(float seconds, float depth, const Paths& paths) {
    const float float_at = feet_.y + depth - body_.height * swim_depth_share;
    // Nobody climbs on the overworld, so there a jump takes it straight onto a bank as high as the jump goes.
    const float reaches = buoyancy_speed_ > 0.0F && paths.level() == nullptr ? jump_in_water / water_jump_ease
                                                                             : Walk::max_step_height;
    const auto by = velocity() * (numbers_->in_water * seconds) + push_.step(seconds) * push_in_water;
    const auto to = across(by, reaches, paths);
    const bool is_stopped = stopped_short(feet_, by, to);
    feet_ = to;
    if (is_stopped && buoyancy_speed_ > 0.0F && !submerged_ && is_moving_ahead()) {
        try_ledge_grab(std::hypot(by.x, by.z), paths);
        if (climb_) {
            return;
        }
    }
    float climb = -pitch_ * forward_speed_ / 256.0F * seconds;
    if (!submerged_ && !forces_.is_pulled_under) {
        climb = std::min(climb + surface_rise * seconds, std::max(float_at - feet_.y, -drift * seconds));
    } else if (std::hypot(forward_speed_, sideways_speed_) < min_walking_speed) {
        climb -= drift * seconds;
    }
    climb += buoyancy_speed_ * seconds;
    buoyancy_speed_ = eased(buoyancy_speed_, 0.0F, water_jump_ease, seconds);
    if (buoyancy_speed_ < drift) {
        buoyancy_speed_ = 0.0F;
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
        return ladder_->stage == LadderClimb::Stage::OnLadder ? Motion::ClimbsLadder : Motion::Walks;
    }
    if (swims_) {
        const bool goes = steering.forward != steering.back || steering.left != steering.right;
        return goes ? Motion::Swims : Motion::Stands;
    }
    if (!grounded_) {
        // The way down of a backflip alone is deeper than a fall that looks like one.
        const bool falls = highest_ - feet_.y > visible_fall && (!jump_ || feet_.y < jump_->from);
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
    const float min_coasting_speed = motion_ == Motion::Runs ? 2.0F * min_walking_speed : min_walking_speed;
    return walked && std::hypot(forward_speed_, sideways_speed_) > min_coasting_speed ? motion_ : Motion::Stands;
}

void PlayerMovement::step(float seconds, const Steering& steering, const Paths& paths) {
    if (climb_) {
        climb_on(seconds, paths);
        return;
    }
    if (ladder_) {
        climb_ladder(seconds, steering, paths);
        return;
    }
    ease_speeds(seconds, steering);
    const float depth = depth_in(Liquid::Water, paths, body_, feet_);
    in_water_ = depth > 0.0F;
    const bool swam = swims_;
    swims_ = depth >= body_.height * swim_depth_share - (swam ? swimmer_slack : 0.0F);
    submerged_ = depth >= body_.height;
    const bool falls = !grounded_ && !swam && !in_water_;
    const float fall_start_height = highest_;
    if (swims_) {
        if (!swam) {
            jump_.reset();
            rolling_.reset();
            buoyancy_speed_ = 0.0F;
        }
        grounded_ = false;
        swim(seconds, depth, paths);
    } else {
        if (swam) {
            leave_ground();
        }
        const auto from = feet_;
        grounded_ ? walk(seconds, paths) : fly(seconds, paths);
        // A roll ends at what stops it.
        if (rolls() && std::hypot(feet_.x - from.x, feet_.z - from.z) < min_walking_speed * seconds) {
            rolling_->left = 0.0F;
        }
    }
    if (rolling_ && (rolling_->left -= seconds) <= -seconds_after_roll) {
        rolling_.reset();
    }
    const float lava = depth_in(Liquid::Lava, paths, body_, feet_);
    if (const float into = falls ? std::max(lava, depth_in(Liquid::Water, paths, body_, feet_)) : 0.0F;
        into > 0.0F && fall_start_height - (feet_.y + into) >= min_fall_into_liquid) {
        landed_in_liquid_ = true;
    }
    if (lava > 0.0F) {
        land({feet_.y + lava + lava_clearance});
    }
}

void PlayerMovement::update(float seconds, const Steering& steering, const Paths& paths) {
    landed_fall_.reset();
    landed_in_liquid_ = false;
    pitch_ = std::clamp(pitch_ + steering.pitch, numbers_->min_pitch, numbers_->max_pitch);
    if (can_turn()) {
        heading_ = std::fmod(heading_ + steering.turn + 2.0F * heading_units_per_turn, heading_units_per_turn);
    }
    if (forces_.is_carried) {
        // The time in the air runs on (1.5C `00542dd0`): the fall after the carry starts fast.
        airborne_seconds_ += grounded_ ? 0.0F : seconds;
        jump_.reset();
        rolling_.reset();
        forward_speed_ = sideways_speed_ = 0.0F;
        motion_ = Motion::Stands;
        return;
    }
    if (steering.rolls) {
        start_roll(*steering.rolls, steering.agility);
    }
    if (steering.jumps) {
        if (swims_) {
            buoyancy_speed_ = jump_in_water;
        } else {
            take_off(steering, paths);
        }
    }
    for (float left = seconds; left > 0.0F;) {
        const float taken = std::min(left, max_time_step);
        left -= taken;
        const float height = feet_.y;
        step(taken, steering, paths);
        turn_body(taken, steering);
        tilt_body(taken, steering);
        if (grounded_) {
            behind_ = std::clamp(behind_ + feet_.y - height, 0.0F, max_behind);
        }
        behind_ = std::max(behind_ - std::max(behind_, min_catch_up_distance) * catching_up * taken, 0.0F);
    }
    motion_ = motion_now(steering);
}

} // namespace odl::simulation
