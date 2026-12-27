#pragma once

#include "engine/data/effect_table.h"
#include "engine/effects/billboard.h"
#include "engine/effects/effect_lives.h"
#include "engine/effects/random.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace odl::effects {

// What a kind of emitter's flags say (docs/formats/effect-table.md#flags).
namespace emitter_flag {
inline constexpr std::uint32_t cone = 0x4;
inline constexpr std::uint32_t bounces = 0x8;
inline constexpr std::uint32_t ends_on_a_hit = 0x10;
inline constexpr std::uint32_t ring = 0x40;
inline constexpr std::uint32_t sphere = 0x80;
inline constexpr std::uint32_t funnel = 0x100;
inline constexpr std::uint32_t rings = 0x200;
inline constexpr std::uint32_t still_frame = 0x400;
inline constexpr std::uint32_t shrinks = 0x8000;
inline constexpr std::uint32_t slows = 0x10000;
inline constexpr std::uint32_t leaps_in = 0x20000;
inline constexpr std::uint32_t texture_by_phase = 0x80000;
inline constexpr std::uint32_t lit = 0x200000;
inline constexpr std::uint32_t dim = 0x400000;
inline constexpr std::uint32_t half_opaque = 0x800000;
inline constexpr std::uint32_t faint = 0x1000000;
inline constexpr std::uint32_t grows_in = 0x2000000;
inline constexpr std::uint32_t level_jitter = 0x4000000;
inline constexpr std::uint32_t by_depth = 0x8000000;
} // namespace emitter_flag

// In world units.
struct Particle {
    // Fading in, staying, fading out.
    std::uint8_t phase = 0;
    // Of its phase.
    float seconds_left = 0;
    float speed = 0;
    // Half the width and the height of its billboard.
    float size = 0;
    formats::Vec3 position;
    formats::Vec3 direction;
    // Since it last left the emitter or bounced.
    float age = 0;
    // Out of 255.
    std::uint8_t alpha = 0;
    // Which of its emitter's textures.
    std::uint8_t texture = 0;
    std::uint16_t frame = 0;
    // Of one that circles its emitter: how far out it is, where on its way round, 1,024 to a
    // turn, and how high. The height is in world units on a ring, and a share of the way up or
    // down a sphere, from -1 to 1.
    float radius = 0;
    float angle = 0;
    float height = 0;
    // Of one drawn as a ring of sprites: how fast and which way the ring turns.
    float spin = 0;
};

struct Emitter {
    std::uint32_t id = 0;
    std::uint16_t kind = 0;
    formats::Vec3 position;
    // A unit vector. Of a kind whose particles circle, the first number is added to how far out
    // they are.
    formats::Vec3 direction;
    // It emits while this is above 0.
    float seconds_left = 0;
    // It emits until it is stopped, and a particle of it that ends leaves no emitter.
    bool lasting = false;
    float seconds_since_a_particle = 0;
    // What follows is its kind's at the emitter's scale.
    float gravity = 0;
    std::int32_t jitter = 0;
    std::int32_t speed = 0;
    std::int32_t speed_range = 0;
    std::int32_t size = 0;
    std::int32_t size_range = 0;
    // Numbers of effect textures.
    std::vector<std::uint16_t> textures;
    // The latest last.
    std::vector<Particle> particles;
};

// How an emitter departs from its kind.
struct EmitterSetup {
    // In place of the kind's, for a kind drawn as rings. The game gives every emitter one and
    // makes any other kind with its own.
    std::optional<formats::Vec3> direction;
    // Each in place of the kind's texture of that place.
    std::array<std::optional<std::uint16_t>, data::EmitterKind::max_textures> textures{};
    float scale = 1.0F;
    // As the emitter of a prop: see `Emitter::lasting`.
    bool lasting = false;
    // In place of the kind's, before the scale.
    std::optional<std::int32_t> speed{};
    std::optional<float> seconds{};
};

// What lights the particles of an emitter whose kind is lit
// (docs/systems/effect-drawing.md#emitters-and-particles).
struct ParticleLighting {
    // The colour of a particle that no light reaches, out of 255. Where there is terrain, the
    // light of the day.
    std::array<float, 3> least{64.0F, 64.0F, 64.0F};
    // Those that reach the emitter. A particle takes in each channel the most that one gives it.
    std::vector<level::PointLight> lights;
};

// By the position of the emitter, in world units.
using LightingAt = std::function<ParticleLighting(const formats::Vec3&)>;

// Whether any of a box may be in view, by its corners in world units.
using InView = std::function<bool(const formats::Vec3& low, const formats::Vec3& high)>;

// The particle emitters of the game and their particles
// (docs/systems/effect-drawing.md#emitters-and-particles).
class Emitters {
public:
    using Id = std::uint32_t;

    // The game's sizes and speeds change by a factor with every frame drawn, so that a particle
    // looks as the game shows it at 60 frames a second only when it is stepped 60 times a second.
    static constexpr float step_seconds = 1.0F / 60.0F;
    static constexpr float texture_frames_per_second = 16.0F;

    // `frames_of_texture` holds the number of frames of each effect texture by its number, 0 for
    // one that there is not.
    Emitters(std::vector<data::EmitterKind> kinds, std::vector<std::uint16_t> frames_of_texture,
             std::uint32_t seed = 1);

    // Nothing for a kind that the table lacks.
    std::optional<Id> make(std::size_t kind, const formats::Vec3& position, const EmitterSetup& setup = {});
    // Each does nothing for an emitter that is gone.
    void move(Id id, const formats::Vec3& position);
    void aim(Id id, const formats::Vec3& direction);
    // It emits no more, and is gone with the last of its particles.
    void stop(Id id);
    // One step of `step_seconds`. A particle of a kind that bounces or ends on a hit asks
    // `obstacle` what stops it.
    void step(const Obstacle& obstacle);
    // The steps of `seconds` for one emitter alone, which is then the last to be drawn.
    void run(Id id, float seconds, const Obstacle& obstacle);
    void clear();

    const std::vector<Emitter>& alive() const { return alive_; }
    std::size_t particle_count() const;
    // Appends the particles in the order the game draws them: emitter by emitter, the latest
    // particle of each first, or the farthest from `camera` first for a kind drawn by depth.
    // Each is where it flies to in `seconds_ahead`. Without `lighting_at` a lit kind is drawn
    // in full light. An emitter none of whose particles is `in_view` is left out.
    void billboards(std::vector<Billboard>& to, const formats::Vec3& camera, float seconds_ahead = 0.0F,
                    const LightingAt& lighting_at = {}, const InView& in_view = {}) const;

private:
    Emitter* find(Id id);
    std::uint16_t frames_of(std::uint16_t texture) const;
    Particle emitted(Emitter& emitter, const data::EmitterKind& kind, float seconds_ago);
    void ring(std::vector<Billboard>& to, const Emitter& emitter, const data::EmitterKind& kind,
              const Particle& particle, const formats::Vec3& centre) const;
    void fade(const Emitter& emitter, const data::EmitterKind& kind, Particle& particle) const;
    // False once it is past its last phase.
    bool age(Emitter& emitter, const data::EmitterKind& kind, Particle& particle, const Obstacle& obstacle,
             unsigned texture_frames, std::vector<Emitter>& made);

    std::vector<data::EmitterKind> kinds_;
    std::vector<std::uint16_t> frames_of_texture_;
    Random random_;
    Id last_id_ = 0;
    std::uint64_t steps_ = 0;
    std::vector<Emitter> alive_;
};

} // namespace odl::effects
