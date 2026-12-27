#pragma once

#include "engine/data/effect_table.h"
#include "engine/effects/billboard.h"
#include "engine/effects/effect_model.h"
#include "engine/effects/emitters.h"
#include "engine/effects/effect_lives.h"
#include "engine/effects/lightning.h"
#include "engine/effects/random.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::effects {

// A puff of the trail of a missile, in world units.
struct TrailPuff {
    formats::Vec3 position;
    // World units a second.
    float rise = 0;
    // How many times its first size it is at its end.
    float growth = 1.0F;
    float seconds_left = 0;
    std::uint16_t frame = 0;
};

// A sprite of a stream or of a cloud, in world units.
struct StreamPart {
    formats::Vec3 position;
    // A unit vector.
    formats::Vec3 direction;
    // World units a second.
    float speed = 0;
    // How far it has flown; of a cloud, for how long it has been there.
    float flown = 0;
    // How far it flies before it is as large as it gets.
    float grown_at = 0;
    // It has landed, and is gone once it has faded out.
    bool fading = false;
    float seconds_fading = 0;
    // Which of its kind's textures: 0 and 1 are the first, whose frames 1 shows backwards, 2 the
    // second and 3 the third.
    std::uint8_t variant = 0;
    std::uint16_t frame = 0;
};

// A bubble that rises to the surface of the water, in world units.
struct Bubble {
    formats::Vec3 position;
    float half_size = 0;
    // How far under the surface it is.
    float under = 0;
};

// The effects, with what the game draws of each: its model, its sprite and its glow, the trail of a
// missile, the sprites of a stream, the emitters that follow it and those it leaves where it
// ends (docs/systems/effect-drawing.md).
class EffectSystem {
public:
    // `frames_of_texture` as `Emitters` takes it.
    EffectSystem(const data::EffectTable& table, std::vector<std::uint16_t> frames_of_texture,
                 std::uint32_t seed = 1);

    // As `EffectLives` has them.
    std::optional<std::uint32_t> launch(EffectKind kind, const formats::Vec3& from, const formats::Vec3& to,
                                        const Bound& bound = {});
    void end(std::uint32_t id) { lives_.end(id); }
    // The effects move by the time given, in slices no longer than `Emitters::step_seconds`; the
    // emitters take a step for each `Emitters::step_seconds` that has gone by.
    void advance(float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
                 const Surroundings& around = {});
    void clear();

    const std::vector<Effect>& alive() const { return lives_.alive(); }
    unsigned burst_frames() const { return lives_.burst_frames(); }
    const Emitters& emitters() const { return emitters_; }
    Emitters& emitters() { return emitters_; }
    // Appends what there is to draw, in the order to draw it in. A particle is where it will
    // be once the time gone by since the emitters' last step is over. The rest is as
    // `Emitters::billboards` takes it, and `in_view` leaves out nothing but emitters.
    void billboards(std::vector<Billboard>& to, const formats::Vec3& camera, const LightingAt& lighting_at = {},
                    const InView& in_view = {}) const;
    // Appends the bolts of lightning, to draw before the billboards.
    void lightning(std::vector<Lightning>& to) const;
    void models(std::vector<EffectModel>& to, const formats::Vec3& camera) const;

private:
    // What is drawn of one effect.
    struct Shown {
        std::uint32_t id = 0;
        EffectKind kind;
        formats::Vec3 position;
        formats::Vec3 direction;
        formats::Vec3 end;
        float seconds = 0;
        bool stopped = false;
        std::uint16_t sprite_frame = 0;
        float sprite_opacity = 1.0F;
        float model_opacity = 1.0F;
        std::uint16_t glow_frame = 0;
        std::array<std::uint16_t, 12> row_frames{};
        std::array<std::optional<Emitters::Id>, 2> followers;
        // In 1,024ths of a turn.
        float turned = 0;
        float seconds_since_a_puff = 0;
        formats::Vec3 last_position;
        std::vector<TrailPuff> trail;
        std::vector<StreamPart> parts;
        // The start of a bolt of lightning turns from the first tangent to the second, and then
        // to a new one.
        std::array<formats::Vec3, 2> start_tangents{};
        formats::Vec3 end_tangent;
        float seconds_turning = 0;
        // Of the creature it is on: its heading in 1,024ths of a turn, its radius, and the world
        // transform of the socket that the effect is on.
        float heading = 0;
        float radius = 0;
        std::optional<std::array<float, 16>> socket;
        // Whether it is held still, for how long it has or has not been, and what is left of its
        // fading out once it is not.
        bool held = true;
        float seconds_turned = 0;
        float seconds_left = 0;
        std::vector<Bubble> bubbles;
        int bubbles_sent = 0;
    };

    void live(float seconds, const Obstacle& obstacle, const formats::Vec3& camera, const Surroundings& around);
    // Before `follow`, which counts the time gone by.
    void flow(Shown& shown, const Effect& effect, float seconds, const Obstacle& obstacle);
    void follow(Shown& shown, const Effect& effect, float seconds, unsigned texture_frames,
                const Surroundings& around);
    void bubble(Shown& shown, const Effect& effect, float seconds, const Surroundings& around);
    EmitterSetup setup_of(std::size_t follower, const Effect& effect, const std::optional<formats::Vec3>& aimed);
    void stop_followers(const Shown& shown);
    std::uint16_t frames_of(std::uint16_t texture) const;

    std::vector<std::uint16_t> frames_of_texture_;
    EffectLives lives_;
    Emitters emitters_;
    Random random_;
    std::vector<Shown> shown_;
    // Gone by since the emitters' last step.
    float seconds_owed_ = 0;
    double seconds_ = 0;
};

} // namespace odl::effects
