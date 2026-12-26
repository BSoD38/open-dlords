#pragma once

#include "engine/effects/light.h"
#include "engine/formats/vec3.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace odl::effects {

struct Life {
    // World units a second along the direction it was launched in; 0 for a kind that stays
    // where it is.
    float speed = 0;
    // A kind without it flies until something stops it, or stays until it is ended.
    std::optional<float> seconds{};
    // Over this long before its end its light fades to nothing.
    float fading_seconds = 0;
    // What it leaves where it ends.
    std::optional<EffectKind> then{};
    // What a kind that flies leaves is put 256 units nearer to the camera, or with this where
    // the kind stopped.
    bool leaves_in_place = false;
    // A kind that stays is put at its target, or with this where it was launched from.
    bool at_its_source = false;
    // A beam runs from where it was launched to its target, or this far towards it when this
    // is not 0, and no farther than where something stops it.
    bool beam = false;
    float beam_reach = 0;
    // A stream stays aimed at its target until it is ended, which the effect system does once
    // the last of what it shows is gone.
    bool stream = false;

    bool operator==(const Life&) const = default;
};

inline constexpr float seconds_per_burst_frame = 0.062F;

// Nothing for a kind that the code here does not run. `burst_frames` is the number of frames
// of the texture of the burst that is lit, and `other_burst_frames` of the other burst's.
std::optional<Life> life_of(EffectKind kind, unsigned burst_frames, unsigned other_burst_frames = 0);

// In world units.
struct Effect {
    EffectKind kind;
    formats::Vec3 position;
    // A unit vector, for a kind that flies.
    formats::Vec3 direction;
    // What is left of a set life.
    float seconds_left = 0;
    float seconds_flown = 0;
    // An orb that something has stopped stays lit there for a moment.
    bool stopped = false;
    // Its own among the effects of a `EffectLives`, from 1.
    std::uint32_t id = 0;
    // Where a beam reaches, and the target of any other kind.
    formats::Vec3 end{};

    // From 0 to 1.
    float brightness(unsigned burst_frames) const;

    bool operator==(const Effect&) const = default;
};

// Where something stops what flies from one point to another, if anything does.
using Obstacle = std::function<std::optional<formats::Vec3>(const formats::Vec3& from, const formats::Vec3& to)>;

// An effect that something stopped or whose time ran out, and where: for a missile or an orb
// the place 256 units nearer to the camera, where the game puts what it leaves.
struct Ending {
    EffectKind kind;
    std::uint32_t id = 0;
    formats::Vec3 at;

    bool operator==(const Ending&) const = default;
};

class EffectLives {
public:
    // The game was not found to end a missile that nothing stops. One is dropped here once it
    // has flown this long.
    static constexpr float max_seconds_flown = 30.0F;

    explicit EffectLives(unsigned burst_frames, unsigned other_burst_frames = 0)
        : burst_frames_(burst_frames), other_burst_frames_(other_burst_frames) {}

    // A kind that flies starts at `from` and flies towards `to`; one that stays is put at `to`.
    // Gives the effect's id, or nothing for a kind that the code here does not run and for a
    // flight or a beam of no length.
    std::optional<std::uint32_t> launch(EffectKind kind, const formats::Vec3& from, const formats::Vec3& to);
    // For a kind that stays until it is ended. It leaves nothing.
    void end(std::uint32_t id);
    // What a missile or an orb leaves where it ends is put 256 units nearer to `camera`, the
    // camera position, as the game puts it.
    void advance(float seconds, const Obstacle& obstacle, const formats::Vec3& camera);
    void clear();

    const std::vector<Effect>& alive() const { return alive_; }
    // Of the last `advance`. An effect that ends without one was dropped.
    const std::vector<Ending>& endings() const { return endings_; }
    unsigned burst_frames() const { return burst_frames_; }
    Life life_of(EffectKind kind) const;

private:
    void live(Effect effect, float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
              std::vector<Effect>& still_alive);

    unsigned burst_frames_ = 0;
    unsigned other_burst_frames_ = 0;
    std::uint32_t last_id_ = 0;
    std::vector<Effect> alive_;
    std::vector<Ending> endings_;
};

// The point moved that far along the line to the camera, and past the camera when it is nearer.
formats::Vec3 moved_towards(const formats::Vec3& camera, const formats::Vec3& point, float distance);

} // namespace odl::effects
