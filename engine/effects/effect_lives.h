#pragma once

#include "engine/effects/light.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace odl::effects {

// What an effect stays attached to after it is launched.
enum class Follows : std::uint8_t {
    Nothing,
    // The socket on the target's body that the effect was launched on, or the target's feet if it has none.
    Socket,
    // The same, at the height of the target's feet.
    Feet,
    // The target, at the offset from it that the effect was launched at.
    Apart,
    // The source creature, at nine tenths of its height.
    Source,
};

struct Life {
    // World units a second along the launch direction; 0 for a kind that does not move.
    float speed = 0;
    // Empty: the effect flies until something stops it, or stays until it is ended.
    std::optional<float> seconds{};
    // The light fades to nothing over this many seconds before the end.
    float fading_seconds = 0;
    // The effect it leaves where it ends.
    std::optional<EffectKind> then{};
    // The effect that a flying kind leaves is put 256 units nearer to the camera than where the kind
    // stopped. With this set, it is put exactly where the kind stopped.
    bool leaves_in_place = false;
    // A kind that does not move is put at its target, or with this set where it was launched from.
    bool at_its_source = false;
    // A beam runs from the launch point to the target. If `beam_reach` is not 0, it runs that far towards
    // the target instead. In both cases it ends early where something stops it.
    bool beam = false;
    float beam_reach = 0;
    // A stream stays aimed at its target until it is ended. The effect system ends it once the last of its
    // sprites is gone.
    bool stream = false;
    Follows follows = Follows::Nothing;
    // A held kind stays until it is ended, or until the creature it is on is dead or gone, and then for
    // `fading_seconds` more.
    bool held = false;
    // A homing kind turns towards its target as it flies, until the angle gets too large; then it flies
    // straight. Once something stops it, it stays there for the rest of its time, but at least
    // `seconds_once_stopped`. It also stays that long if its time runs out in flight.
    bool homing = false;
    float seconds_once_stopped = 0;
    // Set for a kind that obstacles do not stop. It sinks towards the height this many units below the
    // ground height that `ground_at` returns.
    std::optional<float> creeps_under{};

    bool operator==(const Life&) const = default;
};

inline constexpr float seconds_per_burst_frame = 0.062F;

// Empty for a kind that is not implemented. `burst_frames` is the frame count of the texture of the lit
// burst, and `other_burst_frames` that of the other burst.
std::optional<Life> life_of(EffectKind kind, unsigned burst_frames, unsigned other_burst_frames = 0);

// What effects need to know about a creature that they are on or follow. World units.
struct Body {
    // The position of its feet.
    formats::Vec3 position;
    // In 1,024ths of a turn.
    float heading = 0;
    float height = 0;
    // The radius for its kind of creature.
    float radius = 0;
    bool alive = true;
};

// Callbacks through which effects query the world. Each may be empty.
struct Surroundings {
    // Takes a creature number. Returns nothing if there is no such creature.
    std::function<std::optional<Body>(std::uint32_t creature)> body_of;
    // The world transform of a socket on a creature's body, as `model::world_transform` gives one for an
    // object. Returns nothing if the body has no bone for the socket.
    std::function<std::optional<std::array<float, 16>>(std::uint32_t creature, std::uint8_t socket)> socket_of;
    // The height of the water surface above a point. Returns nothing if the point is not under water.
    std::function<std::optional<float>(const formats::Vec3& place)> water_over;
    // The height at which the ground holds an object placed at a point.
    std::function<std::optional<float>(const formats::Vec3& place)> ground_at;
};

// Finds the height of the water surface above `place`, using a test of whether a point is under water. The
// game searches at most 16,384 units up (1.5C `0051eaa0`). Returns nothing if `place` is not under water.
std::optional<float> surface_over(const formats::Vec3& place,
                                  const std::function<bool(const formats::Vec3& place)>& under_water);

// The creature numbers of an effect's source and target, and the socket on the target's body that the
// effect is on.
struct Bound {
    std::optional<std::uint32_t> source{};
    std::optional<std::uint32_t> target{};
    std::optional<std::uint8_t> socket{};

    bool operator==(const Bound&) const = default;
};

// The helm socket. The game puts an effect on it 256 units higher.
inline constexpr std::uint8_t helm_socket = 10;

// The position in a world transform.
formats::Vec3 position_of(const std::array<float, 16>& transform);
// The position of an effect on a socket of a creature's body (1.5C `0051f1b0`).
formats::Vec3 place_on(const Body& body, std::uint32_t creature, std::optional<std::uint8_t> socket,
                       const Surroundings& around);

// In world units.
struct Effect {
    EffectKind kind;
    formats::Vec3 position;
    // The launch direction, a unit vector. Set for kinds that fly, beams, and kinds that keep an offset
    // from their target.
    formats::Vec3 direction;
    // Time left, for a kind with a set lifetime.
    float seconds_left = 0;
    float seconds_flown = 0;
    // Set once an orb or a homing effect has stopped moving. It stays there, lit, for a moment.
    bool stopped = false;
    // Unique within one `EffectLives`, from 1.
    std::uint32_t id = 0;
    // Where a beam ends; for any other kind, the target position.
    formats::Vec3 end{};
    Bound bound{};
    // A held effect is fading out.
    bool ending = false;
    // A homing effect now flies straight: the angle to the target got too large, or the world stopped a
    // creeping effect.
    bool astray = false;
    // The heading of the followed creature, in 1,024ths of a turn.
    float heading = 0;
    // The offset from the followed creature, for a kind that keeps the offset it was launched at.
    std::optional<formats::Vec3> apart{};

    // From 0 to 1.
    float brightness(unsigned burst_frames) const;

    bool operator==(const Effect&) const = default;
};

// Returns where something stops movement from one point to another, or nothing.
using Obstacle = std::function<std::optional<formats::Vec3>(const formats::Vec3& from, const formats::Vec3& to)>;

// An effect that was stopped or ran out of time, and where. For a missile or an orb that leaves another
// effect, `at` is usually 256 units nearer to the camera, where the game puts that effect.
struct Ending {
    EffectKind kind;
    std::uint32_t id = 0;
    formats::Vec3 at;

    bool operator==(const Ending&) const = default;
};

class EffectLives {
public:
    // No code was found in the game that ends a missile that hits nothing. Here such a missile is dropped
    // after flying this long.
    static constexpr float max_seconds_flown = 30.0F;

    explicit EffectLives(unsigned burst_frames, unsigned other_burst_frames = 0)
        : burst_frames_(burst_frames), other_burst_frames_(other_burst_frames) {}

    // A kind that flies starts at `from` and flies towards `to`. Any other kind is put at `to`, or at `from` if its
    // life is `at_its_source`.
    // Returns the effect's id, or nothing for a kind that is not implemented and for a flight or a
    // beam of zero length.
    std::optional<std::uint32_t> launch(EffectKind kind, const formats::Vec3& from, const formats::Vec3& to,
                                        const Bound& bound = {});
    // Ends a kind that stays until it is ended. It leaves no effect behind, and a held kind fades out
    // first.
    void end(std::uint32_t id);
    // `camera` is the camera position. As in the game, the effect that a missile or an orb leaves is put
    // 256 units nearer to it.
    void advance(float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
                 const Surroundings& around = {});
    void clear();

    const std::vector<Effect>& alive() const { return alive_; }
    // The effects that ended in the last `advance`. An effect that disappears without an entry here was
    // dropped.
    const std::vector<Ending>& endings() const { return endings_; }
    unsigned burst_frames() const { return burst_frames_; }
    Life life_of(EffectKind kind) const;

private:
    void live(Effect effect, float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
              const Surroundings& around, std::vector<Effect>& still_alive);
    // Updates a homing effect. Returns false once its time is over.
    bool home(Effect& effect, const Life& life, float seconds, const Obstacle& obstacle,
              const Surroundings& around) const;

    unsigned burst_frames_ = 0;
    unsigned other_burst_frames_ = 0;
    std::uint32_t last_id_ = 0;
    std::vector<Effect> alive_;
    std::vector<Ending> endings_;
};

// `point` moved `distance` towards the camera. It ends up past the camera if it was nearer than `distance`.
formats::Vec3 moved_towards(const formats::Vec3& camera, const formats::Vec3& point, float distance);

} // namespace odl::effects
