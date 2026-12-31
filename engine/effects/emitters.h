#pragma once

#include "engine/data/effect_table.h"
#include "engine/effects/billboard.h"
#include "engine/effects/active_effects.h"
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

// The flag bits of an emitter kind (docs/formats/effect-table.md#flags).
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
    // 0 fading in, 1 staying, 2 fading out.
    std::uint8_t phase = 0;
    // Time left in the current phase.
    float seconds_left = 0;
    float speed = 0;
    // Half the width and the height of its billboard.
    float size = 0;
    formats::Vec3 position;
    formats::Vec3 direction;
    // Time since it left the emitter or last bounced.
    float age = 0;
    // Out of 255.
    std::uint8_t alpha = 0;
    // Index into the emitter's textures.
    std::uint8_t texture = 0;
    std::uint16_t frame = 0;
    // Only for a particle that circles its emitter: its distance from the emitter, its angle (1,024 to a
    // turn) and its height. On a ring the height is in world units. On a sphere it is a fraction from -1
    // (bottom) to 1 (top).
    float radius = 0;
    float angle = 0;
    float height = 0;
    // Only for a particle drawn as a ring of sprites: how fast and which way the ring turns.
    float spin = 0;
};

struct Emitter {
    std::uint32_t id = 0;
    std::uint16_t kind = 0;
    formats::Vec3 position;
    // A unit vector. For a kind whose particles circle, `direction.x` is added to the radius of their
    // orbit.
    formats::Vec3 direction;
    // It emits while this is above 0.
    float seconds_left = 0;
    // It emits until it is stopped, and its particles do not spawn the kind's next emitter when they end.
    bool lasting = false;
    float seconds_since_a_particle = 0;
    // The fields below are the kind's values, multiplied by the emitter's scale.
    float gravity = 0;
    std::int32_t jitter = 0;
    std::int32_t speed = 0;
    std::int32_t speed_range = 0;
    std::int32_t size = 0;
    std::int32_t size_range = 0;
    // Effect texture numbers.
    std::vector<std::uint16_t> textures;
    // Newest last.
    std::vector<Particle> particles;
};

// How an emitter differs from its kind.
struct EmitterSetup {
    // Replaces the kind's direction, only for a kind drawn as rings. The game passes a direction to every
    // emitter, and every other kind uses its own.
    std::optional<formats::Vec3> direction;
    // Each entry that is set replaces the kind's texture at the same index.
    std::array<std::optional<std::uint16_t>, data::EmitterKind::max_textures> textures{};
    float scale = 1.0F;
    // As for the emitter of a prop: see `Emitter::lasting`.
    bool lasting = false;
    // These replace the kind's values, before the scale is applied.
    std::optional<std::int32_t> speed{};
    std::optional<float> seconds{};
};

// Light on the particles of an emitter whose kind is lit
// (docs/systems/effect-drawing.md#emitters-and-particles).
struct ParticleLighting {
    // The colour of a particle that no light reaches, out of 255. Over terrain, the colour of the daylight.
    std::array<float, 3> min_colour{64.0F, 64.0F, 64.0F};
    // The lights that reach the emitter. In each colour channel, a particle takes the highest value that
    // any of them gives it.
    std::vector<level::PointLight> lights;
};

// Returns the lighting for an emitter at a position in world units.
using LightingAt = std::function<ParticleLighting(const formats::Vec3&)>;

// Whether any part of a box may be in view. The box is given by its corners in world units.
using InView = std::function<bool(const formats::Vec3& low, const formats::Vec3& high)>;

// The particle emitters of the game and their particles
// (docs/systems/effect-drawing.md#emitters-and-particles).
class Emitters {
public:
    using Id = std::uint32_t;

    // The game changes particle sizes and speeds by a factor every frame. So a particle looks as it does in
    // the game at 60 frames a second only when it is stepped 60 times a second.
    static constexpr float step_seconds = 1.0F / 60.0F;
    static constexpr float texture_frames_per_second = 16.0F;

    // `frames_of_texture` holds the frame count of each effect texture, indexed by texture number; 0 for a
    // missing texture.
    Emitters(std::vector<data::EmitterKind> kinds, std::vector<std::uint16_t> frames_of_texture,
             std::uint32_t seed = 1);

    // Returns nothing for a kind that is not in the table.
    std::optional<Id> make(std::size_t kind, const formats::Vec3& position, const EmitterSetup& setup = {});
    // `move`, `aim` and `stop` do nothing for an emitter that is gone.
    void move(Id id, const formats::Vec3& position);
    void aim(Id id, const formats::Vec3& direction);
    // Stops emitting. The emitter is removed once its last particle is gone.
    void stop(Id id);
    // One step of `step_seconds`. Particles of a kind that bounces or ends on a hit test `obstacle`.
    void step(const Obstacle& obstacle);
    // Steps one emitter alone for `seconds`, and moves it to the end of the draw order.
    void run(Id id, float seconds, const Obstacle& obstacle);
    void clear();

    const std::vector<Emitter>& alive() const { return alive_; }
    std::size_t particle_count() const;
    // Appends the particles in the order the game draws them: emitter by emitter, the newest particle of
    // each first, or the farthest from `camera` first for a kind drawn by depth. Each is extrapolated by
    // `seconds_ahead`. Without `lighting_at`, a lit kind is drawn fully lit. An emitter with no particle
    // `in_view` is skipped.
    void billboards(std::vector<Billboard>& to, const formats::Vec3& camera, float seconds_ahead = 0.0F,
                    const LightingAt& lighting_at = {}, const InView& in_view = {}) const;

private:
    Emitter* find(Id id);
    std::uint16_t frames_of(std::uint16_t texture) const;
    Particle emitted(Emitter& emitter, const data::EmitterKind& kind, float seconds_ago);
    void ring(std::vector<Billboard>& to, const Emitter& emitter, const data::EmitterKind& kind,
              const Particle& particle, const formats::Vec3& centre) const;
    void fade(const Emitter& emitter, const data::EmitterKind& kind, Particle& particle) const;
    // Returns false once the particle is past its last phase.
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
