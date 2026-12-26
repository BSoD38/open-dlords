#pragma once

#include "engine/data/effect_table.h"
#include "engine/effects/billboard.h"
#include "engine/effects/emitters.h"
#include "engine/effects/effect_lives.h"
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

// The effects, with what the game draws of each: its sprite and its glow, the trail of a
// missile, the emitters that follow it and those it leaves where it ends
// (docs/systems/effect-drawing.md).
class EffectSystem {
public:
    // `frames_of_texture` as `Emitters` takes it.
    EffectSystem(const data::EffectTable& table, std::vector<std::uint16_t> frames_of_texture,
                 std::uint32_t seed = 1);

    // As `EffectLives` has them.
    std::optional<std::uint32_t> launch(EffectKind kind, const formats::Vec3& from, const formats::Vec3& to);
    void end(std::uint32_t id) { lives_.end(id); }
    // The effects move by the time given, in slices no longer than `Emitters::step_seconds`; the
    // emitters take a step for each `Emitters::step_seconds` that has gone by.
    void advance(float seconds, const Obstacle& obstacle, const formats::Vec3& camera);
    void clear();

    const std::vector<Effect>& alive() const { return lives_.alive(); }
    unsigned burst_frames() const { return lives_.burst_frames(); }
    const Emitters& emitters() const { return emitters_; }
    Emitters& emitters() { return emitters_; }
    // Appends what there is to draw, in the order to draw it in. A particle is where it will
    // be once the time gone by since the emitters' last step is over. `camera` and `lighting_at`
    // as `Emitters::billboards` takes them.
    void billboards(std::vector<Billboard>& to, const formats::Vec3& camera, const LightingAt& lighting_at = {}) const;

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
        std::uint16_t glow_frame = 0;
        std::array<std::uint16_t, 12> row_frames{};
        std::array<std::optional<Emitters::Id>, 2> followers;
        // In 1,024ths of a turn.
        float turned = 0;
        float seconds_since_a_puff = 0;
        formats::Vec3 last_position;
        std::vector<TrailPuff> trail;
    };

    void live(float seconds, const Obstacle& obstacle, const formats::Vec3& camera);
    void follow(Shown& shown, const Effect& effect, float seconds, unsigned texture_frames);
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
