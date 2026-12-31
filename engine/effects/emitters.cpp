#include "engine/effects/emitters.h"

#include "engine/level/props.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <utility>

namespace odl::effects {

namespace {

using formats::Vec3;

constexpr float gravity_scale = 100.0F;
constexpr float speed_kept_by_a_bounce = 0.8F;
constexpr float spread_scale = 0.01F;
constexpr std::int32_t random_extent = 1024;
constexpr float max_channel = 255.0F;
constexpr float faint_share = 0.2F;
constexpr float dim_share = 0.35F;
constexpr float half_opaque_share = 0.5F;
// The offset between the lines traced to find which direction a surface faces.
constexpr float apart = 8.0F;
constexpr std::uint32_t circles = emitter_flag::ring | emitter_flag::sphere;
constexpr std::int32_t angle_units_per_turn = 1024;
// The game uses 3.14 for pi when it turns a circling particle (1.5C `00485130`).
constexpr float circling_radians_per_unit = 6.28F / 1024.0F;
constexpr float quarter_turn = 1.57F;
constexpr float sphere_flatness = 0.25F;
constexpr float funnel_rise = 4.0F;
constexpr float funnel_width = 1024.0F;
constexpr float ring_turn_rate = 200.0F;

Vec3 normalized_or(const Vec3& vector, const Vec3& otherwise) {
    const float length = formats::length(vector);
    return length > 0.0F ? vector * (1.0F / length) : otherwise;
}

Vec3 any_direction(Random& random, bool level) {
    const auto component = [&]() { return static_cast<float>(random_extent / 2 - random.below(random_extent)); };
    const float x = component();
    const float y = component();
    const float z = component();
    return normalized_or({x, level ? 0.0F : y, z}, {1.0F, 0.0F, 0.0F});
}

// The normal of the surface that stops the line from `from` to `to` at `hit`, pointing towards `from`.
// Found from where the surface stops two other lines next to the first.
Vec3 facing(const Obstacle& obstacle, const Vec3& from, const Vec3& to, const Vec3& hit) {
    const Vec3 back = normalized_or(from - to, {0.0F, 1.0F, 0.0F});
    const Vec3 not_along = std::abs(back.y) < 0.9F ? Vec3{0.0F, 1.0F, 0.0F} : Vec3{1.0F, 0.0F, 0.0F};
    const Vec3 aside = normalized_or(cross(back, not_along), {1.0F, 0.0F, 0.0F});
    const Vec3 across = cross(back, aside);
    const auto beside = [&](const Vec3& offset) {
        // Longer at both ends, so that a line beside one that barely meets the surface meets it.
        return obstacle(from + back * apart + offset, to - back * (2.0F * apart) + offset);
    };
    const auto first = beside(aside * apart);
    const auto second = beside(across * apart);
    if (!first || !second) {
        return back;
    }
    const Vec3 normal = normalized_or(cross(*first - hit, *second - hit), back);
    return dot(normal, back) < 0.0F ? normal * -1.0F : normal;
}

// The position of a circling particle at a given angle of its orbit (1.5C `00485130`).
Vec3 circling(const Emitter& emitter, std::uint32_t flags, const Particle& particle, float angle) {
    const float turned = angle * circling_radians_per_unit;
    Vec3 out{std::sin(turned), 0.0F, std::cos(turned)};
    if ((flags & emitter_flag::ring) != 0) {
        out = out * particle.radius;
        out.y = particle.height;
        return emitter.position + out;
    }
    const float up = std::sin(std::abs(particle.height) * quarter_turn) * sphere_flatness;
    out.y = particle.height < 0.0F ? -up : up;
    out = normalized_or(out, out);
    float radius = particle.radius;
    if ((flags & emitter_flag::funnel) != 0) {
        out.y += particle.height * funnel_rise;
        radius += particle.height * funnel_width;
    }
    return emitter.position + out * radius;
}

float ring_radius(const Emitter& emitter, const Particle& particle) {
    return std::max(static_cast<float>(emitter.jitter) * particle.age, 1.0F);
}

// The colour of a lit particle (1.5C `00412be0`).
std::array<float, 3> lit(const ParticleLighting& lighting, const Vec3& position) {
    auto colour = lighting.min_colour;
    for (const auto& light : lighting.lights) {
        const float range = std::max(light.range * level::world_units_per_level_unit, 1.0F);
        const float left = range - formats::length(position - light.position * level::world_units_per_level_unit);
        for (std::size_t part = 0; part < colour.size() && left > 0.0F; ++part) {
            colour[part] = std::max(colour[part], left * light.colour[part] * max_channel / range);
        }
    }
    for (auto& part : colour) {
        part = std::trunc(std::min(part, max_channel)) / max_channel;
    }
    return colour;
}

} // namespace

Emitters::Emitters(std::vector<data::EmitterKind> kinds, std::vector<std::uint16_t> frames_of_texture,
                   std::uint32_t seed)
    : kinds_(std::move(kinds)), frames_of_texture_(std::move(frames_of_texture)), random_(seed) {}

std::uint16_t Emitters::frames_of(std::uint16_t texture) const {
    return texture < frames_of_texture_.size() ? frames_of_texture_[texture] : std::uint16_t{0};
}

Emitter* Emitters::find(Id id) {
    const auto found = std::find_if(alive_.begin(), alive_.end(), [&](const Emitter& e) { return e.id == id; });
    return found == alive_.end() ? nullptr : &*found;
}

std::optional<Emitters::Id> Emitters::make(std::size_t number, const Vec3& position, const EmitterSetup& setup) {
    if (number >= kinds_.size()) {
        return std::nullopt;
    }
    const auto& kind = kinds_[number];
    const auto scaled = [&](std::int32_t value) {
        return static_cast<std::int32_t>(static_cast<float>(value) * setup.scale);
    };
    Emitter emitter;
    emitter.id = ++last_id_;
    emitter.kind = static_cast<std::uint16_t>(number);
    emitter.position = position;
    const Vec3 of_the_kind{kind.direction[0], kind.direction[1], kind.direction[2]};
    const bool takes_a_direction = (kind.flags & emitter_flag::rings) != 0 && setup.direction;
    emitter.direction = normalized_or(takes_a_direction ? *setup.direction : of_the_kind, {0.0F, 1.0F, 0.0F});
    emitter.seconds_left = setup.lasting ? 1.0F : setup.seconds.value_or(kind.seconds);
    emitter.lasting = setup.lasting;
    emitter.gravity = kind.gravity * setup.scale;
    emitter.jitter = scaled(kind.jitter);
    emitter.speed = scaled(setup.speed.value_or(kind.speed));
    emitter.speed_range = scaled(kind.speed_range);
    emitter.size = scaled(kind.size);
    emitter.size_range = scaled(kind.size_range);
    for (std::size_t place = 0; place < setup.textures.size(); ++place) {
        if (setup.textures[place]) {
            emitter.textures.push_back(*setup.textures[place]);
        } else if (place < kind.textures.size()) {
            emitter.textures.push_back(kind.textures[place]);
        } else {
            break;
        }
    }
    emitter.seconds_since_a_particle =
        static_cast<float>(random_.below(static_cast<std::int32_t>(kind.interval * 1000.0F))) * 0.001F;
    alive_.push_back(std::move(emitter));
    return last_id_;
}

void Emitters::move(Id id, const Vec3& position) {
    if (auto* emitter = find(id)) {
        emitter->position = position;
    }
}

void Emitters::aim(Id id, const Vec3& direction) {
    if (auto* emitter = find(id)) {
        emitter->direction = normalized_or(direction, emitter->direction);
    }
}

void Emitters::stop(Id id) {
    if (auto* emitter = find(id)) {
        emitter->seconds_left = 0.0F;
    }
}

void Emitters::clear() {
    alive_.clear();
}

std::size_t Emitters::particle_count() const {
    std::size_t count = 0;
    for (const auto& emitter : alive_) {
        count += emitter.particles.size();
    }
    return count;
}

void Emitters::fade(const Emitter& emitter, const data::EmitterKind& kind, Particle& particle) const {
    float shown = 0.0F;
    if (particle.phase == 0) {
        shown = 1.0F - particle.seconds_left / kind.phase_seconds[0];
    } else if (particle.phase == 1) {
        shown = 1.0F;
    } else if (particle.phase == 2) {
        shown = particle.seconds_left / kind.phase_seconds[2];
    }
    if ((kind.flags & emitter_flag::texture_by_phase) != 0 && particle.phase < 3 && !emitter.textures.empty()) {
        particle.texture =
            static_cast<std::uint8_t>(std::min<std::size_t>(particle.phase, emitter.textures.size() - 1));
    }
    if ((kind.flags & emitter_flag::grows_in) != 0) {
        particle.size = static_cast<float>(emitter.size) * shown + static_cast<float>(emitter.size_range);
    }
    if ((kind.flags & emitter_flag::shrinks) != 0) {
        particle.size = particle.size * 0.5F * shown + particle.size * 0.5F;
    }
    if ((kind.flags & emitter_flag::slows) != 0) {
        particle.speed = particle.speed * 0.5F * shown + particle.speed * 0.5F;
    }
    float alpha = std::trunc(std::clamp(shown, 0.0F, 1.0F) * max_channel);
    if ((kind.flags & emitter_flag::faint) != 0) {
        alpha = std::trunc(alpha * faint_share);
    } else if ((kind.flags & emitter_flag::dim) != 0) {
        alpha = std::trunc(alpha * dim_share);
    } else if ((kind.flags & emitter_flag::half_opaque) != 0) {
        alpha = std::trunc(alpha * half_opaque_share);
    }
    particle.alpha = static_cast<std::uint8_t>(alpha);
}

Particle Emitters::emitted(Emitter& emitter, const data::EmitterKind& kind, float seconds_ago) {
    Particle particle;
    particle.age = seconds_ago;
    particle.seconds_left = -seconds_ago;
    while (particle.phase < 3) {
        particle.seconds_left += kind.phase_seconds[particle.phase];
        if (particle.seconds_left > 0.0F) {
            break;
        }
        ++particle.phase;
    }
    if (particle.phase >= 3) {
        return particle;
    }
    const auto around = [&](std::int32_t middle, std::int32_t range) {
        return static_cast<float>(middle - random_.below(range * 2) + range);
    };
    const bool rings = (kind.flags & emitter_flag::rings) != 0;
    if (rings) {
        // Successive rings turn in opposite directions.
        particle.speed = static_cast<float>(emitter.speed);
        particle.spin = static_cast<float>(emitter.speed_range);
        emitter.speed_range = -emitter.speed_range;
    } else {
        particle.speed = around(emitter.speed, emitter.speed_range);
    }
    particle.size = around(emitter.size, emitter.size_range);
    const float by_gravity = seconds_ago * seconds_ago * emitter.gravity * step_seconds * gravity_scale;
    if ((kind.flags & circles) != 0) {
        particle.angle = static_cast<float>(random_.below(angle_units_per_turn));
        const float reach = static_cast<float>(kind.spread - random_.below(kind.spread * 2)) + emitter.direction.x;
        const float share = static_cast<float>(random_.below(0x8000)) / 32768.0F;
        if ((kind.flags & emitter_flag::ring) != 0) {
            const float level = std::cos(share * quarter_turn);
            particle.height = (1.0F - level) * reach;
            if (random_.below(2) == 0) {
                particle.height = -particle.height;
            }
            particle.radius = std::max(reach * level, 1.0F) + by_gravity;
        } else {
            particle.height = share;
            if ((kind.flags & emitter_flag::funnel) == 0 && random_.below(2) != 0) {
                particle.height = -particle.height;
            }
            particle.radius = reach + by_gravity;
        }
        particle.position = circling(emitter, kind.flags, particle, particle.angle);
    } else {
        if ((kind.flags & emitter_flag::cone) != 0) {
            const Vec3 any = any_direction(random_, false);
            const Vec3 aside =
                normalized_or(any - emitter.direction * dot(any, emitter.direction), {0.0F, 0.0F, 0.0F});
            const float tilt = static_cast<float>(random_.below(kind.spread)) * spread_scale;
            particle.direction = normalized_or(emitter.direction + aside * tilt, emitter.direction);
        } else {
            particle.direction = any_direction(random_, false);
        }
        particle.position = emitter.position + particle.direction * (particle.speed * seconds_ago);
        particle.position.y -= by_gravity;
        if (const auto distance = rings ? 0 : random_.below(emitter.jitter); distance != 0) {
            const Vec3 direction = any_direction(random_, (kind.flags & emitter_flag::level_jitter) != 0);
            particle.position = particle.position + direction * static_cast<float>(distance);
        }
    }
    // The game applies the fade before it sets the speed and the size, so the first fade must change
    // neither.
    const float speed = particle.speed;
    const float size = particle.size;
    fade(emitter, kind, particle);
    particle.speed = speed;
    particle.size = size;
    if (!emitter.textures.empty()) {
        if ((kind.flags & emitter_flag::texture_by_phase) == 0) {
            particle.texture =
                static_cast<std::uint8_t>(random_.below(static_cast<std::int32_t>(emitter.textures.size())));
        }
        particle.frame = static_cast<std::uint16_t>(random_.below(frames_of(emitter.textures[particle.texture])));
    }
    return particle;
}

bool Emitters::age(Emitter& emitter, const data::EmitterKind& kind, Particle& particle, const Obstacle& obstacle,
                   unsigned texture_frames, std::vector<Emitter>& made) {
    const auto leave_the_next = [&](const std::optional<Vec3>& direction) {
        if (emitter.lasting || !kind.next) {
            return;
        }
        EmitterSetup setup;
        setup.direction = direction;
        // `make` appends to `alive_`. Move the new emitter to `made` until the step is over.
        if (make(*kind.next, particle.position, setup)) {
            made.push_back(std::move(alive_.back()));
            alive_.pop_back();
        }
    };
    if ((kind.flags & emitter_flag::leaps_in) != 0 && particle.phase == 0) {
        particle.position = particle.position + particle.direction * (particle.speed * kind.phase_seconds[0]);
        particle.seconds_left = 0.0F;
    }
    particle.seconds_left -= step_seconds;
    if (!(particle.seconds_left > 0.0F)) {
        ++particle.phase;
        while (particle.phase < 3) {
            particle.seconds_left += kind.phase_seconds[particle.phase];
            if (particle.seconds_left > 0.0F) {
                break;
            }
            ++particle.phase;
        }
        if (particle.phase >= 3) {
            if ((kind.flags & emitter_flag::ends_on_a_hit) == 0) {
                leave_the_next(std::nullopt);
            }
            return false;
        }
    }
    fade(emitter, kind, particle);
    particle.age += step_seconds;
    const float by_gravity = particle.age * particle.age * emitter.gravity * step_seconds * gravity_scale;
    const Vec3 from = particle.position;
    constexpr std::uint32_t collides = emitter_flag::bounces | emitter_flag::ends_on_a_hit;
    if ((kind.flags & circles) != 0) {
        particle.radius += by_gravity;
        const float turned = particle.angle + particle.speed * step_seconds;
        particle.angle = turned - std::floor(turned / angle_units_per_turn) * angle_units_per_turn;
        particle.position = circling(emitter, kind.flags, particle, particle.angle);
    } else {
        particle.position = from + particle.direction * (particle.speed * step_seconds);
        particle.position.y -= by_gravity;
    }
    if ((kind.flags & circles) == 0 && (kind.flags & collides) != 0 && obstacle) {
        if (const auto hit = obstacle(from, particle.position)) {
            const Vec3 normal = facing(obstacle, from, particle.position, *hit);
            particle.position = *hit;
            if ((kind.flags & emitter_flag::bounces) != 0) {
                particle.direction = normalized_or(
                    particle.direction - normal * (2.0F * dot(particle.direction, normal)), normal);
                particle.age = 0.0F;
                particle.speed *= speed_kept_by_a_bounce;
            } else {
                particle.seconds_left = 0.0F;
                particle.phase = 2;
                leave_the_next(normal);
            }
        }
    }
    if ((kind.flags & emitter_flag::still_frame) == 0 && !emitter.textures.empty()) {
        if (const auto frames = frames_of(emitter.textures[particle.texture]); frames != 0) {
            particle.frame = static_cast<std::uint16_t>((particle.frame + texture_frames) % frames);
        }
    }
    return true;
}

void Emitters::step(const Obstacle& obstacle) {
    const auto frames_by = [](std::uint64_t steps) {
        return static_cast<std::uint64_t>(static_cast<double>(steps) * double{texture_frames_per_second} *
                                          double{step_seconds});
    };
    const auto texture_frames = static_cast<unsigned>(frames_by(steps_ + 1) - frames_by(steps_));
    ++steps_;
    std::vector<Emitter> made;
    // An emitter made in this step takes its first step in the next one.
    const std::size_t count = alive_.size();
    for (std::size_t i = 0; i < count; ++i) {
        // Moved out by value: creating the next kind of emitter can reallocate `alive_`.
        Emitter emitter = std::move(alive_[i]);
        const auto& kind = kinds_[emitter.kind];
        emitter.seconds_since_a_particle += step_seconds;
        std::erase_if(emitter.particles, [&](Particle& particle) {
            return !age(emitter, kind, particle, obstacle, texture_frames, made);
        });
        if (emitter.seconds_left > 0.0F && kind.interval > 0.0F && emitter.seconds_since_a_particle >= kind.interval) {
            const auto due = static_cast<std::uint32_t>(std::floor(emitter.seconds_since_a_particle / kind.interval));
            for (std::uint32_t n = 0; n < due && emitter.particles.size() < kind.max_particles; ++n) {
                emitter.seconds_since_a_particle -= kind.interval;
                auto particle = emitted(emitter, kind, static_cast<float>(n) * kind.interval);
                if (particle.phase < 3) {
                    emitter.particles.push_back(particle);
                }
            }
        }
        if (!emitter.lasting) {
            emitter.seconds_left -= step_seconds;
        }
        alive_[i] = std::move(emitter);
    }
    std::erase_if(alive_, [](const Emitter& e) { return !(e.seconds_left > 0.0F) && e.particles.empty(); });
    for (auto& emitter : made) {
        alive_.push_back(std::move(emitter));
    }
}

void Emitters::run(Id id, float seconds, const Obstacle& obstacle) {
    const auto found = std::ranges::find(alive_, id, &Emitter::id);
    if (found == alive_.end()) {
        return;
    }
    std::vector<Emitter> alone;
    alone.push_back(std::move(*found));
    alive_.erase(found);
    alive_.swap(alone);
    for (auto steps = std::lround(seconds / step_seconds); steps > 0; --steps) {
        step(obstacle);
    }
    alive_.swap(alone);
    std::ranges::move(alone, std::back_inserter(alive_));
}

// For a kind drawn as rings, each particle is a turning ring of sprites around its flight direction, which
// widens with age (1.5C `00489cd0`).
void Emitters::ring(std::vector<Billboard>& to, const Emitter& emitter, const data::EmitterKind& kind,
                    const Particle& particle, const Vec3& centre) const {
    // Deliberately not normalized: the steeper the particle flies, the narrower the ring is along this
    // axis.
    const Vec3 across{particle.direction.z, 0.0F, -particle.direction.x};
    const Vec3 upright = normalized_or(cross(particle.direction, across), {0.0F, 0.0F, 0.0F});
    const float radius = ring_radius(emitter, particle);
    float angle = particle.spin * particle.age * ring_turn_rate;
    for (std::int32_t link = 0; link < kind.spread; ++link) {
        const float turned = std::trunc(angle) * (2.0F * std::numbers::pi_v<float> / angle_units_per_turn);
        const auto texture = emitter.textures[static_cast<std::size_t>(link) % emitter.textures.size()];
        const std::int32_t frames = std::max<std::int32_t>(frames_of(texture), 1);
        to.push_back({centre + (upright * std::cos(turned) - across * std::sin(turned)) * radius, particle.size,
                      particle.size, texture, static_cast<std::uint16_t>((particle.frame + link) % frames),
                      static_cast<float>(particle.alpha) / max_channel, kind.blend, false});
        angle += static_cast<float>(angle_units_per_turn) / static_cast<float>(kind.spread);
    }
}

void Emitters::billboards(std::vector<Billboard>& to, const Vec3& camera, float seconds_ahead,
                          const LightingAt& lighting_at, const InView& in_view) const {
    struct Shown {
        const Particle* particle = nullptr;
        Vec3 centre;
    };
    std::vector<Shown> shown;
    for (const auto& emitter : alive_) {
        if (emitter.textures.empty()) {
            continue;
        }
        const auto& kind = kinds_[emitter.kind];
        const bool rings = (kind.flags & emitter_flag::rings) != 0;
        shown.clear();
        for (auto particle = emitter.particles.rbegin(); particle != emitter.particles.rend(); ++particle) {
            if (particle->alpha != 0) {
                shown.push_back({&*particle, (kind.flags & circles) != 0
                                                 ? circling(emitter, kind.flags, *particle,
                                                            particle->angle + particle->speed * seconds_ahead)
                                                 : particle->position +
                                                       particle->direction * (particle->speed * seconds_ahead)});
            }
        }
        if (shown.empty()) {
            continue;
        }
        if (in_view) {
            Vec3 low = shown.front().centre;
            Vec3 high = low;
            for (const auto& [particle, centre] : shown) {
                // The distance to the corners of the sprite, for any view orientation.
                const float reach = std::abs(particle->size) * std::numbers::sqrt2_v<float> +
                                    (rings ? ring_radius(emitter, *particle) : 0.0F);
                low = {std::min(low.x, centre.x - reach), std::min(low.y, centre.y - reach),
                       std::min(low.z, centre.z - reach)};
                high = {std::max(high.x, centre.x + reach), std::max(high.y, centre.y + reach),
                        std::max(high.z, centre.z + reach)};
            }
            if (!in_view(low, high)) {
                continue;
            }
        }
        if (!rings && (kind.flags & emitter_flag::by_depth) != 0) {
            const auto away = [&](const Shown& one) {
                const Vec3 from_camera = one.particle->position - camera;
                return dot(from_camera, from_camera);
            };
            std::stable_sort(shown.begin(), shown.end(),
                             [&](const Shown& a, const Shown& b) { return away(a) > away(b); });
        }
        std::optional<ParticleLighting> lighting;
        if (!rings && (kind.flags & emitter_flag::lit) != 0 && lighting_at) {
            lighting = lighting_at(emitter.position);
        }
        for (const auto& [particle, centre] : shown) {
            if (rings) {
                ring(to, emitter, kind, *particle, centre);
                continue;
            }
            to.push_back({centre, particle->size, particle->size, emitter.textures[particle->texture], particle->frame,
                          static_cast<float>(particle->alpha) / max_channel, kind.blend, true,
                          lighting ? lit(*lighting, particle->position) : std::array{1.0F, 1.0F, 1.0F}});
        }
    }
}

} // namespace odl::effects
