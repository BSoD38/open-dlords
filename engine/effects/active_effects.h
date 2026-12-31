#pragma once

#include "engine/effects/light.h"
#include "engine/effects/random.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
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

struct EffectBehaviour {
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
    // A beam runs from the hand of its source to its target, wherever these now are. If `beam_reach` is not 0, it
    // runs that far from the launch point instead. In both cases it ends early where something stops it.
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

    bool operator==(const EffectBehaviour&) const = default;
};

inline constexpr float seconds_per_burst_frame = 0.062F;

// Empty for a kind that is not implemented. `burst_frames` is the frame count of the texture of the lit
// burst, and `other_burst_frames` that of the other burst.
std::optional<EffectBehaviour> behaviour_of(EffectKind kind, unsigned burst_frames, unsigned other_burst_frames = 0);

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

// A creature that something flying has met, and where that thing then is.
struct Met {
    std::uint32_t creature = 0;
    formats::Vec3 at;
};

// What a creature does with its guard to something that flies at it.
enum class Guard : std::uint8_t { None, Stops, SendsBack };

struct Flight;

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
    // The first creature, other than `but` and those that nothing flies at, that a ball of this radius touches on
    // its path from `from` to `to`.
    std::function<std::optional<Met>(const formats::Vec3& from, const formats::Vec3& to, float radius,
                                     std::optional<std::uint32_t> but)>
        creature_on;
    // The numbers and the bodies of the creatures that are alive.
    std::function<std::vector<std::pair<std::uint32_t, Body>>()> creatures;
    // `from` is where the thing that flies at the creature comes from. The creature has to face it within `arc`
    // 1,024ths of a turn to either side.
    std::function<Guard(std::uint32_t creature, const formats::Vec3& from, float arc)> guard_of;
    // The number of the creature that a creature fights now.
    std::function<std::optional<std::uint32_t>(std::uint32_t creature)> foe_of;
    // The flight with this number (`Bound::flight`). Null once it is gone.
    std::function<const Flight*(std::uint32_t flight)> flight_of;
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
    // The socket on the source's body, its hand, that a beam or a stream starts from.
    std::optional<std::uint8_t> source_socket{};
    // Set for a drawn effect whose flight the simulation decides: it goes where that flight goes and ends where it
    // ends.
    std::optional<std::uint32_t> flight{};

    bool operator==(const Bound&) const = default;
};

// Nothing for an effect without a flight, or whose flight is gone.
const Flight* flight_of(const Bound& bound, const Surroundings& around);

// The creature that a beam or a stream is aimed at: the present foe of its source, or its target while the source
// has none. Nothing if that creature is not there.
std::optional<std::uint32_t> target_of(const Bound& bound, const Surroundings& around);
// The direction in which something that flew along `direction` goes when a guard at `from` sends it back at the
// creature `to`: a little beside that one, or back the way it came if that one is not there (1.5C `0051e240`).
formats::Vec3 return_direction(const formats::Vec3& from, const formats::Vec3& direction,
                               std::optional<std::uint32_t> to, Random& random, const Surroundings& around);

// Lightning starts this high over where it is launched.
inline constexpr float over_the_start_of_lightning = 32.0F;
bool is_lightning(EffectKind kind);

// The helm socket. The game puts an effect on it 256 units higher.
inline constexpr std::uint8_t helm_socket = 10;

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
    // Unique within one `ActiveEffects`, from 1.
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
    // The creature that a beam ends at.
    std::optional<std::uint32_t> met{};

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
    // The creature that stopped it.
    std::optional<std::uint32_t> met{};

    bool operator==(const Ending&) const = default;
};

class ActiveEffects {
public:
    // No code was found in the game that ends a missile that hits nothing. Here such a missile is dropped
    // after flying this long.
    static constexpr float max_seconds_flown = 30.0F;

    explicit ActiveEffects(unsigned burst_frames, unsigned other_burst_frames = 0)
        : burst_frames_(burst_frames), other_burst_frames_(other_burst_frames) {}
    // The effects of a simulation, which are not drawn: each ends exactly where it stopped, and leaves nothing.
    static ActiveEffects undrawn(bool steam_version) {
        ActiveEffects effects(1, 1);
        effects.drawn_ = false;
        effects.steam_version_ = steam_version;
        return effects;
    }

    // A kind that flies starts at `from` and flies towards `to`. Any other kind is put at `to`, or at `from` if its
    // behaviour is `at_its_source`.
    // Returns the effect's id, or nothing for a kind that is not implemented and for a flight or a
    // beam of zero length.
    std::optional<std::uint32_t> launch(EffectKind kind, const formats::Vec3& from, const formats::Vec3& to,
                                        const Bound& bound = {});
    // Ends a kind that stays until it is ended. It leaves no effect behind, and a held kind fades out
    // first.
    void end(std::uint32_t id);
    // `camera` is the camera position. As in the game, the effect that a missile or an orb leaves is put
    // 256 units nearer to it.
    // An effect with a `Bound::flight` goes this share of the way to where its flight is, and gets there with 1.
    void advance(float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
                 const Surroundings& around = {}, float share_of_the_flight = 1.0F);
    void clear();

    const std::vector<Effect>& alive() const { return alive_; }
    // The effects that ended in the last `advance`. An effect that disappears without an entry here was
    // dropped.
    const std::vector<Ending>& endings() const { return endings_; }
    unsigned burst_frames() const { return burst_frames_; }
    EffectBehaviour behaviour_of(EffectKind kind) const;

private:
    struct Step {
        formats::Vec3 at;
        bool stopped = false;
        std::optional<std::uint32_t> met{};
    };

    void advance_effect(Effect effect, float seconds, const Obstacle& obstacle, const formats::Vec3& camera,
                        const Surroundings& around, std::vector<Effect>& still_alive);
    // Moves a drawn effect along its flight.
    void follow_flight(Effect effect, const EffectBehaviour& behaviour, const formats::Vec3& camera,
                       const Surroundings& around, float share, std::vector<Effect>& still_alive);
    // Where the end of a flying kind is put: that of one that leaves another effect goes nearer to the camera.
    formats::Vec3 end_position(const EffectBehaviour& behaviour, const formats::Vec3& camera,
                               const formats::Vec3& at) const;
    // Records the end of an effect. `then_at` is where the effect that it leaves is put.
    void finish(const Effect& effect, const EffectBehaviour& behaviour, const formats::Vec3& ended_at,
                const formats::Vec3& then_at, float seconds_after, const Obstacle& obstacle,
                const formats::Vec3& camera, const Surroundings& around, std::vector<Effect>& still_alive);
    // Flies an effect towards `to`, as far as the world, a creature or a guard lets it.
    Step fly(Effect& effect, const formats::Vec3& to, const Obstacle& obstacle, const Surroundings& around);
    // Updates a homing effect. Returns false once its time is over.
    bool advance_homing(Effect& effect, const EffectBehaviour& behaviour, float seconds, const Obstacle& obstacle,
                        const Surroundings& around);

    unsigned burst_frames_ = 0;
    unsigned other_burst_frames_ = 0;
    bool drawn_ = true;
    bool steam_version_ = false;
    std::uint32_t last_id_ = 0;
    Random random_;
    std::vector<Effect> alive_;
    std::vector<Ending> endings_;
};

// `point` moved `distance` towards the camera. It ends up past the camera if it was nearer than `distance`.
formats::Vec3 moved_towards(const formats::Vec3& camera, const formats::Vec3& point, float distance);

} // namespace odl::effects
