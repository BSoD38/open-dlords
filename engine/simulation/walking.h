#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/vec3.h"
#include "engine/simulation/obstacles.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace odl::simulation {

// A full turn in the game's units of angle, which a creature's heading is in.
inline constexpr float heading_units_per_turn = 1024.0F;

float heading_towards(const formats::Vec3& from, const formats::Vec3& to);
// The unit vector along a heading.
formats::Vec3 direction_of(float heading);

// From 0 to `count` - 1.
std::size_t random_below(std::minstd_rand& random, std::size_t count);

// Which waypoints a creature uses.
enum class Medium : std::uint8_t { Land, Water, Both };

enum class Liquid : std::uint8_t { None, Water, Lava };

// The height of the overworld's ground under a creature that moves to `feet`, in world units.
using GroundUnder = std::function<float(const formats::Vec3& feet, const Obstacles& obstacles)>;
// Whether a place of the overworld is under water.
using UnderWater = std::function<bool(const formats::Vec3& place)>;

// How a creature proceeds: straight to its destination, first to a `detour` around an obstacle, or not at all
// (`barred`).
struct PathResult {
    std::optional<formats::Vec3> detour;
    bool barred = false;
};

// Pathfinding for the creatures of a level, in world units, using its waypoints and floors. The level must outlive
// it. On the overworld, creatures go straight to their destination. The obstacles must outlive it too: creatures go
// around them, and step onto the props among them. Pathfinding runs on other threads, which may call the two
// functions at any time.
class Paths {
public:
    Paths(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation,
          const Obstacles& obstacles = no_obstacles);
    explicit Paths(GroundUnder ground, UnderWater under_water = {}, const Obstacles& obstacles = no_obstacles)
        : ground_(std::move(ground)), under_water_(std::move(under_water)), obstacles_(&obstacles) {}

    const Obstacles& obstacles() const { return *obstacles_; }
    // Null on the overworld.
    const formats::LevelBsp* level() const { return bsp_; }
    // The height of the overworld's ground under `feet`.
    float ground(const formats::Vec3& feet) const { return ground_(feet, *obstacles_); }
    Liquid liquid_at(const formats::Vec3& place) const;
    // Creatures use the waypoint at a door only while the door is open. This sets all doors at once.
    void open_doors(bool open);
    void shut_door_at(std::uint16_t id, bool shut);
    // The waypoints whose state differs from that with all doors shut.
    std::vector<data::LevelState::Waypoint> changed_waypoints() const;

    std::optional<std::size_t> with_id(std::uint16_t id) const;
    const formats::Vec3& position(std::size_t waypoint) const { return waypoints_[waypoint].position; }
    // Whether a creature must reach this waypoint before it may leave its route (1.5C `004d6b80`).
    bool is_route_stop(std::size_t waypoint) const {
        return waypoint < waypoints_.size() && waypoints_[waypoint].is_route_stop;
    }

    // The waypoint that a creature starts from (1.5C `004d6a00`): of the three nearest, the first with a clear line
    // to it, or else the nearest. Nothing when the level has no waypoint for `medium`.
    std::optional<std::size_t> nearest(const formats::Vec3& eyes, Medium medium) const;
    // The next destination of an idle creature (1.5C `004d5c10`). It follows random links, never to the same waypoint
    // twice, until it is far enough or cannot go on.
    std::optional<std::size_t> wander_destination(std::size_t from, Medium medium, std::minstd_rand& random) const;
    // A waypoint to spawn the creatures of an encounter at (1.5C `004d58a0`). Going out from `from`, nearest first, it
    // keeps the good waypoints that a good one links to, and draws one of the first ten. Nothing when there is none.
    std::optional<std::size_t> find_encounter_waypoint(std::size_t from,
                                                       const std::function<bool(const formats::Vec3&)>& is_good,
                                                       std::minstd_rand& random) const;
    // The waypoints of the shortest route, last first and without `from`. Nothing when there is no route.
    std::optional<std::vector<std::size_t>> route(std::size_t from, std::size_t to, Medium medium) const;

    // Whether one creature sees another (1.5C `0044e3a0`). In a level, nothing solid may be between their middles, or
    // between points at `top` of their heights. On the overworld, the ground must not be between their middles.
    static constexpr float eye_height_share = 0.85F;
    bool sees(const formats::Vec3& feet, float height, const formats::Vec3& other_feet, float other_height,
              float top = eye_height_share) const;
    // The first point where the line from `from` to `to` meets a solid of the level, the ground of the overworld or a
    // prop. Nothing when the line is clear.
    std::optional<formats::Vec3> meets(const formats::Vec3& from, const formats::Vec3& to) const;
    // The same without the props.
    std::optional<formats::Vec3> find_level_hit(const formats::Vec3& from, const formats::Vec3& to) const;
    // Whether the straight line from `feet` to `place` has a floor and no wall. A creature that `floats`, in the air or
    // in water, needs no floor.
    bool walkable(const formats::Vec3& feet, const formats::Vec3& place, bool floats = false) const;
    // The height of the feet at a waypoint. A waypoint is at eye height above the feet.
    float standing_height(const formats::Vec3& waypoint) const;
    // Where a creature that moves to `feet` stands. Nothing when it is in a wall or has no floor in reach.
    std::optional<formats::Vec3> footing(const formats::Vec3& feet) const { return footing(feet, *obstacles_); }
    // The same, with a copy of the obstacles.
    std::optional<formats::Vec3> footing(const formats::Vec3& feet, const Obstacles& obstacles) const;
    // Where a creature of this height that floats from `from` to `to` gets, with a copy of the obstacles. It gets over
    // what is no higher than `max_step_height`. Nothing when a wall is in the way.
    std::optional<formats::Vec3> floated(const formats::Vec3& from, const formats::Vec3& to, float height,
                                         float max_step_height, const Obstacles& obstacles) const;
    // Whether water of `depth` over the feet of a creature suits it. On the overworld, land creatures go no deeper
    // into water than that. Swimmers stay at least that deep, in a level too.
    bool allows(const formats::Vec3& feet, float depth, Medium medium) const;
    // Whether a creature may go from `from` to `to`. One that is already where it should not be may go anywhere.
    bool allows(const formats::Vec3& from, const formats::Vec3& to, float depth, Medium medium) const {
        return allows(to, depth, medium) || !allows(from, depth, medium);
    }
    // Whether no level wall is there, or on the overworld, no water that keeps the creature out. Much cheaper than
    // `footing`.
    bool is_open_space(const formats::Vec3& feet, float depth, Medium medium, const Obstacles& obstacles) const;

private:
    static const Obstacles no_obstacles;

    bool clear(const formats::Vec3& from, const formats::Vec3& to) const;

    struct Waypoint {
        formats::Vec3 position;
        std::vector<std::size_t> links;
        std::uint16_t id = 0;
        bool is_at_door = false;
        bool shut = false;
        // Not picked by a wandering creature.
        bool avoided = false;
        bool is_route_stop = false;
        bool in_water = false;
        bool in_lava = false;
    };
    static bool closed(const Waypoint& waypoint) { return waypoint.shut; }
    static bool suits(const Waypoint& waypoint, Medium medium) {
        return medium == Medium::Both || waypoint.in_water == (medium == Medium::Water);
    }

    // Null on the overworld, which has `ground_` instead.
    const formats::LevelBsp* bsp_ = nullptr;
    GroundUnder ground_;
    UnderWater under_water_;
    const Obstacles* obstacles_ = &no_obstacles;
    std::vector<Waypoint> waypoints_;
};

// A walking creature, in world units: 16 per level unit. It also flies and swims.
struct Walk {
    // The height above its feet from which a creature looks for its path.
    static constexpr float eye_height = 1024.0F;
    // A creature closer than this has arrived.
    static constexpr float arrival = 32.0F;
    // The highest step that it climbs.
    static constexpr float max_step_height = 768.0F;
    // World units a second for each unit of a record's speed.
    static constexpr float speed_unit = 28.0F;

    formats::Vec3 position;
    float heading = 0;
    // From the record of its kind.
    float speed = 0;
    // The radius of its bounding sphere.
    float radius = 0;
    // Its collision cylinder, and its own obstacle number.
    Body body;
    std::uint32_t number = 0;
    // The number of the creature that it goes after, which does not count as an obstacle.
    std::optional<std::uint32_t> pursued_creature;
    // In units of angle per second: see `turn_rate_of`.
    float turn_rate = 0;
    bool runs = false;
    // How many times its walking speed it runs at (1.5C `00497f80`).
    float run_pace = 1.75F;
    // While it leaps it goes at `leap_pace` times its walking speed.
    bool leaps = false;
    float leap_pace = 4.0F;
    Medium medium = Medium::Land;
    // See `depth`. Half its height when empty.
    std::optional<float> own_depth;
    // The depth of water over its feet that it goes no deeper than, or that a swimmer stays in: see `Paths::allows`.
    float depth() const { return own_depth.value_or(body.height / 2.0F); }
    // Set while it flies or swims. It then goes up or down towards the next point of its path, but its feet stay
    // between `min_y` and `max_y`.
    struct Floating {
        float min_y = 0;
        float max_y = 0;
        // The highest step that it gets over without a way around.
        float max_step_height = 0;
    };
    std::optional<Floating> floats;
    // The highest step that it gets over now.
    float max_step_up() const;

    // False when there is no path. It then stays where it is.
    bool go_to(const formats::Vec3& place, const Paths& paths);
    // The destination has moved a little. It keeps its current route.
    void follow(const formats::Vec3& place) {
        if (goal_) {
            goal_ = place;
        }
    }
    void stay() { goal_.reset(); }
    // Whether it has a destination. It keeps going until it arrives or something stops it.
    bool has_destination() const { return goal_.has_value(); }
    // Whether something blocks it.
    bool held() const { return held_ > 0.0F; }
    float left_to_go() const { return goal_ ? distance_to(*goal_) : 0.0F; }
    float distance_to(const formats::Vec3& place) const;
    formats::Vec3 eyes() const { return {position.x, position.y + eye_height, position.z}; }

    // False when it has been blocked so long that it gives up.
    bool update(float seconds, const Paths& paths);
    // Turns towards a heading and returns the angle still left, from -512 to 512.
    float turn_to(float wanted, float seconds);

private:
    // Checks whether the path to `next` is clear. Starts a search for another path if it is not, or may not be.
    void look_ahead(const formats::Vec3& next, const Paths& paths);
    // The distance that it walks in `seconds`.
    float reach_in(float seconds) const;
    // The position reached with no floor under it, by a step of this length to `aim` on the path to `next`.
    formats::Vec3 airborne_step(const formats::Vec3& aim, const formats::Vec3& next, float step,
                                const Paths& paths) const;

    std::optional<formats::Vec3> goal_;
    // The waypoints of its route, last first.
    std::vector<std::size_t> route_;
    PathResult path_result_;
    float look_timer_ = 0;
    // The next search result, computed on another thread. It is taken after a fixed time, so that the speed of the
    // thread does not change the behaviour. The search uses the paths, and a walk that is destroyed waits for it.
    std::future<PathResult> next_path_result_;
    float path_result_timer_ = 0;
    // How long it has been blocked.
    float held_ = 0;
    // Ramps from 0 to 1, or to -1, in the first second of a turn.
    float turning_ = 0;
};

// The turn rate of a creature of this body type, in units of angle per second (1.5C `00493560`).
float turn_rate_of(std::size_t body_type);

} // namespace odl::simulation
