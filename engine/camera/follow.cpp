#include "engine/camera/follow.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace odl::camera {

namespace {

using formats::Vec3;

constexpr float units_per_turn = 1024.0F;
constexpr float distance_of_a_step = 256.0F;
constexpr float height_of_the_focus = 1580.0F;
constexpr float height_under_a_ceiling = 512.0F;
constexpr float max_raise = 768.0F;
// The height the camera looks at, as a fraction of the player's height.
constexpr float looked_at = 0.825F;
constexpr float too_far_to_move = 16384.0F;
constexpr float margin = 200.0F;
constexpr float over_the_ground = 256.0F;
constexpr float from_the_surface = 200.0F;
constexpr float farther_in_a_swing = 1024.0F;
constexpr float swing_of_a_walk = 4.0F;

// Exponential easing rates per second: the remaining difference is multiplied by exp(-rate * seconds). The rates of
// the yaw, the pitch and the tilt are those at a smoothing of 50.
constexpr float ease_of_yaw = 8.0F;
constexpr float ease_of_pitch = 12.0F;
constexpr float ease_of_zoom = 7.5F;
constexpr float ease_of_distance = 4.0F;
constexpr float ease_of_raise = 2.5F;
constexpr float ease_of_place = 14.0F;
constexpr float ease_of_tilt = 24.0F;
constexpr float ease_of_tilt_on_the_overworld = 4.0F;
// The remaining swing is multiplied by 0.9 per frame at 60 frames a second.
constexpr float ease_of_swing = 6.3F;

float eased(float value, float target, float ease, float seconds) {
    return target + (value - target) * std::exp(-ease * seconds);
}

float radians(float units) { return units * 2.0F * std::numbers::pi_v<float> / units_per_turn; }

// The camera's offset from its focus point: behind the player and above. Looking up lowers the camera more slowly.
Vec3 behind(float yaw, float pitch, float distance) {
    const float along = std::cos(radians(pitch < 0.0F ? pitch * 0.75F : pitch)) * distance;
    const float up = std::sin(radians(pitch < 0.0F ? pitch * 0.5F : pitch)) * distance;
    return {-std::sin(radians(yaw)) * along, up, -std::cos(radians(yaw)) * along};
}

// The fraction, 0 to 1, of the distance from `focus` to `place` that has room for the camera, including what it sees at
// its edges. The check extends `margin` past `place`. Otherwise something just behind `place` would block the camera
// in one frame and not in the next (1.5C `0050c4d0`).
float room_on_path(const Vec3& focus, const Vec3& place, const Barriers& barriers) {
    const auto offset = place - focus;
    const float distance = length(offset);
    if (!barriers.obstacle || distance <= 0.0F) {
        return 1.0F;
    }
    const auto ahead = offset * (1.0F / distance);
    const float flat = std::hypot(offset.x, offset.z);
    const Vec3 right = flat > 0.0F ? Vec3{offset.z / flat, 0.0F, -offset.x / flat} : Vec3{1.0F, 0.0F, 0.0F};
    const Vec3 up = cross(ahead, right);
    float room = distance + margin;
    const auto end = focus + ahead * room;
    for (const auto& [across, over] : std::initializer_list<std::pair<float, float>>{
             {0.0F, 0.0F}, {-margin, -margin}, {margin, -margin}, {-margin, margin}, {margin, margin}}) {
        if (const auto hit = barriers.obstacle(focus, end + right * across + up * over)) {
            room = std::min(room, dot(*hit - focus, ahead));
        }
    }
    return std::max(room - margin, 0.0F) / distance;
}

// Moves a position away from the water surface, to the side that the player's head is on.
void keep_off_the_surface(Vec3& place, const Vec3& head, const Barriers& barriers) {
    if (!barriers.under_water) {
        return;
    }
    const bool below = barriers.under_water(head);
    const float off = below ? -from_the_surface : from_the_surface;
    auto outside = place - Vec3{0.0F, off, 0.0F};
    if (barriers.under_water(outside) == below) {
        return;
    }
    auto inside = head;
    constexpr int halvings = 12;
    for (int i = 0; i < halvings; ++i) {
        const auto middle = (inside + outside) * 0.5F;
        (barriers.under_water(middle) == below ? inside : outside) = middle;
    }
    place.y = inside.y + off;
}

} // namespace

void FollowCamera::zoom(float steps) {
    wanted_distance_ = std::clamp(wanted_distance_ - steps * distance_of_a_step, min_distance, max_distance);
}

Vec3 FollowCamera::ahead() const {
    return {std::cos(tilt_) * std::sin(facing_), std::sin(tilt_), std::cos(tilt_) * std::cos(facing_)};
}

void FollowCamera::update(float seconds, const Followed& whom, const Barriers& barriers, bool holds) {
    const bool at_once = !placed_ || length(whom.feet - feet_) > too_far_to_move;
    const bool stiff = at_once || handling_.stiff;
    const auto follow = [&](float& value, float target, float ease, bool now) {
        value = now ? target : eased(value, target, ease, seconds);
    };
    // 2 at a smoothing of 0, 1 at 50, 0 at 100.
    const float slack = static_cast<float>(100U - std::min(handling_.smoothing, 100U)) / 50.0F;
    const float angle_speed = slack > 1.0F ? std::pow(slack, 5.0F) : (1.0F + slack) / 2.0F;
    const float tilt_speed = 1.0F + 4.0F * std::max(slack - 1.0F, 0.0F);
    placed_ = true;
    feet_ = whom.feet;
    if (!holds && !handling_.orbits) {
        swing_ = at_once ? 0.0F : eased(swing_, 0.0F, ease_of_swing, seconds);
    }
    const float turn = std::remainder(whom.heading + swing_ - yaw_, units_per_turn);
    yaw_ = std::remainder(yaw_ + (stiff ? turn : turn - eased(turn, 0.0F, ease_of_yaw * angle_speed, seconds)),
                          units_per_turn);
    follow(pitch_, whom.pitch, ease_of_pitch * angle_speed, stiff);
    follow(zoomed_, wanted_distance_, ease_of_zoom, at_once);
    const float farther =
        handling_.orbits
            ? 0.0F
            : std::min(std::abs(swing_) * (whom.walks_forward ? swing_of_a_walk : 1.0F), farther_in_a_swing);
    follow(distance_, zoomed_ + farther, ease_of_distance, at_once);

    const Vec3 chest{whom.feet.x, whom.feet.y + height_under_a_ceiling, whom.feet.z};
    const Vec3 head{whom.feet.x, whom.feet.y + whom.height, whom.feet.z};
    const auto focus_raised_by = [&](float raise) {
        Vec3 focus{whom.feet.x, whom.feet.y + height_of_the_focus + raise, whom.feet.z};
        const auto over_it = focus + Vec3{0.0F, margin, 0.0F};
        if (const auto ceiling = barriers.obstacle ? barriers.obstacle(chest, over_it) : std::nullopt) {
            focus.y = std::max(ceiling->y - margin, chest.y);
        }
        keep_off_the_surface(focus, head, barriers);
        return focus;
    };
    // The raise depends on the room at the unraised position and the full zoom distance. With the current distance it
    // would oscillate without end: rise over a low wall, move back out, come down and be blocked again.
    const auto unraised = focus_raised_by(0.0F);
    const float room = room_on_path(unraised, unraised + behind(yaw_, pitch_, zoomed_), barriers);
    follow(raise_, (1.0F - room) * max_raise, ease_of_raise, at_once);
    const auto focus = focus_raised_by(raise_);
    distance_ *= room_on_path(focus, focus + behind(yaw_, pitch_, distance_), barriers);
    const auto place = focus + behind(yaw_, pitch_, distance_);
    if (stiff) {
        position_ = place;
    } else {
        position_ = place + (position_ - place) * std::exp(-ease_of_place * seconds);
        position_ = focus + (position_ - focus) * room_on_path(focus, position_, barriers);
    }
    keep_off_the_surface(position_, head, barriers);
    if (barriers.ground) {
        position_.y = std::max(position_.y, barriers.ground(position_) + over_the_ground);
    }

    const Vec3 aim{whom.feet.x, whom.feet.y + whom.height * looked_at + raise_, whom.feet.z};
    const auto offset = aim - position_;
    const float flat = std::hypot(offset.x, offset.z);
    if (flat > 1.0F) {
        facing_ = std::atan2(offset.x, offset.z);
    }
    follow(tilt_, std::atan2(offset.y, flat),
           (barriers.ground && !whom.in_the_air ? ease_of_tilt_on_the_overworld : ease_of_tilt) * tilt_speed, stiff);
}

} // namespace odl::camera
