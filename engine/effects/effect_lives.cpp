#include "engine/effects/effect_lives.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace odl::effects {

namespace {

using formats::Vec3;

constexpr float missile_speed = 8192.0F;
constexpr float slow_missile_speed = 6144.0F;
constexpr float faint_missile_speed = 4096.0F;
constexpr float row_missile_speed = 16384.0F;
constexpr float model_missile_speed = 10000.0F;
constexpr float status_fading_seconds = 2.0F;
constexpr float radiance_seconds = 2.0F;
constexpr float radiance_fading_seconds = 0.5F;
constexpr float wide_sprite_seconds = 32.0F;
constexpr float wide_sprite_fading_seconds = 2.0F;
constexpr float held_emitter_seconds = 3.0F;
constexpr float rings_seconds = 3.15F;
constexpr float beam_seconds = 2.4F;
constexpr float lasting_beam_reach = 49152.0F;
constexpr float fast_missile_speed = 10240.0F;
constexpr float orb_speed = 2536.0F;
constexpr float orb_seconds = 5.0F;
constexpr float orb_seconds_once_stopped = 0.4F;
constexpr float swirl_seconds = 3.0F;
constexpr float flare_seconds = 1.35F;
constexpr float flare_fading_seconds = 1.0F;
constexpr float flare_over_a_swirl = 2048.0F;
constexpr float nearer_the_camera = 256.0F;
constexpr float over_a_helm = 256.0F;
constexpr float up_its_source = 0.9F;
constexpr float swarm_speed = 2048.0F;
constexpr float swarm_seconds = 10.0F;
constexpr float creeping_speed = 1024.0F;
constexpr float creeping_seconds = 30.0F;
constexpr float creeps_under_the_ground = 128.0F;
constexpr float most_rising = 512.0F;
constexpr float seconds_once_a_swarm_stopped = 2.0F;
constexpr float whirl_seconds = 3.5F;
// A homing kind aims at this fraction of the target's height, as long as the cosine of the angle it has to
// turn by is at least this.
constexpr float aimed_up_its_target = 0.75F;
constexpr float least_homing_cosine = 0.83F;
constexpr float stopped_this_near_a_creature = 256.0F;

constexpr Life held(Follows follows) {
    return {.fading_seconds = status_fading_seconds, .follows = follows, .held = true};
}

constexpr Life fading_at_once(Follows follows) {
    return {.seconds = status_fading_seconds, .fading_seconds = status_fading_seconds, .follows = follows};
}

Vec3 along(const Vec3& from, const Vec3& direction, float distance) {
    return {from.x + direction.x * distance, from.y + direction.y * distance, from.z + direction.z * distance};
}

float distance_between(const Vec3& a, const Vec3& b) {
    return std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
}

// The distance from `point` to the vertical centre line of a body.
float distance_to(const Body& body, const Vec3& point) {
    const float up = std::clamp(point.y - body.position.y, 0.0F, std::max(body.height, 0.0F));
    return distance_between(point, {body.position.x, body.position.y + up, body.position.z});
}

} // namespace

Vec3 position_of(const std::array<float, 16>& transform) {
    return {transform[12], transform[14], -transform[13]};
}

Vec3 place_on(const Body& body, std::uint32_t creature, std::optional<std::uint8_t> socket,
              const Surroundings& around) {
    if (!socket) {
        return body.position;
    }
    const auto transform = around.socket_of ? around.socket_of(creature, *socket) : std::nullopt;
    Vec3 at = transform ? position_of(*transform) : body.position;
    if (*socket == helm_socket) {
        at.y += (transform ? 0.0F : body.height) + over_a_helm;
    }
    return at;
}

std::optional<float> surface_over(const Vec3& place, const std::function<bool(const Vec3& place)>& under_water) {
    constexpr float highest = 16384.0F;
    constexpr float stride = 64.0F;
    const auto in_water = [&](float height) { return under_water(Vec3{place.x, height, place.z}); };
    if (!in_water(place.y)) {
        return std::nullopt;
    }
    float under = place.y;
    float over = place.y + stride;
    while (over - place.y < highest && in_water(over)) {
        under = over;
        over += stride;
    }
    while (over - under > 1.0F) {
        const float between = std::midpoint(under, over);
        (in_water(between) ? under : over) = between;
    }
    return over;
}

Vec3 moved_towards(const Vec3& camera, const Vec3& point, float distance) {
    const float apart = distance_between(camera, point);
    if (!(apart > 0.0F)) {
        return point;
    }
    const float left = (apart - distance) / apart;
    return {camera.x + (point.x - camera.x) * left, camera.y + (point.y - camera.y) * left,
            camera.z + (point.z - camera.z) * left};
}

// 1.5C: the speeds come from the table at `005d4ef0`, the rest from the routine of each kind.
std::optional<Life> life_of(EffectKind kind, unsigned burst_frames, unsigned other_burst_frames) {
    switch (kind.number) {
    case 102: {
        const float seconds = static_cast<float>(burst_frames) * seconds_per_burst_frame;
        return Life{0.0F, seconds, seconds * 0.5F, std::nullopt};
    }
    case 103:
        return Life{0.0F, static_cast<float>(other_burst_frames) * seconds_per_burst_frame, 0.0F, std::nullopt};
    case 111:
        return Life{missile_speed, std::nullopt, 0.0F, LitKind::Burst};
    case 115:
        return Life{fast_missile_speed, std::nullopt, 0.0F, LitKind::Flare};
    case 117:
        return Life{orb_speed, orb_seconds, 0.0F, LitKind::Flare};
    case 121:
        return Life{0.0F, swirl_seconds, 0.0F, LitKind::Flare};
    case 126:
        return Life{fast_missile_speed, std::nullopt, 0.0F, LitKind::ShadowFlare};
    case 116:
    case 127:
        return Life{0.0F, flare_seconds, flare_fading_seconds, std::nullopt};
    case 23:
        return Life{missile_speed, std::nullopt, 0.0F, std::nullopt};
    case 36:
        return Life{slow_missile_speed, std::nullopt, 0.0F, std::nullopt};
    case 98:
    case 99:
    case 100:
        return Life{missile_speed, std::nullopt, 0.0F, LitKind::Burst};
    case 128:
    case 129:
    case 130:
    case 131:
        return Life{faint_missile_speed, std::nullopt, 0.0F, std::nullopt};
    case 97:
    case 101:
        return Life{row_missile_speed, std::nullopt, 0.0F, LitKind::Burst, true};
    case 106:
        return Life{model_missile_speed, std::nullopt, 0.0F, LitKind::Burst, true};
    // Status models: the game removes each one when its status ends.
    case 1:
    case 6:
    case 10:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 37:
    case 38:
    case 40:
    case 77:
        return held(Follows::Socket);
    case 30:
    case 44:
    case 46:
    case 47:
    case 48:
    case 49:
    case 50:
    case 51:
    case 52:
    case 53:
    case 54:
    case 55:
        return held(Follows::Feet);
    // Models of the same family for which the game checks no status: they start fading at once.
    case 2:
    case 3:
    case 4:
    case 5:
    case 7:
    case 8:
    case 9:
    case 11:
    case 39:
    case 45:
    case 70:
    case 71:
    case 72:
    case 73:
    case 74:
    case 75:
    case 76:
    case 78:
        return fading_at_once(Follows::Socket);
    case 60:
    case 61:
    case 62:
    case 63:
    case 64:
    case 65:
        return Life{.seconds = radiance_seconds,
                    .fading_seconds = radiance_fading_seconds,
                    .follows = Follows::Socket};
    case 32:
    case 42:
        return Life{.speed = swarm_speed,
                    .seconds = swarm_seconds,
                    .homing = true,
                    .seconds_once_stopped = seconds_once_a_swarm_stopped};
    case 34:
        return Life{.speed = creeping_speed,
                    .seconds = creeping_seconds,
                    .homing = true,
                    .seconds_once_stopped = seconds_once_a_swarm_stopped,
                    .creeps_under = creeps_under_the_ground};
    // These last until the effect system ends them, when the last of their bubbles or emitters is gone.
    case 43:
        return Life{};
    case 107:
    case 108:
    case 112:
        return Life{.follows = Follows::Apart};
    case 133:
        return Life{.seconds = whirl_seconds, .at_its_source = true, .follows = Follows::Source};
    case 120:
        return Life{0.0F, wide_sprite_seconds, wide_sprite_fading_seconds, std::nullopt};
    case 123:
        return Life{0.0F, held_emitter_seconds, 0.0F, std::nullopt};
    case 26:
        return Life{.seconds = rings_seconds};
    case 27:
    case 28:
    case 29:
        return Life{.seconds = rings_seconds, .at_its_source = true};
    case 88:
    case 89:
    case 105:
    case 92:
    case 93:
    case 137:
        return Life{.seconds = beam_seconds, .beam = true};
    case 104:
        return Life{.beam = true, .beam_reach = lasting_beam_reach};
    case 22:
    case 24:
    case 25:
    case 31:
    case 33:
    case 35:
    case 41:
    case 67:
    case 69:
    case 90:
    case 91:
    case 94:
    case 124:
    case 134:
    case 135:
    case 136:
        return Life{.at_its_source = true, .stream = true};
    // Kinds that end at once and leave only their emitters.
    case 21:
    case 68:
    case 95:
    case 96:
    case 109:
    case 110:
    case 113:
    case 114:
    case 118:
    case 122:
    case 125:
    case 132:
        return Life{0.0F, 0.0F, 0.0F, std::nullopt};
    default:
        return std::nullopt;
    }
}

float Effect::brightness(unsigned burst_frames) const {
    const auto life = life_of(kind, burst_frames);
    if (!life || !(life->fading_seconds > 0.0F) || (life->held && !ending)) {
        return 1.0F;
    }
    return std::clamp(seconds_left / life->fading_seconds, 0.0F, 1.0F);
}

Life EffectLives::life_of(EffectKind kind) const {
    return effects::life_of(kind, burst_frames_, other_burst_frames_).value_or(Life{});
}

std::optional<std::uint32_t> EffectLives::launch(EffectKind kind, const Vec3& from, const Vec3& to,
                                                 const Bound& bound) {
    const auto life = effects::life_of(kind, burst_frames_, other_burst_frames_);
    if (!life) {
        return std::nullopt;
    }
    Effect effect{kind, life->at_its_source ? from : to, {}, life->seconds.value_or(0.0F)};
    effect.end = to;
    effect.bound = bound;
    if (life->speed > 0.0F || life->beam) {
        const float distance = distance_between(from, to);
        if (!(distance > 0.0F)) {
            return std::nullopt;
        }
        effect.position = from;
        effect.direction = {(to.x - from.x) / distance, (to.y - from.y) / distance, (to.z - from.z) / distance};
        effect.end = life->beam_reach > 0.0F ? along(from, effect.direction, life->beam_reach) : to;
    } else if (const float distance = distance_between(from, to);
               life->follows == Follows::Apart && distance > 0.0F) {
        effect.direction = (to - from) * (1.0F / distance);
    }
    effect.id = ++last_id_;
    alive_.push_back(effect);
    return effect.id;
}

void EffectLives::end(std::uint32_t id) {
    const auto found = std::ranges::find(alive_, id, &Effect::id);
    if (found == alive_.end()) {
        return;
    }
    const Life life = life_of(found->kind);
    if (!life.held) {
        alive_.erase(found);
    } else if (!found->ending) {
        found->ending = true;
        found->seconds_left = life.fading_seconds;
    }
}

void EffectLives::clear() {
    alive_.clear();
    endings_.clear();
}

void EffectLives::advance(float seconds, const Obstacle& obstacle, const Vec3& camera,
                          const Surroundings& around) {
    endings_.clear();
    if (!(seconds > 0.0F)) {
        return;
    }
    std::vector<Effect> still_alive;
    still_alive.reserve(alive_.size());
    for (const auto& effect : alive_) {
        live(effect, seconds, obstacle, camera, around, still_alive);
    }
    alive_ = std::move(still_alive);
}

// 1.5C `0051df20` turns a homing effect and `0051e240` moves it.
bool EffectLives::home(Effect& effect, const Life& life, float seconds, const Obstacle& obstacle,
                       const Surroundings& around) const {
    if (effect.stopped) {
        effect.seconds_left -= seconds;
        return effect.seconds_left > 0.0F;
    }
    const auto body =
        effect.bound.target && around.body_of ? around.body_of(*effect.bound.target) : std::nullopt;
    if (body && !effect.astray) {
        const Vec3 aim = body->position + Vec3{0.0F, body->height * aimed_up_its_target, 0.0F} - effect.position;
        const float away = length(aim);
        if (away > 0.0F && dot(aim, effect.direction) / away >= least_homing_cosine) {
            effect.direction = aim * (1.0F / away);
        } else {
            effect.astray = true;
        }
    }
    const Vec3 to = along(effect.position, effect.direction, life.speed * seconds);
    const auto stopped_at = obstacle ? obstacle(effect.position, to) : std::nullopt;
    effect.position = stopped_at.value_or(to);
    // shortcut: the only creature that stops it is its own target, tested against the target's vertical
    // centre line, while the game tests the model of every creature near the flight; test them all once
    // effects hit creatures.
    bool stopped = stopped_at.has_value() ||
                   (body && body->alive && distance_to(*body, effect.position) <= stopped_this_near_a_creature);
    if (life.creeps_under) {
        if (const auto ground = around.ground_at ? around.ground_at(effect.position) : std::nullopt) {
            effect.position.y +=
                seconds * std::min(*ground - *life.creeps_under - effect.position.y, most_rising);
        }
        // A creeping effect that the world stopped no longer homes.
        effect.astray = effect.astray || stopped_at.has_value();
        stopped = false;
    }
    effect.seconds_flown += seconds;
    effect.seconds_left -= seconds;
    if (stopped) {
        effect.stopped = true;
        effect.seconds_left = std::max(effect.seconds_left, life.seconds_once_stopped);
    } else if (!(effect.seconds_left > 0.0F)) {
        effect.stopped = true;
        effect.seconds_left += life.seconds_once_stopped;
    }
    return effect.seconds_left > 0.0F;
}

void EffectLives::live(Effect effect, float seconds, const Obstacle& obstacle, const Vec3& camera,
                      const Surroundings& around, std::vector<Effect>& still_alive) {
    const Life life = life_of(effect.kind);
    if (life.follows != Follows::Nothing) {
        const auto creature = life.follows == Follows::Source ? effect.bound.source : effect.bound.target;
        const auto body = creature && around.body_of ? around.body_of(*creature) : std::nullopt;
        if (body) {
            effect.heading = body->heading;
            switch (life.follows) {
            case Follows::Socket:
                effect.position = place_on(*body, *creature, effect.bound.socket, around);
                break;
            case Follows::Feet:
                effect.position = place_on(*body, *creature, effect.bound.socket, around);
                effect.position.y = body->position.y;
                break;
            case Follows::Apart:
                effect.apart = effect.apart.value_or(effect.position - body->position);
                if (body->alive) {
                    effect.position = body->position + *effect.apart;
                }
                break;
            case Follows::Source:
                effect.position = body->position + Vec3{0.0F, body->height * up_its_source, 0.0F};
                break;
            case Follows::Nothing:
                break;
            }
        }
        if (life.held && !effect.ending && creature && !(body && body->alive)) {
            effect.ending = true;
            effect.seconds_left = life.fading_seconds;
        }
    }
    if (life.held) {
        effect.seconds_left -= effect.ending ? seconds : 0.0F;
        if (!effect.ending || effect.seconds_left > 0.0F) {
            still_alive.push_back(effect);
        }
        return;
    }
    if (life.homing) {
        if (home(effect, life, seconds, obstacle, around)) {
            still_alive.push_back(effect);
        }
        return;
    }
    const auto leave_from = [&](const Vec3& ended_at, const Vec3& at, float seconds_after) {
        endings_.push_back({effect.kind, effect.id, ended_at});
        if (life.then) {
            Effect left{*life.then, at, {}, life_of(*life.then).seconds.value_or(0.0F)};
            left.id = ++last_id_;
            live(left, seconds_after, obstacle, camera, around, still_alive);
        }
    };
    const auto leave = [&](const Vec3& at, float seconds_after) { leave_from(at, at, seconds_after); };
    // If a missile leaves another effect, the game moves the position towards the camera before it creates
    // that effect.
    const auto where_it_leaves = [&](const Vec3& at) {
        return life.then && !life.leaves_in_place ? moved_towards(camera, at, nearer_the_camera) : at;
    };
    if (life.speed > 0.0F && !effect.stopped) {
        const float flying = life.seconds ? std::min(seconds, effect.seconds_left) : seconds;
        const Vec3 to = along(effect.position, effect.direction, life.speed * flying);
        if (const auto stopped_at = obstacle ? obstacle(effect.position, to) : std::nullopt) {
            const float flown = std::min(distance_between(effect.position, *stopped_at) / life.speed, flying);
            leave(where_it_leaves(*stopped_at), seconds - flown);
            if (effect.kind == LitKind::Orb) {
                effect.position = *stopped_at;
                effect.stopped = true;
                effect.seconds_left = std::min(effect.seconds_left - flown, orb_seconds_once_stopped);
                live(effect, seconds - flown, obstacle, camera, around, still_alive);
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
        leave(where_it_leaves(effect.position), seconds - flying);
        return;
    }
    if (life.beam) {
        // As in the game, a beam to a target that is blocked stays shortened, and a beam with a set reach
        // is aimed anew every frame.
        const Vec3 to =
            life.beam_reach > 0.0F ? along(effect.position, effect.direction, life.beam_reach) : effect.end;
        effect.end = obstacle ? obstacle(effect.position, to).value_or(to) : to;
    }
    if (!life.seconds || seconds < effect.seconds_left) {
        effect.seconds_left -= life.seconds ? seconds : 0.0F;
        still_alive.push_back(effect);
        return;
    }
    if (!effect.stopped) {
        leave_from(effect.position, {effect.position.x, effect.position.y + flare_over_a_swirl, effect.position.z},
                   seconds - effect.seconds_left);
    }
}

} // namespace odl::effects
