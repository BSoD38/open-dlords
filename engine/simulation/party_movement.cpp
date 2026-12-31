#include "engine/simulation/party_movement.h"

#include "engine/level/creatures.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace odl::simulation {

namespace {

using formats::Vec3;

constexpr float longest_step = 1.0F / 60.0F;

// World units a second (1.5C `00490ad0`).
constexpr float forward_speed = 2688.0F;
constexpr float running = 1.75F;
constexpr float back_speed = 960.0F;
constexpr float sideways_speed = 1500.0F;
constexpr float sideways_on_the_move = 0.5F;
// The speed factor of a member without the skill, for moving backwards and for moving only sideways.
constexpr float nimbleness = 1.1F;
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
// The swimming animation climbs, so the body leans forward by this much more than the look (1.5C `00490760`, Steam
// `004af370`). The tilt changes at `body_turn_rate`.
constexpr float tilt_at_a_level_look = 64.0F;
constexpr float most_tilt = 256.0F;
// The minimum speed when it starts to move: 16 units per frame at 30 frames per second.
constexpr float least_speed = 480.0F;
constexpr float next_to_nothing = 1.0F;
// With no movement key held, it still counts as walking while faster than this, or twice this after a run.
constexpr float stands_below = 150.0F;
// How fast a speed approaches the wanted speed: the share of the difference per second.
constexpr float ease_on_the_ground = 5.0F;
constexpr float ease_in_the_air = 6.0F;
constexpr float ease_of_a_descent = 2.0F;
constexpr float in_water = 0.66F;
constexpr float push_in_water = 0.5F;

// The highest step that it can get onto while in the air.
constexpr float highest_step_in_the_air = 384.0F;
// Even at low speed, it stays on a floor that drops by up to this much.
constexpr float keeps_to_the_floor = 32.0F;

// Jumps: the upward speeds, in world units per second, and the shares of `drop_in_a_jump` that pull a jump down.
constexpr float rise_of_a_jump = 2560.0F;
constexpr float rise_of_a_running_jump = 3200.0F;
constexpr float speed_of_a_running_jump = 1.35F;
constexpr float drag_of_a_jump = 0.8F;
constexpr float drag_of_a_running_jump = 0.65F;
constexpr float drop_in_a_jump = 4096.0F;
constexpr float drop_in_a_fall = 12288.0F;
constexpr float jumps_from = 256.0F;

// It slides on ground that is steeper than 45 degrees.
constexpr float steepest = 0.7071F;
constexpr float slide_speed = 8192.0F;
constexpr float longest_slide = 0.5F;

// It swims when the water surface is higher than this share of its height.
constexpr float swims_from = 0.8F;
constexpr float drift = 500.0F;
// Only a member that looks far down swims down faster than this (1.5C `005419f0`, Steam `00575b10`).
constexpr float rise_at_the_surface = 3.0F * drift;
constexpr float jump_in_water = 3072.0F;
constexpr float ease_of_a_jump_in_water = 2.0F;
// A member that already swims keeps swimming until the water is this much lower. This stops rounding from switching
// it between standing and swimming.
constexpr float slack_of_a_swimmer = 128.0F;
constexpr float over_lava = 16.0F;

// After a step up, it is drawn at most this far below its feet, and this is how fast it catches up.
constexpr float most_behind = 192.0F;
constexpr float least_to_catch_up_by = 1556.0F;
constexpr float catching_up = 1.5F;

constexpr float recognised_as_a_fall = 512.0F;
constexpr float out_of_the_world = 65536.0F;

float eased(float value, float target, float ease, float seconds) {
    return target + (value - target) * std::exp(-ease * seconds);
}

// The distance fallen between two moments of a fall. The fall speed is `drop` times the square of twice the time.
float drop_between(float drop, float from, float to) {
    return drop * 4.0F / 3.0F * (to * to * to - from * from * from);
}

} // namespace

PartyMovement::PartyMovement(const Vec3& feet, float heading, const Body& body)
    : feet_(feet), body_(body), heading_(heading), highest_(feet.y), last_footing_(feet) {}

Vec3 PartyMovement::velocity() const {
    const float angle = heading_ * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const float x = std::sin(angle);
    const float z = std::cos(angle);
    return {x * forward_speed_ + z * sideways_speed_, 0.0F, z * forward_speed_ - x * sideways_speed_};
}

float PartyMovement::depth_in(Liquid liquid, const Paths& paths) const {
    const auto is_in = [&](float height) {
        return paths.liquid_at({feet_.x, feet_.y + height, feet_.z}) == liquid;
    };
    if (!is_in(0.0F)) {
        return 0.0F;
    }
    float under = 0.0F;
    float over = body_.height;
    if (is_in(over)) {
        return over;
    }
    constexpr int halvings = 12;
    for (int i = 0; i < halvings; ++i) {
        const float middle = (under + over) / 2.0F;
        (is_in(middle) ? under : over) = middle;
    }
    return under;
}

void PartyMovement::ease_speeds(float seconds, const Steering& steering) {
    if (steering.charges_to && !jump_ && !in_the_air()) {
        constexpr float speed_of_a_charge = 24576.0F;
        const auto& to = *steering.charges_to;
        heading_ = heading_towards(feet_, to);
        forward_speed_ = std::min(std::hypot(to.x - feet_.x, to.z - feet_.z) / seconds, speed_of_a_charge);
        sideways_speed_ = 0.0F;
        charges_ = true;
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
        ease = rises ? ease_in_the_air : ease_of_a_descent;
        forward = rises ? jump_->speed : 0.0F;
    } else {
        const bool on_the_move = steering.forward != steering.back;
        if (on_the_move) {
            forward = steering.back ? -back_speed * nimbleness : forward_speed * (can_run(steering) ? running : 1.0F);
        }
        if (steering.left != steering.right) {
            const bool diagonal = steering.runs_diagonally && on_the_move && !steering.back;
            if (diagonal) {
                forward *= share_on_a_diagonal;
            }
            const float speed = diagonal ? forward : sideways_speed * (on_the_move ? sideways_on_the_move : nimbleness);
            sideways = steering.right ? speed : -speed;
        }
        forward *= steering.pace;
        sideways *= steering.pace;
    }
    const auto ease_one = [&](float& speed, float target) {
        speed = eased(speed, target, ease, seconds);
        const float least = std::min(least_speed, std::abs(target));
        if (speed * target >= 0.0F && std::abs(speed) < least) {
            speed = std::copysign(least, target);
        } else if (std::abs(speed) < next_to_nothing) {
            speed = 0.0F;
        }
    };
    ease_one(forward_speed_, forward);
    ease_one(sideways_speed_, sideways);
}

void PartyMovement::turn_the_body(float seconds, const Steering& steering) {
    const bool diagonal = steering.runs_diagonally && !steering.back;
    float wanted = 0.0F;
    if (!jump_ && !in_the_air() && steering.left != steering.right && steering.forward != steering.back) {
        const float forwards = diagonal ? body_turn_on_a_diagonal : body_turn_going_forward;
        const float to_its_side = steering.back ? -body_turn_going_back : forwards;
        wanted = steering.right ? to_its_side : -to_its_side;
    }
    const float left = wanted - body_turn_;
    const float ease = diagonal ? body_turn_ease_on_a_diagonal * std::abs(left) : 0.0F;
    const float most = std::max(body_turn_rate, ease) * seconds;
    body_turn_ += std::clamp(left, -most, most);
}

void PartyMovement::tilt_the_body(float seconds, const Steering& steering) {
    float wanted = 0.0F;
    if (submerged_ && steering.forward) {
        wanted = std::clamp(look_ + tilt_at_a_level_look, 0.0F, most_tilt);
    } else if (submerged_ && steering.tilts_under_water) {
        wanted = look_;
    }
    const float most = body_turn_rate * seconds;
    tilt_ += std::clamp(wanted - tilt_, -most, most);
}

Vec3 PartyMovement::across(const Vec3& by, float highest_step, const Paths& paths) const {
    const auto to = slide(paths, body_, feet_, by, highest_step);
    return out_of_the_way(paths, level::first_party_member, body_, feet_, to, highest_step).value_or(feet_);
}

void PartyMovement::leave_the_ground() {
    grounded_ = false;
    in_the_air_for_ = 0.0F;
    highest_ = feet_.y;
    sliding_ = 0.0F;
}

void PartyMovement::land(const Floor& floor) {
    if (!grounded_) {
        landed_after_ = std::max(highest_ - floor.height, 0.0F);
    }
    feet_.y = floor.height;
    floor_normal_ = floor.normal;
    grounded_ = true;
    jump_.reset();
}

void PartyMovement::take_off(const Steering& steering, const Paths& paths) {
    if (jump_ || (!grounded_ && !floor_near(paths, feet_, 0.0F, jumps_from))) {
        return;
    }
    const bool runs = steering.forward && can_run(steering);
    leave_the_ground();
    // A standing jump also goes forward.
    jump_ = runs ? Jump{rise_of_a_running_jump, drop_in_a_jump * drag_of_a_running_jump,
                        forward_speed * running * speed_of_a_running_jump}
                 : Jump{rise_of_a_jump, drop_in_a_jump * drag_of_a_jump, forward_speed};
    sideways_speed_ = 0.0F;
}

void PartyMovement::walk(float seconds, const Paths& paths) {
    auto by = velocity() * seconds + push_.step(seconds);
    const auto& up = floor_normal_;
    // By how much the ground rises on the way.
    const float rise = -(by.x * up.x + by.z * up.z) / up.y;
    const float length = std::hypot(by.x, by.z);
    if (length > 0.0F && (rise > 0.0F || paths.level() != nullptr)) {
        by = by * (length / std::hypot(length, rise));
    }
    if (up.y <= steepest) {
        sliding_ = std::min(sliding_ + seconds, longest_slide);
        const float slid = slide_speed * 2.0F * sliding_ * steepest * seconds;
        const float slope = std::hypot(up.x, up.z);
        by = by + Vec3{up.x, 0.0F, up.z} * (slid / slope);
    } else {
        sliding_ = 0.0F;
    }
    const auto from = feet_;
    feet_ = across(by, Walk::highest_step, paths);
    const float below = std::max(std::hypot(feet_.x - from.x, feet_.z - from.z) / std::max(up.y, steepest / 2.0F),
                                 keeps_to_the_floor);
    const auto floor = floor_near(paths, feet_, Walk::highest_step, below);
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

void PartyMovement::fly(float seconds, const Paths& paths) {
    const float from = in_the_air_for_;
    in_the_air_for_ += seconds;
    feet_ = across(velocity() * seconds + push_.step(seconds), highest_step_in_the_air, paths);
    const float climb = jump_ ? jump_->rise * seconds - drop_between(jump_->drag, from, in_the_air_for_)
                              : -drop_between(drop_in_a_fall, from, in_the_air_for_);
    if (climb > 0.0F) {
        const float room = headroom(paths, body_, feet_, climb);
        feet_.y += room;
        highest_ = std::max(highest_, feet_.y);
        if (room < climb - next_to_nothing) {
            jump_.reset();
            in_the_air_for_ = 0.0F;
        }
        return;
    }
    if (const auto floor = floor_near(paths, feet_, highest_step_in_the_air, std::max(-climb, next_to_nothing))) {
        if (const float step = floor->height - feet_.y;
            headroom(paths, body_, feet_, step) >= step - next_to_nothing) {
            land(*floor);
            return;
        }
    }
    feet_ = fallen(paths, feet_, -climb);
    if (highest_ - feet_.y > out_of_the_world) {
        feet_ = last_footing_;
        land({feet_.y});
        landed_after_.reset();
    }
}

void PartyMovement::swim(float seconds, float depth, const Paths& paths) {
    const float float_at = feet_.y + depth - body_.height * swims_from;
    // shortcut: a jump takes it out of the water onto a bank as high as the jump goes; have it pull itself up once it
    // can climb ledges.
    const float reaches = buoyed_up_ > 0.0F ? jump_in_water / ease_of_a_jump_in_water : Walk::highest_step;
    feet_ = across(velocity() * (in_water * seconds) + push_.step(seconds) * push_in_water, reaches, paths);
    float climb = -look_ * forward_speed_ / 256.0F * seconds;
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

PartyMovement::Motion PartyMovement::motion_now(const Steering& steering) const {
    if (swims_) {
        const bool goes = steering.forward != steering.back || steering.left != steering.right;
        return goes ? Motion::Swims : Motion::Stands;
    }
    if (jump_) {
        return Motion::Jumps;
    }
    if (!grounded_) {
        return highest_ - feet_.y > recognised_as_a_fall ? Motion::Falls : motion_;
    }
    if (steering.forward != steering.back) {
        return steering.back ? Motion::StepsBack : can_run(steering) ? Motion::Runs : Motion::Walks;
    }
    if (steering.left != steering.right) {
        return steering.right ? Motion::StepsRight : Motion::StepsLeft;
    }
    const bool walked = motion_ != Motion::Jumps && motion_ != Motion::Falls && motion_ != Motion::Swims;
    const float coasts_from = motion_ == Motion::Runs ? 2.0F * stands_below : stands_below;
    return walked && std::hypot(forward_speed_, sideways_speed_) > coasts_from ? motion_ : Motion::Stands;
}

void PartyMovement::step(float seconds, const Steering& steering, const Paths& paths) {
    ease_speeds(seconds, steering);
    const float depth = depth_in(Liquid::Water, paths);
    in_water_ = depth > 0.0F;
    const bool swam = swims_;
    swims_ = depth >= body_.height * swims_from - (swam ? slack_of_a_swimmer : 0.0F);
    submerged_ = depth >= body_.height;
    if (swims_) {
        if (!swam) {
            jump_.reset();
            buoyed_up_ = 0.0F;
        }
        grounded_ = false;
        swim(seconds, depth, paths);
    } else {
        if (swam) {
            leave_the_ground();
        }
        grounded_ ? walk(seconds, paths) : fly(seconds, paths);
    }
    if (const float lava = depth_in(Liquid::Lava, paths); lava > 0.0F) {
        land({feet_.y + lava + over_lava});
    }
}

void PartyMovement::update(float seconds, const Steering& steering, const Paths& paths) {
    landed_after_.reset();
    look_ = std::clamp(look_ + steering.look, highest_look, lowest_look);
    if (can_turn()) {
        heading_ = std::fmod(heading_ + steering.turn + 2.0F * heading_units_per_turn, heading_units_per_turn);
    }
    if (steering.jumps) {
        if (swims_) {
            buoyed_up_ = jump_in_water;
        } else {
            take_off(steering, paths);
        }
    }
    for (float left = seconds; left > 0.0F;) {
        const float taken = std::min(left, longest_step);
        left -= taken;
        const float height = feet_.y;
        step(taken, steering, paths);
        turn_the_body(taken, steering);
        tilt_the_body(taken, steering);
        if (grounded_) {
            behind_ = std::clamp(behind_ + feet_.y - height, 0.0F, most_behind);
        }
        behind_ = std::max(behind_ - std::max(behind_, least_to_catch_up_by) * catching_up * taken, 0.0F);
    }
    motion_ = motion_now(steering);
}

} // namespace odl::simulation
