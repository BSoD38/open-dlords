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
constexpr float most_raise = 768.0F;
// Of the member's height, where it looks.
constexpr float looked_at = 0.825F;
constexpr float too_far_to_move = 16384.0F;
constexpr float margin = 200.0F;
constexpr float over_the_ground = 256.0F;
constexpr float from_the_surface = 200.0F;
constexpr float farther_in_a_swing = 1024.0F;
constexpr float swing_of_a_walk = 4.0F;

// What a second takes off the way that is left, for each.
constexpr float ease_of_yaw = 8.0F;
constexpr float ease_of_pitch = 12.0F;
constexpr float ease_of_zoom = 7.5F;
constexpr float ease_of_distance = 4.0F;
constexpr float ease_of_raise = 2.5F;
constexpr float ease_of_place = 14.0F;
constexpr float ease_of_tilt = 24.0F;
constexpr float ease_of_tilt_in_the_open = 4.0F;
// 0.9 a frame, at 60 frames a second.
constexpr float ease_of_swing = 6.3F;

float eased(float value, float target, float ease, float seconds) {
    return target + (value - target) * std::exp(-ease * seconds);
}

float radians(float units) { return units * 2.0F * std::numbers::pi_v<float> / units_per_turn; }

// Behind the member and over it. Looking up brings the camera down more slowly.
Vec3 behind(float yaw, float pitch, float distance) {
    const float along = std::cos(radians(pitch < 0.0F ? pitch * 0.75F : pitch)) * distance;
    const float up = std::sin(radians(pitch < 0.0F ? pitch * 0.5F : pitch)) * distance;
    return {-std::sin(radians(yaw)) * along, up, -std::cos(radians(yaw)) * along};
}

// For how much of the way from the focus to a place the camera has room, itself and what it sees at
// its edges.
float room_on_the_way(const Vec3& focus, const Vec3& place, const Barriers& barriers) {
    const auto way = place - focus;
    const float distance = length(way);
    if (!barriers.obstacle || distance <= 0.0F) {
        return 1.0F;
    }
    const float flat = std::hypot(way.x, way.z);
    const Vec3 right = flat > 0.0F ? Vec3{way.z / flat, 0.0F, -way.x / flat} : Vec3{1.0F, 0.0F, 0.0F};
    const Vec3 up = cross(way * (1.0F / distance), right);
    float share = 1.0F;
    for (const auto& [across, over] : std::initializer_list<std::pair<float, float>>{
             {0.0F, 0.0F}, {-margin, -margin}, {margin, -margin}, {-margin, margin}, {margin, margin}}) {
        const auto to = place + right * across + up * over;
        if (const auto hit = barriers.obstacle(focus, to)) {
            const float reached = length(*hit - focus);
            share = std::min(share, std::max(reached - margin, 0.0F) / length(to - focus));
        }
    }
    return share;
}

} // namespace

void FollowCamera::zoom(float steps) {
    wanted_distance_ = std::clamp(wanted_distance_ - steps * distance_of_a_step, nearest, farthest);
}

Vec3 FollowCamera::ahead() const {
    return {std::cos(tilt_) * std::sin(facing_), std::sin(tilt_), std::cos(tilt_) * std::cos(facing_)};
}

void FollowCamera::update(float seconds, const Followed& whom, const Barriers& barriers, bool holds) {
    const bool at_once = !placed_ || length(whom.feet - feet_) > too_far_to_move;
    const auto follow = [&](float& value, float target, float ease) {
        value = at_once ? target : eased(value, target, ease, seconds);
    };
    placed_ = true;
    feet_ = whom.feet;
    if (!holds) {
        swing_ = at_once ? 0.0F : eased(swing_, 0.0F, ease_of_swing, seconds);
    }
    const float turn = std::remainder(whom.heading + swing_ - yaw_, units_per_turn);
    yaw_ = std::remainder(yaw_ + (at_once ? turn : turn - eased(turn, 0.0F, ease_of_yaw, seconds)), units_per_turn);
    follow(pitch_, whom.look, ease_of_pitch);
    follow(zoomed_, wanted_distance_, ease_of_zoom);
    const float farther =
        std::min(std::abs(swing_) * (whom.walks_forward ? swing_of_a_walk : 1.0F), farther_in_a_swing);
    follow(distance_, zoomed_ + farther, ease_of_distance);
    follow(raise_, std::clamp(1.0F - distance_ / zoomed_, 0.0F, 1.0F) * most_raise, ease_of_raise);

    Vec3 focus{whom.feet.x, whom.feet.y + height_of_the_focus + raise_, whom.feet.z};
    const Vec3 chest{whom.feet.x, whom.feet.y + height_under_a_ceiling, whom.feet.z};
    if (const auto ceiling = barriers.obstacle ? barriers.obstacle(chest, focus) : std::nullopt) {
        focus.y = std::max(ceiling->y - margin, chest.y);
    }
    distance_ *= room_on_the_way(focus, focus + behind(yaw_, pitch_, distance_), barriers);
    const auto place = focus + behind(yaw_, pitch_, distance_);
    if (at_once) {
        position_ = place;
    } else {
        position_ = place + (position_ - place) * std::exp(-ease_of_place * seconds);
        position_ = focus + (position_ - focus) * room_on_the_way(focus, position_, barriers);
    }
    if (barriers.under_water && barriers.under_water(position_) != barriers.under_water(focus)) {
        const bool from_below = barriers.under_water(focus);
        auto inside = focus;
        auto outside = position_;
        constexpr int halvings = 12;
        for (int i = 0; i < halvings; ++i) {
            const auto middle = (inside + outside) * 0.5F;
            (barriers.under_water(middle) == from_below ? inside : outside) = middle;
        }
        position_.y = inside.y + (from_below ? -from_the_surface : from_the_surface);
    }
    if (barriers.ground) {
        position_.y = std::max(position_.y, barriers.ground(position_) + over_the_ground);
    }

    const Vec3 aim{whom.feet.x, whom.feet.y + whom.height * looked_at + raise_, whom.feet.z};
    const auto way = aim - position_;
    const float flat = std::hypot(way.x, way.z);
    if (flat > 1.0F) {
        facing_ = std::atan2(way.x, way.z);
    }
    follow(tilt_, std::atan2(way.y, flat),
           barriers.ground && !whom.in_the_air ? ease_of_tilt_in_the_open : ease_of_tilt);
}

} // namespace odl::camera
