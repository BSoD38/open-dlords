#include "engine/effects/effect_system.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace odl::effects {

namespace {

using formats::Vec3;

using Textures = std::array<std::optional<std::uint16_t>, data::EmitterKind::max_textures>;

struct Sprite {
    std::uint16_t texture = 0;
    float half_width = 0;
    float half_height = 0;
    Blend blend = Blend::Additive;
};

// Behind the sprite, a frame of its texture picked anew every time it is drawn.
struct Glow {
    std::uint16_t texture = 0;
    float half_width = 0;
    float half_height = 0;
    // Out of 255.
    float alpha = 0;
};

struct Trail {
    std::uint16_t texture = 0;
    Blend blend = Blend::Alpha;
    // The most a puff rises, in world units a second.
    float rise = 0;
    float seconds = 0;
    float growth = 1.0F;
    float half_size = 0;
    // Between two puffs.
    float interval = 0;
    float opacity = 1.0F;
};

struct Follower {
    std::uint16_t kind = 0;
    Textures textures{};
    float scale = 1.0F;
};

// What the game draws of a kind of effect (1.5C `00522600`, `00523100`, `00523580`) and the
// emitters it makes for it (`00521e30`, `00522c20`, `00523c50`).
struct Look {
    std::optional<Glow> glow;
    std::optional<Sprite> sprite;
    std::optional<Trail> trail;
    std::array<std::optional<Follower>, 2> in_flight;
    std::array<std::optional<Follower>, 2> where_it_ends;
};

constexpr std::uint16_t burst_texture = 99;
constexpr float sprite_frames_per_second = 1.0F / 0.033F;
constexpr float turn = 1024.0F;
constexpr float turned_per_second = 1536.0F;
constexpr float swirl_radius = 1024.0F;
constexpr float swirl_height = 6144.0F;
constexpr int most_rise_shares = 100;
constexpr float whole = 255.0F;

constexpr Trail fire_trail{110, Blend::Alpha, 0.0F, 0.35F, 1.0F, 256.0F, 0.02F, 1.0F};
constexpr Trail shadow_trail{128, Blend::Multiply, 32.0F, 0.5F, 16.0F, 16.0F, 0.01F, 1.0F};

Look look_of(LitKind kind) {
    Look look;
    switch (kind) {
    case LitKind::Burst:
        look.sprite = {burst_texture, 1536.0F, 1536.0F, Blend::Alpha};
        break;
    case LitKind::FireMissile:
        look.glow = {110, 336.0F, 336.0F, 255.0F};
        look.sprite = {110, 256.0F, 256.0F, Blend::Additive};
        look.trail = fire_trail;
        look.in_flight = {Follower{41, {108}, 1.0F}, Follower{42, {110}, 1.0F}};
        look.where_it_ends = {Follower{43, {108}, 1.0F}, Follower{45, {110}, 1.0F}};
        break;
    case LitKind::Bolt:
        look.glow = {118, 440.0F, 440.0F, 180.0F};
        look.sprite = {115, 256.0F, 256.0F, Blend::Additive};
        look.in_flight = {Follower{51, {115, 116, 117}, 1.0F}, Follower{42, {115}, 0.85F}};
        look.where_it_ends = {Follower{52, {115, 115, 116}, 1.0F}, Follower{53, {115, 115, 116}, 1.0F}};
        break;
    case LitKind::ShadowMissile:
        look.glow = {126, 440.0F, 440.0F, 180.0F};
        look.sprite = {126, 256.0F, 256.0F, Blend::Additive};
        look.trail = shadow_trail;
        look.in_flight = {Follower{51, {126, 126, 126}, 1.0F}, Follower{42, {128}, 0.85F}};
        look.where_it_ends = {Follower{52, {126, 126, 126}, 1.0F}, Follower{53, {128, 128, 128}, 1.0F}};
        break;
    case LitKind::Orb:
        look.glow = {118, 440.0F, 220.0F, 255.0F};
        look.sprite = {108, 256.0F, 64.0F, Blend::Additive};
        look.in_flight = {Follower{54, {108, 119, 120}, 1.0F}, Follower{54, {108, 119, 120}, 1.0F}};
        look.where_it_ends = {Follower{53, {115, 115, 121}, 0.65F}, std::nullopt};
        break;
    case LitKind::Swirl:
        look.in_flight = {Follower{36, {95}, 1.0F}, Follower{37, {95}, 1.0F}};
        look.where_it_ends = {Follower{62, {95, 95, 95}, 2.0F}, Follower{63, {95, 95, 95}, 3.0F}};
        break;
    case LitKind::Flare:
    case LitKind::ShadowFlare:
        break;
    }
    return look;
}

Vec3 along_the_ground(float turned) {
    const float angle = turned * (2.0F * std::numbers::pi_v<float> / turn);
    return {std::sin(angle), 0.0F, std::cos(angle)};
}

} // namespace

EffectSystem::EffectSystem(const data::EffectTable& table, std::vector<std::uint16_t> frames_of_texture,
                           std::uint32_t seed)
    : frames_of_texture_(std::move(frames_of_texture)),
      lit_(std::max<unsigned>(frames_of(burst_texture), 1)),
      emitters_(table.emitters, frames_of_texture_, seed),
      random_(seed + 1) {}

std::uint16_t EffectSystem::frames_of(std::uint16_t texture) const {
    return texture < frames_of_texture_.size() ? frames_of_texture_[texture] : std::uint16_t{0};
}

void EffectSystem::launch(LitKind kind, const Vec3& from, const Vec3& to) {
    lit_.launch(kind, from, to);
}

void EffectSystem::clear() {
    lit_.clear();
    emitters_.clear();
    shown_.clear();
    seconds_owed_ = 0.0F;
}

void EffectSystem::advance(float seconds, const Obstacle& obstacle, const Vec3& camera) {
    while (seconds > 0.0F) {
        const float slice = std::min(seconds, Emitters::step_seconds);
        seconds -= slice;
        live(slice, obstacle, camera);
    }
}

void EffectSystem::stop_followers(const Shown& shown) {
    for (const auto& follower : shown.followers) {
        if (follower) {
            emitters_.stop(*follower);
        }
    }
}

void EffectSystem::live(float seconds, const Obstacle& obstacle, const Vec3& camera) {
    const auto texture_frames_by = [](double at) {
        return static_cast<std::uint64_t>(at * double{Emitters::texture_frames_per_second});
    };
    const auto texture_frames =
        static_cast<unsigned>(texture_frames_by(seconds_ + double{seconds}) - texture_frames_by(seconds_));
    seconds_ += double{seconds};

    lit_.advance(seconds, obstacle, camera);
    for (const auto& ending : lit_.endings()) {
        const auto shown =
            std::find_if(shown_.begin(), shown_.end(), [&](const Shown& s) { return s.id == ending.id; });
        if (shown != shown_.end()) {
            stop_followers(*shown);
            shown->stopped = true;
        }
        for (const auto& left : look_of(ending.kind).where_it_ends) {
            if (left) {
                emitters_.make(left->kind, ending.at, {std::nullopt, left->textures, left->scale});
            }
        }
    }
    const auto& alive = lit_.alive();
    std::erase_if(shown_, [&](const Shown& shown) {
        const bool gone =
            std::none_of(alive.begin(), alive.end(), [&](const LitEffect& e) { return e.id == shown.id; });
        if (gone) {
            stop_followers(shown);
        }
        return gone;
    });
    for (const auto& effect : alive) {
        auto shown = std::find_if(shown_.begin(), shown_.end(), [&](const Shown& s) { return s.id == effect.id; });
        if (shown == shown_.end()) {
            Shown first;
            first.id = effect.id;
            first.kind = effect.kind;
            first.last_position = effect.position;
            first.turned = effect.kind == LitKind::Orb ? static_cast<float>(random_.below(1024)) : 0.0F;
            shown_.push_back(std::move(first));
            shown = shown_.end() - 1;
        }
        follow(*shown, effect, seconds, texture_frames);
    }

    seconds_owed_ += seconds;
    while (seconds_owed_ >= Emitters::step_seconds) {
        seconds_owed_ -= Emitters::step_seconds;
        emitters_.step(obstacle);
    }
}

void EffectSystem::follow(Shown& shown, const LitEffect& effect, float seconds, unsigned texture_frames) {
    const Look look = look_of(effect.kind);
    shown.position = effect.position;
    shown.stopped = shown.stopped || effect.stopped;
    shown.seconds += seconds;
    shown.turned = std::fmod(shown.turned + turned_per_second * seconds, turn);

    if (look.sprite) {
        if (const auto frames = frames_of(look.sprite->texture); frames != 0) {
            if (effect.kind == LitKind::Burst) {
                const float shown_for = life_of(effect.kind, lit_.burst_frames()).seconds.value_or(0.0F) -
                                        effect.seconds_left;
                shown.sprite_frame = static_cast<std::uint16_t>(
                    std::min(static_cast<int>(shown_for / seconds_per_burst_frame), frames - 1));
            } else if (!shown.stopped) {
                shown.sprite_frame =
                    static_cast<std::uint16_t>(static_cast<int>(shown.seconds * sprite_frames_per_second) % frames);
            }
        }
    }
    if (look.glow) {
        shown.glow_frame = static_cast<std::uint16_t>(random_.below(frames_of(look.glow->texture)));
    }

    if (!shown.stopped) {
        const Vec3 round = along_the_ground(shown.turned);
        for (std::size_t i = 0; i < look.in_flight.size(); ++i) {
            const auto& follower = look.in_flight[i];
            if (!follower) {
                continue;
            }
            Vec3 at = effect.position;
            std::optional<Vec3> aimed;
            if (effect.kind == LitKind::Swirl) {
                at = {at.x + round.x * swirl_radius, at.y + (i == 1 ? swirl_height : 0.0F),
                      at.z + round.z * swirl_radius};
            } else if (effect.kind == LitKind::Orb) {
                aimed = i == 1 ? Vec3{-round.x, 0.0F, -round.z} : round;
            } else {
                aimed = Vec3{-effect.direction.x, -effect.direction.y, -effect.direction.z};
            }
            if (!shown.followers[i]) {
                shown.followers[i] = emitters_.make(follower->kind, at, {aimed, follower->textures, follower->scale});
            }
            if (shown.followers[i]) {
                emitters_.move(*shown.followers[i], at);
                if (aimed) {
                    emitters_.aim(*shown.followers[i], *aimed);
                }
            }
        }
    }

    if (look.trail) {
        const Trail& trail = *look.trail;
        const auto frames = frames_of(trail.texture);
        for (auto& puff : shown.trail) {
            puff.position.y += puff.rise * seconds;
            puff.seconds_left -= seconds;
            if (frames != 0) {
                puff.frame = static_cast<std::uint16_t>((puff.frame + texture_frames) % frames);
            }
        }
        std::erase_if(shown.trail, [](const TrailPuff& puff) { return !(puff.seconds_left > 0.0F); });
        shown.seconds_since_a_puff += seconds;
        const auto due = static_cast<int>(std::floor(shown.seconds_since_a_puff / trail.interval));
        shown.seconds_since_a_puff -= static_cast<float>(due) * trail.interval;
        for (int n = 0; n < due; ++n) {
            const float back = static_cast<float>(n) / static_cast<float>(due);
            TrailPuff puff;
            puff.position = {std::lerp(effect.position.x, shown.last_position.x, back),
                             std::lerp(effect.position.y, shown.last_position.y, back),
                             std::lerp(effect.position.z, shown.last_position.z, back)};
            puff.rise = static_cast<float>(random_.below(most_rise_shares)) * trail.rise * 0.01F;
            puff.growth = (static_cast<float>(random_.below(20)) * 0.025F + 0.5F) * trail.growth;
            puff.seconds_left = trail.seconds;
            puff.frame = static_cast<std::uint16_t>(random_.below(frames));
            shown.trail.push_back(puff);
        }
    }
    shown.last_position = effect.position;
}

void EffectSystem::billboards(std::vector<Billboard>& to, const Vec3& camera, const LightingAt& lighting_at) const {
    for (const auto& shown : shown_) {
        const Look look = look_of(shown.kind);
        if (look.glow && frames_of(look.glow->texture) != 0) {
            to.push_back({shown.position, look.glow->half_width, look.glow->half_height, look.glow->texture,
                          shown.glow_frame, look.glow->alpha / whole, Blend::Alpha, false});
        }
        if (look.sprite && frames_of(look.sprite->texture) != 0) {
            to.push_back({shown.position, look.sprite->half_width, look.sprite->half_height, look.sprite->texture,
                          shown.sprite_frame, 1.0F, look.sprite->blend, false});
        }
        if (look.trail && frames_of(look.trail->texture) != 0) {
            const Trail& trail = *look.trail;
            for (const auto& puff : shown.trail) {
                const float left = puff.seconds_left / trail.seconds;
                const float alpha = std::trunc(std::trunc(left * whole) * trail.opacity);
                const float half_size = std::floor(trail.half_size * (puff.growth - (puff.growth - 1.0F) * left));
                to.push_back({puff.position, half_size, half_size, trail.texture, puff.frame, alpha / whole,
                              trail.blend, false});
            }
        }
    }
    emitters_.billboards(to, camera, seconds_owed_, lighting_at);
}

} // namespace odl::effects
