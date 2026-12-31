#include "engine/effects/active_effects.h"

#include "engine/effects/stream.h"

#include <algorithm>
#include <cmath>
#include <numbers>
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
constexpr float creeping_speed_in_steam = 1536.0F;
constexpr float creeping_seconds = 30.0F;
constexpr float creeps_under_the_ground = 128.0F;
constexpr float max_rise = 512.0F;
constexpr float seconds_once_a_swarm_stopped = 2.0F;
constexpr float whirl_seconds = 3.5F;
// A homing kind aims at this fraction of the target's height, as long as the cosine of the angle it has to
// turn by is at least this.
constexpr float aimed_up_its_target = 0.75F;
constexpr float min_homing_cosine = 0.83F;
// A flight meets a creature that a ball of this radius about it touches, and a beam one that it passes this near.
constexpr float width_of_a_flight = 256.0F;
constexpr float width_of_a_beam = 128.0F;
// In 1,024ths of a turn, to either side of where the creature faces.
constexpr float guards_a_flight_within = 160.0F;
// A homing effect goes for a creature that it met, unless that one is farther off than its radius and this.
constexpr float keeps_to_a_creature_within = 1536.0F;
constexpr float creeping_keeps_to_a_creature_within = 2048.0F;
// What starts from no socket starts this far up its source, and this far in front of it.
constexpr float up_to_the_hand = 0.75F;
constexpr float ahead_to_the_hand = 128.0F;
constexpr float beam_reach_without_a_target = 12384.0F;
constexpr float stream_reach_without_a_target = 4096.0F;
constexpr float cloud_reach_without_a_target = 16384.0F;
constexpr int beside_who_sent_it = 256;

constexpr EffectBehaviour held(Follows follows) {
    return {.fading_seconds = status_fading_seconds, .follows = follows, .held = true};
}

constexpr EffectBehaviour fading_at_once(Follows follows) {
    return {.seconds = status_fading_seconds, .fading_seconds = status_fading_seconds, .follows = follows};
}

Vec3 along(const Vec3& from, const Vec3& direction, float distance) {
    return {from.x + direction.x * distance, from.y + direction.y * distance, from.z + direction.z * distance};
}

float distance_between(const Vec3& a, const Vec3& b) {
    return std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
}

std::optional<Body> body_of(std::optional<std::uint32_t> creature, const Surroundings& around) {
    return creature && around.body_of ? around.body_of(*creature) : std::nullopt;
}

Vec3 up_a_body(const Body& body, float share) {
    return body.position + Vec3{0.0F, body.height * share, 0.0F};
}

// `distance` along the ground, the way that the body faces.
Vec3 ahead_of(const Body& body, float distance) {
    const float angle = body.heading * 2.0F * std::numbers::pi_v<float> / 1024.0F;
    return {std::sin(angle) * distance, 0.0F, std::cos(angle) * distance};
}

// Where a beam or a stream starts now.
std::optional<Vec3> hand_of(const Bound& bound, const Surroundings& around) {
    const auto source = body_of(bound.source, around);
    if (!source) {
        return std::nullopt;
    }
    if (const auto hand = bound.source_socket && around.socket_of
                              ? around.socket_of(*bound.source, *bound.source_socket)
                              : std::nullopt) {
        return position_of(*hand);
    }
    return up_a_body(*source, up_to_the_hand) + ahead_of(*source, ahead_to_the_hand);
}

void point(Effect& effect) {
    const Vec3 offset = effect.end - effect.position;
    if (const float away = length(offset); away > 0.0F) {
        effect.direction = offset * (1.0F / away);
    }
}

// Places a beam or a stream anew between its source and its target (1.5C `0051e480` and `0051e740`).
void aim(Effect& effect, const EffectBehaviour& behaviour, const Surroundings& around) {
    const auto stream = behaviour.stream ? stream_of(effect.kind) : std::nullopt;
    const bool cloud = stream && stream->cloud;
    if (const auto hand = cloud ? std::nullopt : hand_of(effect.bound, around)) {
        effect.position = *hand;
    }
    if (const auto target = body_of(target_of(effect.bound, around), around)) {
        effect.end = up_a_body(*target, 0.5F);
    } else if (const auto source = body_of(effect.bound.source, around)) {
        const float reach = cloud              ? cloud_reach_without_a_target
                            : behaviour.stream ? stream_reach_without_a_target
                                               : beam_reach_without_a_target;
        effect.end = up_a_body(*source, 0.5F) + ahead_of(*source, reach);
    }
    point(effect);
}

} // namespace

const Flight* flight_of(const Bound& bound, const Surroundings& around) {
    return bound.flight && around.flight_of ? around.flight_of(*bound.flight) : nullptr;
}

std::optional<std::uint32_t> target_of(const Bound& bound, const Surroundings& around) {
    const auto foe = bound.source && around.foe_of ? around.foe_of(*bound.source) : std::nullopt;
    if (body_of(foe, around)) {
        return foe;
    }
    return body_of(bound.target, around) ? bound.target : std::nullopt;
}

Vec3 return_direction(const Vec3& from, const Vec3& direction, std::optional<std::uint32_t> to, Random& random,
                      const Surroundings& around) {
    if (const auto sender = body_of(to, around)) {
        const auto beside = [&] {
            return static_cast<float>(random.below(beside_who_sent_it) - beside_who_sent_it / 2);
        };
        const Vec3 offset = sender->position + Vec3{beside(), beside(), beside()} - from;
        if (const float away = length(offset); away > 0.0F) {
            return offset * (1.0F / away);
        }
    }
    return direction * -1.0F;
}

bool is_lightning(EffectKind kind) {
    return kind.number == 92 || kind.number == 93 || kind.number == 137;
}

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
    constexpr float max_height = 16384.0F;
    constexpr float stride = 64.0F;
    const auto in_water = [&](float height) { return under_water(Vec3{place.x, height, place.z}); };
    if (!in_water(place.y)) {
        return std::nullopt;
    }
    float under = place.y;
    float over = place.y + stride;
    while (over - place.y < max_height && in_water(over)) {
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
std::optional<EffectBehaviour> behaviour_of(EffectKind kind, unsigned burst_frames, unsigned other_burst_frames) {
    switch (kind.number) {
    case 102: {
        const float seconds = static_cast<float>(burst_frames) * seconds_per_burst_frame;
        return EffectBehaviour{0.0F, seconds, seconds * 0.5F, std::nullopt};
    }
    case 103:
        return EffectBehaviour{0.0F, static_cast<float>(other_burst_frames) * seconds_per_burst_frame, 0.0F,
                               std::nullopt};
    case 111: return EffectBehaviour{missile_speed, std::nullopt, 0.0F, LitKind::Burst};
    case 115: return EffectBehaviour{fast_missile_speed, std::nullopt, 0.0F, LitKind::Flare};
    case 117: return EffectBehaviour{orb_speed, orb_seconds, 0.0F, LitKind::Flare};
    case 121: return EffectBehaviour{0.0F, swirl_seconds, 0.0F, LitKind::Flare};
    case 126: return EffectBehaviour{fast_missile_speed, std::nullopt, 0.0F, LitKind::ShadowFlare};
    case 116:
    case 127: return EffectBehaviour{0.0F, flare_seconds, flare_fading_seconds, std::nullopt};
    case 23: return EffectBehaviour{missile_speed, std::nullopt, 0.0F, std::nullopt};
    case 36: return EffectBehaviour{slow_missile_speed, std::nullopt, 0.0F, std::nullopt};
    case 98:
    case 99:
    case 100: return EffectBehaviour{missile_speed, std::nullopt, 0.0F, LitKind::Burst};
    case 128:
    case 129:
    case 130:
    case 131: return EffectBehaviour{faint_missile_speed, std::nullopt, 0.0F, std::nullopt};
    case 97:
    case 101: return EffectBehaviour{row_missile_speed, std::nullopt, 0.0F, LitKind::Burst, true};
    case 106: return EffectBehaviour{model_missile_speed, std::nullopt, 0.0F, LitKind::Burst, true};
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
        return EffectBehaviour{
            .seconds = radiance_seconds, .fading_seconds = radiance_fading_seconds, .follows = Follows::Socket};
    case 32:
    case 42:
        return EffectBehaviour{.speed = swarm_speed,
                               .seconds = swarm_seconds,
                               .homing = true,
                               .seconds_once_stopped = seconds_once_a_swarm_stopped};
    case 34:
        return EffectBehaviour{.speed = creeping_speed,
                               .seconds = creeping_seconds,
                               .homing = true,
                               .seconds_once_stopped = seconds_once_a_swarm_stopped,
                               .creeps_under = creeps_under_the_ground};
    // These last until the effect system ends them, when the last of their bubbles or emitters is gone.
    case 43: return EffectBehaviour{};
    case 107:
    case 108:
    case 112: return EffectBehaviour{.follows = Follows::Apart};
    case 133: return EffectBehaviour{.seconds = whirl_seconds, .at_its_source = true, .follows = Follows::Source};
    case 120: return EffectBehaviour{0.0F, wide_sprite_seconds, wide_sprite_fading_seconds, std::nullopt};
    case 123: return EffectBehaviour{0.0F, held_emitter_seconds, 0.0F, std::nullopt};
    case 26: return EffectBehaviour{.seconds = rings_seconds};
    case 27:
    case 28:
    case 29: return EffectBehaviour{.seconds = rings_seconds, .at_its_source = true};
    case 88:
    case 89:
    case 105:
    case 92:
    case 93:
    case 137: return EffectBehaviour{.seconds = beam_seconds, .beam = true};
    case 104: return EffectBehaviour{.beam = true, .beam_reach = lasting_beam_reach};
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
    case 136: return EffectBehaviour{.at_its_source = true, .stream = true};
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
    case 132: return EffectBehaviour{0.0F, 0.0F, 0.0F, std::nullopt};
    default:
        return std::nullopt;
    }
}

float Effect::brightness(unsigned burst_frames) const {
    const auto behaviour = behaviour_of(kind, burst_frames);
    if (!behaviour || !(behaviour->fading_seconds > 0.0F) || (behaviour->held && !ending)) {
        return 1.0F;
    }
    return std::clamp(seconds_left / behaviour->fading_seconds, 0.0F, 1.0F);
}

EffectBehaviour ActiveEffects::behaviour_of(EffectKind kind) const {
    EffectBehaviour behaviour =
        effects::behaviour_of(kind, burst_frames_, other_burst_frames_).value_or(EffectBehaviour{});
    if (steam_version_ && behaviour.creeps_under) {
        behaviour.speed = creeping_speed_in_steam;
    }
    return behaviour;
}

std::optional<std::uint32_t> ActiveEffects::launch(EffectKind kind, const Vec3& from, const Vec3& to,
                                                   const Bound& bound) {
    const auto behaviour = effects::behaviour_of(kind, burst_frames_, other_burst_frames_);
    if (!behaviour) {
        return std::nullopt;
    }
    Effect effect{kind, behaviour->at_its_source ? from : to, {}, behaviour->seconds.value_or(0.0F)};
    effect.end = to;
    effect.bound = bound;
    if (behaviour->speed > 0.0F || behaviour->beam) {
        const float distance = distance_between(from, to);
        if (!(distance > 0.0F)) {
            return std::nullopt;
        }
        effect.position = from;
        effect.direction = {(to.x - from.x) / distance, (to.y - from.y) / distance, (to.z - from.z) / distance};
        effect.end = behaviour->beam_reach > 0.0F ? along(from, effect.direction, behaviour->beam_reach) : to;
    } else if (const float distance = distance_between(from, to);
               behaviour->follows == Follows::Apart && distance > 0.0F) {
        effect.direction = (to - from) * (1.0F / distance);
    }
    effect.id = ++last_id_;
    alive_.push_back(effect);
    return effect.id;
}

void ActiveEffects::end(std::uint32_t id) {
    const auto found = std::ranges::find(alive_, id, &Effect::id);
    if (found == alive_.end()) {
        return;
    }
    const EffectBehaviour behaviour = behaviour_of(found->kind);
    if (!behaviour.held) {
        alive_.erase(found);
    } else if (!found->ending) {
        found->ending = true;
        found->seconds_left = behaviour.fading_seconds;
    }
}

void ActiveEffects::clear() {
    alive_.clear();
    endings_.clear();
}

void ActiveEffects::advance(float seconds, const Obstacle& obstacle, const Vec3& camera, const Surroundings& around,
                            float share_of_the_flight) {
    endings_.clear();
    if (!(seconds > 0.0F)) {
        return;
    }
    std::vector<Effect> still_alive;
    still_alive.reserve(alive_.size());
    for (const auto& effect : alive_) {
        const EffectBehaviour behaviour = behaviour_of(effect.kind);
        if (effect.bound.flight && (behaviour.speed > 0.0F || behaviour.beam || behaviour.stream)) {
            follow_flight(effect, behaviour, camera, around, share_of_the_flight, still_alive);
        } else {
            advance_effect(effect, seconds, obstacle, camera, around, still_alive);
        }
    }
    alive_ = std::move(still_alive);
}

Vec3 ActiveEffects::end_position(const EffectBehaviour& behaviour, const Vec3& camera, const Vec3& at) const {
    return drawn_ && behaviour.then && !behaviour.leaves_in_place ? moved_towards(camera, at, nearer_the_camera) : at;
}

void ActiveEffects::follow_flight(Effect effect, const EffectBehaviour& behaviour, const Vec3& camera,
                                  const Surroundings& around, float share, std::vector<Effect>& still_alive) {
    const auto* flight = flight_of(effect.bound, around);
    if (flight == nullptr) {
        return;
    }
    const Effect& flown = flight->effect;
    const bool is_there = share >= 1.0F;
    const bool had_stopped = effect.stopped;
    effect.position = is_there ? flown.position : effect.position + (flown.position - effect.position) * share;
    effect.direction = flown.direction;
    effect.end = flown.end;
    effect.seconds_flown = flown.seconds_flown;
    effect.seconds_left = flown.seconds_left;
    effect.stopped = had_stopped || (is_there && flown.stopped);
    if (const auto hand = behaviour.beam ? hand_of(effect.bound, around) : std::nullopt) {
        effect.position = *hand;
        point(effect);
    }
    const bool over = is_there && flight->over;
    if (!had_stopped && (over || effect.stopped) && !behaviour.homing && !behaviour.beam && !behaviour.stream) {
        const Vec3 at = end_position(behaviour, camera, effect.position);
        finish(effect, behaviour, at, at, 0.0F, {}, camera, around, still_alive);
    }
    if (!over) {
        still_alive.push_back(effect);
    }
}

void ActiveEffects::finish(const Effect& effect, const EffectBehaviour& behaviour, const Vec3& ended_at,
                           const Vec3& then_at, float seconds_after, const Obstacle& obstacle, const Vec3& camera,
                           const Surroundings& around, std::vector<Effect>& still_alive) {
    endings_.push_back({effect.kind, effect.id, ended_at, effect.met});
    if (behaviour.then && drawn_) {
        Effect left{*behaviour.then, then_at, {}, behaviour_of(*behaviour.then).seconds.value_or(0.0F)};
        left.id = ++last_id_;
        advance_effect(left, seconds_after, obstacle, camera, around, still_alive);
    }
}

// 1.5C `0051e240`, Steam `00542210`.
ActiveEffects::Step ActiveEffects::fly(Effect& effect, const Vec3& to, const Obstacle& obstacle,
                                       const Surroundings& around) {
    const auto stopped_at = obstacle ? obstacle(effect.position, to) : std::nullopt;
    const Vec3 reached = stopped_at.value_or(to);
    const auto met = around.creature_on
                         ? around.creature_on(effect.position, reached, width_of_a_flight, effect.bound.source)
                         : std::nullopt;
    if (!met) {
        return {reached, stopped_at.has_value()};
    }
    if (around.guard_of &&
        around.guard_of(met->creature, effect.position, guards_a_flight_within) == Guard::SendsBack) {
        effect.direction = return_direction(met->at, effect.direction, effect.bound.source, random_, around);
        effect.bound.source = met->creature;
        effect.bound.target.reset();
        return {met->at};
    }
    return {met->at, true, met->creature};
}

// 1.5C `0051df20` turns a homing effect and `0051e240` moves it.
bool ActiveEffects::advance_homing(Effect& effect, const EffectBehaviour& behaviour, float seconds,
                                   const Obstacle& obstacle, const Surroundings& around) {
    if (effect.stopped) {
        effect.seconds_left -= seconds;
        return effect.seconds_left > 0.0F;
    }
    const auto body =
        effect.bound.target && around.body_of ? around.body_of(*effect.bound.target) : std::nullopt;
    if (body && !effect.astray) {
        const Vec3 aim = body->position + Vec3{0.0F, body->height * aimed_up_its_target, 0.0F} - effect.position;
        const float away = length(aim);
        if (away > 0.0F && dot(aim, effect.direction) / away >= min_homing_cosine) {
            effect.direction = aim * (1.0F / away);
        } else {
            effect.astray = true;
        }
    }
    const Step step =
        fly(effect, along(effect.position, effect.direction, behaviour.speed * seconds), obstacle, around);
    effect.position = step.at;
    bool stopped = step.stopped;
    if (step.stopped) {
        const float within = behaviour.creeps_under ? creeping_keeps_to_a_creature_within : keeps_to_a_creature_within;
        const auto met = body_of(step.met, around);
        const bool keeps_to_it = met && distance_between(met->position, effect.position) <= met->radius + within;
        effect.bound.target = keeps_to_it ? step.met : std::nullopt;
    }
    if (behaviour.creeps_under) {
        if (const auto ground = around.ground_at ? around.ground_at(effect.position) : std::nullopt) {
            effect.position.y += seconds * std::min(*ground - *behaviour.creeps_under - effect.position.y, max_rise);
        }
        // A creeping effect that the world stopped no longer homes.
        effect.astray = effect.astray || (step.stopped && !step.met);
        stopped = false;
    }
    effect.seconds_flown += seconds;
    effect.seconds_left -= seconds;
    if (stopped) {
        effect.stopped = true;
        effect.seconds_left = std::max(effect.seconds_left, behaviour.seconds_once_stopped);
    } else if (!(effect.seconds_left > 0.0F)) {
        effect.stopped = true;
        effect.seconds_left += behaviour.seconds_once_stopped;
    }
    return effect.seconds_left > 0.0F;
}

void ActiveEffects::advance_effect(Effect effect, float seconds, const Obstacle& obstacle, const Vec3& camera,
                                   const Surroundings& around, std::vector<Effect>& still_alive) {
    const EffectBehaviour behaviour = behaviour_of(effect.kind);
    if (behaviour.follows != Follows::Nothing) {
        const auto creature = behaviour.follows == Follows::Source ? effect.bound.source : effect.bound.target;
        const auto body = creature && around.body_of ? around.body_of(*creature) : std::nullopt;
        if (body) {
            effect.heading = body->heading;
            switch (behaviour.follows) {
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
        if (behaviour.held && !effect.ending && creature && !(body && body->alive)) {
            effect.ending = true;
            effect.seconds_left = behaviour.fading_seconds;
        }
    }
    if (behaviour.held) {
        effect.seconds_left -= effect.ending ? seconds : 0.0F;
        if (!effect.ending || effect.seconds_left > 0.0F) {
            still_alive.push_back(effect);
        }
        return;
    }
    if (behaviour.homing) {
        if (advance_homing(effect, behaviour, seconds, obstacle, around)) {
            still_alive.push_back(effect);
        }
        return;
    }
    const auto leave_at = [&](const Vec3& at, float seconds_after) {
        finish(effect, behaviour, at, at, seconds_after, obstacle, camera, around, still_alive);
    };
    if (behaviour.speed > 0.0F && !effect.stopped) {
        const float flying = behaviour.seconds ? std::min(seconds, effect.seconds_left) : seconds;
        const Vec3 to = along(effect.position, effect.direction, behaviour.speed * flying);
        const Step step = fly(effect, to, obstacle, around);
        if (step.stopped) {
            const float flown = std::min(distance_between(effect.position, step.at) / behaviour.speed, flying);
            effect.met = step.met;
            leave_at(end_position(behaviour, camera, step.at), seconds - flown);
            if (effect.kind == LitKind::Orb) {
                effect.position = step.at;
                effect.stopped = true;
                effect.seconds_left = std::min(effect.seconds_left - flown, orb_seconds_once_stopped);
                advance_effect(effect, seconds - flown, obstacle, camera, around, still_alive);
            }
            return;
        }
        effect.position = step.at;
        effect.seconds_flown += flying;
        if (!behaviour.seconds) {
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
        leave_at(end_position(behaviour, camera, effect.position), seconds - flying);
        return;
    }
    if (behaviour.stream) {
        aim(effect, behaviour, around);
    }
    if (behaviour.beam) {
        if (!(behaviour.beam_reach > 0.0F)) {
            aim(effect, behaviour, around);
        }
        const Vec3 from =
            effect.position + Vec3{0.0F, is_lightning(effect.kind) ? over_the_start_of_lightning : 0.0F, 0.0F};
        const Vec3 to =
            behaviour.beam_reach > 0.0F ? along(effect.position, effect.direction, behaviour.beam_reach) : effect.end;
        effect.end = obstacle ? obstacle(from, to).value_or(to) : to;
        const auto met = around.creature_on
                             ? around.creature_on(from, effect.end, width_of_a_beam, effect.bound.source)
                             : std::nullopt;
        effect.met = met ? std::optional(met->creature) : std::nullopt;
        effect.end = met ? met->at : effect.end;
    }
    if (!behaviour.seconds || seconds < effect.seconds_left) {
        effect.seconds_left -= behaviour.seconds ? seconds : 0.0F;
        still_alive.push_back(effect);
        return;
    }
    if (!effect.stopped) {
        finish(effect, behaviour, effect.position, effect.position + Vec3{0.0F, flare_over_a_swirl, 0.0F},
               seconds - effect.seconds_left, obstacle, camera, around, still_alive);
    }
}

} // namespace odl::effects
