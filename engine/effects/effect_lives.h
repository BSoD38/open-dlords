#pragma once

#include "engine/effects/light.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace odl::effects {

// What an effect stays with once it is launched.
enum class Follows : std::uint8_t {
    Nothing,
    // The socket of its target's body that it was launched on, or the target's feet without one.
    Socket,
    // The same, at the height of the target's feet.
    Feet,
    // Its target, as far from it as it was launched.
    Apart,
    // The creature that launched it, nine tenths of its height up.
    Source,
};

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
    Follows follows = Follows::Nothing;
    // A kind that is held stays until it is ended or the creature it is on is dead or gone, and
    // then for `fading_seconds` more.
    bool held = false;
    // It turns to its target as it flies, until it has turned too far from it, and stays where
    // something stops it: for what is left of its time and for no less than
    // `seconds_once_stopped`, which it also stays for when its time runs out in flight.
    bool homing = false;
    float seconds_once_stopped = 0;
    // What stops it does not end its flight, and it sinks to this far under where the ground
    // would hold an object.
    std::optional<float> creeps_under{};

    bool operator==(const Life&) const = default;
};

inline constexpr float seconds_per_burst_frame = 0.062F;

// Nothing for a kind that the code here does not run. `burst_frames` is the number of frames
// of the texture of the burst that is lit, and `other_burst_frames` of the other burst's.
std::optional<Life> life_of(EffectKind kind, unsigned burst_frames, unsigned other_burst_frames = 0);

// A creature as an effect on it or after it needs it, in world units.
struct Body {
    // Of its feet.
    formats::Vec3 position;
    // In 1,024ths of a turn.
    float heading = 0;
    float height = 0;
    // Of its kind.
    float radius = 0;
    bool alive = true;
};

// What the effects ask of the place they are in. Any of it may be missing.
struct Surroundings {
    // By the number of a creature. Nothing for one that there is not.
    std::function<std::optional<Body>(std::uint32_t creature)> body_of;
    // The world transform of a socket of a creature's body, as `model::world_transform` gives one
    // for an object. Nothing for a body without the bone of the socket.
    std::function<std::optional<std::array<float, 16>>(std::uint32_t creature, std::uint8_t socket)> socket_of;
    // The height of the surface of the water that a place is under. Nothing for a place out of it.
    std::function<std::optional<float>(const formats::Vec3& place)> water_over;
    // The height at which the ground holds an object set down at a place.
    std::function<std::optional<float>(const formats::Vec3& place)> ground_at;
};

// The height of the surface over a place that is under water, by a test of whether a place is.
// The game looks no higher than 16,384 units over the place (1.5C `0051eaa0`). Nothing for a
// place out of the water.
std::optional<float> surface_over(const formats::Vec3& place,
                                  const std::function<bool(const formats::Vec3& place)>& under_water);

// The creatures that an effect is launched from and at, by their numbers, and the socket of the
// target's body that it is on.
struct Bound {
    std::optional<std::uint32_t> source{};
    std::optional<std::uint32_t> target{};
    std::optional<std::uint8_t> socket{};

    bool operator==(const Bound&) const = default;
};

// The socket of a helm, which the game puts an effect 256 units over.
inline constexpr std::uint8_t helm_socket = 10;

// The position that a world transform puts its object at.
formats::Vec3 position_of(const std::array<float, 16>& transform);
// Where the game has an effect on a socket of a creature's body (1.5C `0051f1b0`).
formats::Vec3 place_on(const Body& body, std::uint32_t creature, std::optional<std::uint8_t> socket,
                       const Surroundings& around);

// In world units.
struct Effect {
    EffectKind kind;
    formats::Vec3 position;
    // A unit vector, for a kind that flies, and for one that stays apart from its target: the
    // way it was launched.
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
    Bound bound{};
    // A kind that is held fades out.
    bool ending = false;
    // A kind that turns to its target flies straight: the target was too far round, or the world
    // stopped the kind that creeps.
    bool astray = false;
    // Of the creature it follows, in 1,024ths of a turn.
    float heading = 0;
    // From the creature it follows, for a kind that stays as far from it as it was launched.
    std::optional<formats::Vec3> apart{};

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
    std::optional<std::uint32_t> launch(EffectKind kind, const formats::Vec3& from, const formats::Vec3& to,
                                        const Bound& bound = {});
    // For a kind that stays until it is ended. It leaves nothing, and one that is held fades out.
    void end(std::uint32_t id);
    // What a missile or an orb leaves where it ends is put 256 units nearer to `camera`, the
    // camera position, as the game puts it.
    void advance(float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
                 const Surroundings& around = {});
    void clear();

    const std::vector<Effect>& alive() const { return alive_; }
    // Of the last `advance`. An effect that ends without one was dropped.
    const std::vector<Ending>& endings() const { return endings_; }
    unsigned burst_frames() const { return burst_frames_; }
    Life life_of(EffectKind kind) const;

private:
    void live(Effect effect, float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
              const Surroundings& around, std::vector<Effect>& still_alive);
    // False once its time is over.
    bool home(Effect& effect, const Life& life, float seconds, const Obstacle& obstacle,
              const Surroundings& around) const;

    unsigned burst_frames_ = 0;
    unsigned other_burst_frames_ = 0;
    std::uint32_t last_id_ = 0;
    std::vector<Effect> alive_;
    std::vector<Ending> endings_;
};

// The point moved that far along the line to the camera, and past the camera when it is nearer.
formats::Vec3 moved_towards(const formats::Vec3& camera, const formats::Vec3& point, float distance);

} // namespace odl::effects
