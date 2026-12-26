#include "engine/effects/lit_effects.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace odl::effects {

namespace {

using formats::Vec3;

constexpr float missile_speed = 8192.0F;
constexpr float fast_missile_speed = 10240.0F;
constexpr float orb_speed = 2536.0F;
constexpr float orb_seconds = 5.0F;
constexpr float orb_seconds_once_stopped = 0.4F;
constexpr float swirl_seconds = 3.0F;
constexpr float flare_seconds = 1.35F;
constexpr float flare_fading_seconds = 1.0F;
constexpr float flare_over_a_swirl = 2048.0F;
constexpr float nearer_the_camera = 256.0F;

Vec3 along(const Vec3& from, const Vec3& direction, float distance) {
    return {from.x + direction.x * distance, from.y + direction.y * distance, from.z + direction.z * distance};
}

float distance_between(const Vec3& a, const Vec3& b) {
    return std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
}

// The game moves the point along the line from the camera, and past the camera when the
// point is nearer to it than the step.
Vec3 moved_towards(const Vec3& camera, const Vec3& point) {
    const float distance = distance_between(camera, point);
    if (!(distance > 0.0F)) {
        return point;
    }
    const float left = (distance - nearer_the_camera) / distance;
    return {camera.x + (point.x - camera.x) * left, camera.y + (point.y - camera.y) * left,
            camera.z + (point.z - camera.z) * left};
}

} // namespace

Life life_of(LitKind kind, unsigned burst_frames) {
    switch (kind) {
    case LitKind::Burst: {
        const float seconds = static_cast<float>(burst_frames) * seconds_per_burst_frame;
        return {0.0F, seconds, seconds * 0.5F, std::nullopt};
    }
    case LitKind::FireMissile:
        return {missile_speed, std::nullopt, 0.0F, LitKind::Burst};
    case LitKind::Bolt:
        return {fast_missile_speed, std::nullopt, 0.0F, LitKind::Flare};
    case LitKind::Orb:
        return {orb_speed, orb_seconds, 0.0F, LitKind::Flare};
    case LitKind::Swirl:
        return {0.0F, swirl_seconds, 0.0F, LitKind::Flare};
    case LitKind::ShadowMissile:
        return {fast_missile_speed, std::nullopt, 0.0F, LitKind::ShadowFlare};
    case LitKind::Flare:
    case LitKind::ShadowFlare:
        break;
    }
    return {0.0F, flare_seconds, flare_fading_seconds, std::nullopt};
}

float LitEffect::brightness(unsigned burst_frames) const {
    const Life life = life_of(kind, burst_frames);
    if (!(life.fading_seconds > 0.0F)) {
        return 1.0F;
    }
    return std::clamp(seconds_left / life.fading_seconds, 0.0F, 1.0F);
}

void LitEffects::launch(LitKind kind, const Vec3& from, const Vec3& to) {
    const Life life = life_of(kind, burst_frames_);
    LitEffect effect{kind, to, {}, life.seconds.value_or(0.0F)};
    if (life.speed > 0.0F) {
        const float distance = distance_between(from, to);
        if (!(distance > 0.0F)) {
            return;
        }
        effect.position = from;
        effect.direction = {(to.x - from.x) / distance, (to.y - from.y) / distance, (to.z - from.z) / distance};
    }
    effect.id = ++last_id_;
    alive_.push_back(effect);
}

void LitEffects::clear() {
    alive_.clear();
    endings_.clear();
}

void LitEffects::advance(float seconds, const Obstacle& obstacle, const Vec3& camera) {
    endings_.clear();
    if (!(seconds > 0.0F)) {
        return;
    }
    std::vector<LitEffect> still_alive;
    still_alive.reserve(alive_.size());
    for (const auto& effect : alive_) {
        live(effect, seconds, obstacle, camera, still_alive);
    }
    alive_ = std::move(still_alive);
}

void LitEffects::live(LitEffect effect, float seconds, const Obstacle& obstacle, const Vec3& camera,
                      std::vector<LitEffect>& still_alive) {
    const Life life = life_of(effect.kind, burst_frames_);
    const auto leave_from = [&](const Vec3& ended_at, const Vec3& at, float seconds_after) {
        endings_.push_back({effect.kind, effect.id, ended_at});
        if (life.then) {
            LitEffect left{*life.then, at, {}, life_of(*life.then, burst_frames_).seconds.value_or(0.0F)};
            left.id = ++last_id_;
            live(left, seconds_after, obstacle, camera, still_alive);
        }
    };
    const auto leave = [&](const Vec3& at, float seconds_after) { leave_from(at, at, seconds_after); };
    if (life.speed > 0.0F && !effect.stopped) {
        const float flying = life.seconds ? std::min(seconds, effect.seconds_left) : seconds;
        const Vec3 to = along(effect.position, effect.direction, life.speed * flying);
        if (const auto stopped_at = obstacle ? obstacle(effect.position, to) : std::nullopt) {
            const float flown = std::min(distance_between(effect.position, *stopped_at) / life.speed, flying);
            leave(moved_towards(camera, *stopped_at), seconds - flown);
            if (effect.kind == LitKind::Orb) {
                effect.position = *stopped_at;
                effect.stopped = true;
                effect.seconds_left = std::min(effect.seconds_left - flown, orb_seconds_once_stopped);
                live(effect, seconds - flown, obstacle, camera, still_alive);
            }
            return;
        }
        effect.position = to;
        effect.seconds_flown += flying;
        if (!life.seconds) {
            if (effect.seconds_flown < max_seconds_flown) {
                still_alive.push_back(effect);
            }
            return;
        }
        effect.seconds_left -= flying;
        if (effect.seconds_left > 0.0F) {
            still_alive.push_back(effect);
            return;
        }
        leave(moved_towards(camera, effect.position), seconds - flying);
        return;
    }
    if (seconds < effect.seconds_left) {
        effect.seconds_left -= seconds;
        still_alive.push_back(effect);
        return;
    }
    if (!effect.stopped) {
        leave_from(effect.position, {effect.position.x, effect.position.y + flare_over_a_swirl, effect.position.z},
                   seconds - effect.seconds_left);
    }
}

} // namespace odl::effects
