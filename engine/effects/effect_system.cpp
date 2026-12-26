#include "engine/effects/effect_system.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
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
    float frames_per_second = 1.0F / 0.033F;
    // The frames it shows in turn; every frame of its texture when there are none.
    std::span<const std::uint8_t> sequence{};
    // A burst shows its frames once, and its life is as long as they take.
    bool once = false;
    // Fades out as its effect's life does.
    bool fades = false;
};

// Behind the sprite, a frame of its texture picked anew every time it is drawn.
struct Glow {
    std::uint16_t texture = 0;
    float half_width = 0;
    float half_height = 0;
    // Out of 255.
    float alpha = 0;
};

// Sprites one behind another along the way a missile flies, each on a frame picked anew every
// time it is drawn.
struct Row {
    std::uint16_t texture = 0;
    float half_size = 0;
    float spacing = 0;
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

// What the game draws of a kind of effect (1.5C `00522600`, `00523100`, `00523580`, `00521cc0`,
// `00523b60`) and the emitters it makes for it (`00521e30`, `00522c20`, `00523c50`, `00522a50`,
// `00523990`, `00523a40`, `00523f90`, `00521c00`).
struct Look {
    std::optional<Glow> glow;
    std::optional<Sprite> sprite;
    std::optional<Row> row;
    std::optional<Trail> trail;
    std::array<std::optional<Follower>, 2> in_flight;
    std::array<std::optional<Follower>, 2> where_it_ends;
    // Out of 255: the opacity that the glow reaches over its first second, and the sprite
    // twice that. Nothing when the kind is drawn in full from the start.
    float fades_in_to = 0;
    // How far behind the effect its glow and its sprite are drawn.
    float behind = 0;
};

constexpr std::uint16_t burst_texture = 99;
constexpr std::uint16_t other_burst_texture = 100;
constexpr float turn = 1024.0F;
constexpr float turned_per_second = 1536.0F;
constexpr float swirl_radius = 1024.0F;
constexpr float swirl_height = 6144.0F;
constexpr int most_rise_shares = 100;
constexpr float whole = 255.0F;

constexpr Trail fire_trail{110, Blend::Alpha, 0.0F, 0.35F, 1.0F, 256.0F, 0.02F, 1.0F};
constexpr Trail shadow_trail{128, Blend::Multiply, 32.0F, 0.5F, 16.0F, 16.0F, 0.01F, 1.0F};
constexpr Trail spark_trail{95, Blend::Alpha, 0.0F, 0.1F, 1.0F, 256.0F, 0.015F, 0.35F};
constexpr std::array<std::uint8_t, 6> wide_sprite_frames{0, 1, 0, 2, 3, 2};

Sprite burst_of(std::uint16_t texture) {
    return {texture, 1536.0F, 1536.0F, Blend::Alpha, 1.0F / seconds_per_burst_frame, {}, true};
}

// Two emitters where the effect is, which is then over.
Look puff_of(std::uint16_t texture) {
    Look look;
    look.where_it_ends = {Follower{43, {texture}, 0.75F}, Follower{45, {texture}, 0.75F}};
    return look;
}

// A wide glow and a sprite that fade in behind the missile, and one emitter with it.
Look faint_missile_of(std::uint16_t glow, std::uint16_t sprite, std::uint16_t particles) {
    Look look;
    look.glow = {glow, 3072.0F, 3072.0F, 0.0F};
    look.sprite = {sprite, 768.0F, 768.0F, Blend::Additive, 1.0F / 0.333F};
    look.in_flight = {Follower{71, {particles}, 1.0F}, std::nullopt};
    look.fades_in_to = 32.0F;
    look.behind = 1024.0F;
    return look;
}

Look row_missile_of(std::uint16_t texture) {
    Look look;
    look.row = {texture, 64.0F, 28.0F};
    look.where_it_ends = {Follower{32, {texture}, 1.0F}, std::nullopt};
    return look;
}

Look look_of(EffectKind kind) {
    Look look;
    switch (kind.number) {
    case 102:
        look.sprite = burst_of(burst_texture);
        break;
    case 103:
        look.sprite = burst_of(other_burst_texture);
        break;
    case 111:
        look.glow = {110, 336.0F, 336.0F, 255.0F};
        look.sprite = {110, 256.0F, 256.0F, Blend::Additive};
        look.trail = fire_trail;
        look.in_flight = {Follower{41, {108}, 1.0F}, Follower{42, {110}, 1.0F}};
        look.where_it_ends = {Follower{43, {108}, 1.0F}, Follower{45, {110}, 1.0F}};
        break;
    case 115:
        look.glow = {118, 440.0F, 440.0F, 180.0F};
        look.sprite = {115, 256.0F, 256.0F, Blend::Additive};
        look.in_flight = {Follower{51, {115, 116, 117}, 1.0F}, Follower{42, {115}, 0.85F}};
        look.where_it_ends = {Follower{52, {115, 115, 116}, 1.0F}, Follower{53, {115, 115, 116}, 1.0F}};
        break;
    case 126:
        look.glow = {126, 440.0F, 440.0F, 180.0F};
        look.sprite = {126, 256.0F, 256.0F, Blend::Additive};
        look.trail = shadow_trail;
        look.in_flight = {Follower{51, {126, 126, 126}, 1.0F}, Follower{42, {128}, 0.85F}};
        look.where_it_ends = {Follower{52, {126, 126, 126}, 1.0F}, Follower{53, {128, 128, 128}, 1.0F}};
        break;
    case 117:
        look.glow = {118, 440.0F, 220.0F, 255.0F};
        look.sprite = {108, 256.0F, 64.0F, Blend::Additive};
        look.in_flight = {Follower{54, {108, 119, 120}, 1.0F}, Follower{54, {108, 119, 120}, 1.0F}};
        look.where_it_ends = {Follower{53, {115, 115, 121}, 0.65F}, std::nullopt};
        break;
    case 121:
        look.in_flight = {Follower{36, {95}, 1.0F}, Follower{37, {95}, 1.0F}};
        look.where_it_ends = {Follower{62, {95, 95, 95}, 2.0F}, Follower{63, {95, 95, 95}, 3.0F}};
        break;
    case 23:
        look.glow = {10, 420.0F, 420.0F, 255.0F};
        look.sprite = {9, 256.0F, 256.0F, Blend::Alpha};
        look.in_flight = {Follower{75, {11, 10}, 1.0F}, Follower{76, {10}, 1.0F}};
        look.where_it_ends = {Follower{77, {11, 10}, 1.0F}, Follower{78, {9, 10}, 1.0F}};
        break;
    case 36:
        look.sprite = {30, 160.0F, 160.0F, Blend::Additive};
        look.in_flight = {Follower{51, {30, 30, 30}, 1.0F}, Follower{42, {30}, 0.65F}};
        look.where_it_ends = {Follower{52, {30, 30, 30}, 0.65F}, Follower{53, {30, 30, 30}, 0.65F}};
        break;
    case 98:
        look.sprite = {95, 256.0F, 256.0F, Blend::Additive};
        look.trail = spark_trail;
        break;
    case 99:
        look.sprite = {96, 256.0F, 256.0F, Blend::Additive};
        break;
    case 100:
        look.sprite = {97, 256.0F, 256.0F, Blend::Additive};
        break;
    case 128:
        return faint_missile_of(114, 128, 131);
    case 129:
        return faint_missile_of(118, 134, 108);
    case 130:
        return faint_missile_of(106, 133, 120);
    case 131:
        return faint_missile_of(135, 127, 132);
    case 97:
        return row_missile_of(94);
    case 101:
        return row_missile_of(98);
    case 120:
        look.sprite = {125, 1024.0F, 512.0F, Blend::Alpha, 1.0F / 0.0625F, wide_sprite_frames, false, true};
        break;
    case 123:
        look.in_flight = {Follower{66, {128}, 2.5F}, std::nullopt};
        break;
    case 21:
    case 114:
        return puff_of(95);
    case 95:
        return puff_of(30);
    case 96:
        return puff_of(115);
    case 118:
        return puff_of(116);
    case 122:
        return puff_of(110);
    case 125:
        return puff_of(126);
    case 68:
        look.where_it_ends = {Follower{77, {11, 10}, 0.75F}, Follower{78, {9, 10}, 0.75F}};
        break;
    case 109:
        look.where_it_ends = {Follower{39, {108}, 1.0F}, Follower{44, {109}, 1.0F}};
        break;
    case 110:
        look.where_it_ends = {Follower{40, {107}, 1.0F}, std::nullopt};
        break;
    case 113:
        look.where_it_ends = {Follower{49, {109}, 2.5F}, std::nullopt};
        break;
    case 132:
        look.where_it_ends = {Follower{72, {137}, 2.5F}, std::nullopt};
        break;
    default:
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
      lives_(std::max<unsigned>(frames_of(burst_texture), 1), frames_of(other_burst_texture)),
      emitters_(table.emitters, frames_of_texture_, seed),
      random_(seed + 1) {}

std::uint16_t EffectSystem::frames_of(std::uint16_t texture) const {
    return texture < frames_of_texture_.size() ? frames_of_texture_[texture] : std::uint16_t{0};
}

bool EffectSystem::launch(EffectKind kind, const Vec3& from, const Vec3& to) {
    return lives_.launch(kind, from, to);
}

void EffectSystem::clear() {
    lives_.clear();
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

    lives_.advance(seconds, obstacle, camera);
    for (const auto& ending : lives_.endings()) {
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
    const auto& alive = lives_.alive();
    std::erase_if(shown_, [&](const Shown& shown) {
        const bool gone =
            std::none_of(alive.begin(), alive.end(), [&](const Effect& e) { return e.id == shown.id; });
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

void EffectSystem::follow(Shown& shown, const Effect& effect, float seconds, unsigned texture_frames) {
    const Look look = look_of(effect.kind);
    const Life life = lives_.life_of(effect.kind);
    shown.position = effect.position;
    shown.direction = effect.direction;
    shown.stopped = shown.stopped || effect.stopped;
    shown.seconds += seconds;
    shown.turned = std::fmod(shown.turned + turned_per_second * seconds, turn);

    if (look.sprite) {
        const Sprite& sprite = *look.sprite;
        if (const auto frames = frames_of(sprite.texture); frames != 0) {
            if (sprite.once) {
                const float shown_for = life.seconds.value_or(0.0F) - effect.seconds_left;
                shown.sprite_frame = static_cast<std::uint16_t>(
                    std::min(static_cast<int>(shown_for / seconds_per_burst_frame), frames - 1));
            } else if (!shown.stopped) {
                const auto step = static_cast<std::size_t>(shown.seconds * sprite.frames_per_second);
                shown.sprite_frame = static_cast<std::uint16_t>(
                    sprite.sequence.empty() ? step % frames
                                            : std::min<std::size_t>(sprite.sequence[step % sprite.sequence.size()],
                                                                    frames - 1U));
            }
        }
        if (sprite.fades) {
            shown.sprite_opacity =
                std::max(std::trunc(effect.brightness(lives_.burst_frames()) * whole), 1.0F) / whole;
        }
    }
    if (look.glow) {
        shown.glow_frame = static_cast<std::uint16_t>(random_.below(frames_of(look.glow->texture)));
    }
    if (look.row) {
        for (auto& frame : shown.row_frames) {
            frame = static_cast<std::uint16_t>(random_.below(frames_of(look.row->texture)));
        }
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
            } else if (life.speed > 0.0F) {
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
        const Vec3 at = shown.position - shown.direction * look.behind;
        float glow_alpha = look.glow ? look.glow->alpha : 0.0F;
        float sprite_alpha = whole * shown.sprite_opacity;
        if (look.fades_in_to > 0.0F) {
            glow_alpha = std::trunc(std::min(shown.seconds, 1.0F) * look.fades_in_to);
            sprite_alpha = glow_alpha * 2.0F;
        }
        // The game draws neither before the glow has an opacity of 1 of 255.
        const bool faded_in = !(look.fades_in_to > 0.0F) || glow_alpha >= 1.0F;
        if (look.glow && faded_in && frames_of(look.glow->texture) != 0) {
            to.push_back({at, look.glow->half_width, look.glow->half_height, look.glow->texture, shown.glow_frame,
                          glow_alpha / whole, Blend::Alpha, false});
        }
        if (look.sprite && faded_in && frames_of(look.sprite->texture) != 0) {
            to.push_back({at, look.sprite->half_width, look.sprite->half_height, look.sprite->texture,
                          shown.sprite_frame, sprite_alpha / whole, look.sprite->blend, false});
        }
        if (look.row && frames_of(look.row->texture) != 0) {
            for (std::size_t place = 0; place < shown.row_frames.size(); ++place) {
                const float back = static_cast<float>(place) * look.row->spacing;
                to.push_back({shown.position - shown.direction * back, look.row->half_size, look.row->half_size,
                              look.row->texture, shown.row_frames[place], 1.0F, Blend::Additive, false});
            }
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
