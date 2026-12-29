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

// Of one who looks from one place to another.
float heading_towards(const formats::Vec3& from, const formats::Vec3& to);

// From 0 to `count` - 1.
std::size_t random_below(std::minstd_rand& random, std::size_t count);

// Which waypoints a creature uses.
enum class Medium : std::uint8_t { Land, Water, Both };

enum class Liquid : std::uint8_t { None, Water, Lava };

// The height of the overworld's ground for a creature that steps to `feet`, in world units.
using GroundUnder = std::function<float(const formats::Vec3& feet, const Obstacles& obstacles)>;
// Whether a place of the overworld is under water.
using UnderWater = std::function<bool(const formats::Vec3& place)>;

// How a creature gets on: straight to where it goes, first somewhere else to get round something,
// or not at all.
struct WayOn {
    std::optional<formats::Vec3> detour;
    bool barred = false;
};

// Where the creatures of a level walk, in world units: by its waypoints and on its floors, the
// level must outlive it. Or those of the overworld: straight to where they go. The obstacles
// must outlive it too: creatures go round them, and step onto the props among them.
// Creatures look for ways on other threads, which call the two functions at any time.
class Paths {
public:
    Paths(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation,
          const Obstacles& obstacles = no_obstacles);
    explicit Paths(GroundUnder ground, UnderWater under_water = {}, const Obstacles& obstacles = no_obstacles)
        : ground_(std::move(ground)), under_water_(std::move(under_water)), obstacles_(&obstacles) {}

    const Obstacles& obstacles() const { return *obstacles_; }
    // Null on the overworld.
    const formats::LevelBsp* level() const { return bsp_; }
    // The height of the overworld's ground under one who stands at `feet`.
    float ground(const formats::Vec3& feet) const { return ground_(feet, *obstacles_); }
    Liquid liquid_at(const formats::Vec3& place) const;
    // Creatures go by a waypoint at a door only while the door is open. Of all the doors at once:
    void open_doors(bool open);
    // Of the door at the waypoint of an id.
    void shut_door_at(std::uint16_t id, bool shut);
    // The waypoints that are not as they are with every door shut.
    std::vector<data::LevelState::Waypoint> changed_waypoints() const;

    std::optional<std::size_t> with_id(std::uint16_t id) const;
    const formats::Vec3& position(std::size_t waypoint) const { return waypoints_[waypoint].position; }
    // Whether a creature goes all the way to a waypoint before it turns off its way (1.5C `004d6b80`).
    bool kept_to(std::size_t waypoint) const {
        return waypoint < waypoints_.size() && waypoints_[waypoint].kept_to;
    }

    // The waypoint a creature starts from (1.5C `004d6a00`): of the three nearest the first with
    // a clear line to it, or else the nearest. Nothing in a level without any for `medium`.
    std::optional<std::size_t> nearest(const formats::Vec3& eyes, Medium medium) const;
    // Where a creature with nothing to do goes next (1.5C `004d5c10`): from link to link at
    // random, never twice to one waypoint, until it has come far enough or cannot go on.
    std::optional<std::size_t> stroll(std::size_t from, Medium medium, std::minstd_rand& random) const;
    // The waypoints of the shortest way, the last first and `from` left out. Nothing without one.
    std::optional<std::vector<std::size_t>> route(std::size_t from, std::size_t to, Medium medium) const;

    // Whether one who stands somewhere sees another (1.5C `0044e3a0`): in a level when nothing solid
    // is between their middles or near their tops, on the overworld when the ground is not between
    // their middles.
    bool sees(const formats::Vec3& feet, float height, const formats::Vec3& others_feet, float others_height) const;
    // Whether the way straight from where a creature stands to `place` has a floor, and no wall.
    bool walkable(const formats::Vec3& feet, const formats::Vec3& place) const;
    // The height of the feet at a waypoint, which is as high over them as the eyes are.
    float standing_height(const formats::Vec3& waypoint) const;
    // Where a creature that steps to `feet` stands. Nothing in a wall or without a floor in reach.
    std::optional<formats::Vec3> footing(const formats::Vec3& feet) const { return footing(feet, *obstacles_); }
    // By a copy of its obstacles.
    std::optional<formats::Vec3> footing(const formats::Vec3& feet, const Obstacles& obstacles) const;
    // Whether a creature that high may stand there: the overworld's go no deeper into the water
    // than their middle, and those that swim no further out of it.
    bool allows(const formats::Vec3& feet, float height, Medium medium) const;
    // Whether no wall of a level is there, which takes far less than `footing`, or on the overworld
    // no water that keeps such a creature off.
    bool in_the_open(const formats::Vec3& feet, float height, Medium medium, const Obstacles& obstacles) const;

private:
    static const Obstacles no_obstacles;

    bool clear(const formats::Vec3& from, const formats::Vec3& to) const;

    struct Waypoint {
        formats::Vec3 position;
        std::vector<std::size_t> links;
        std::uint16_t id = 0;
        bool at_a_door = false;
        bool shut = false;
        // Not picked on a stroll.
        bool avoided = false;
        bool kept_to = false;
        bool in_water = false;
        bool in_lava = false;
    };
    static bool closed(const Waypoint& waypoint) { return waypoint.shut; }
    static bool suits(const Waypoint& waypoint, Medium medium) {
        return medium == Medium::Both || waypoint.in_water == (medium == Medium::Water);
    }

    // None on the overworld, which has `ground_` instead.
    const formats::LevelBsp* bsp_ = nullptr;
    GroundUnder ground_;
    UnderWater under_water_;
    const Obstacles* obstacles_ = &no_obstacles;
    std::vector<Waypoint> waypoints_;
};

// A creature that walks, in world units: 16 to the unit of a level.
struct Walk {
    // How far over its feet a creature looks for its way.
    static constexpr float eye_height = 1024.0F;
    // Closer than this it is there.
    static constexpr float arrival = 32.0F;
    // What it steps onto.
    static constexpr float highest_step = 768.0F;

    formats::Vec3 position;
    float heading = 0;
    // Of the record of its kind.
    float speed = 0;
    // Of its bounding sphere.
    float radius = 0;
    // What it collides by, and its number among the obstacles, where it is one itself.
    Body body;
    std::uint32_t number = 0;
    // That of the one it goes to, who is not in its way.
    std::optional<std::uint32_t> goes_after;
    // In units of angle a second: see `turn_rate_of`.
    float turn_rate = 0;
    bool runs = false;
    Medium medium = Medium::Land;

    // False, and it stays where it is, when there is no way.
    bool go_to(const formats::Vec3& place, const Paths& paths);
    // Where it goes has moved a little. It keeps to its way.
    void follow(const formats::Vec3& place) {
        if (goal_) {
            goal_ = place;
        }
    }
    void stay() { goal_.reset(); }
    // Whether it has somewhere to go to: it goes on until it is there or something stops it.
    bool on_its_way() const { return goal_.has_value(); }
    // Whether something keeps it from going on.
    bool held() const { return held_ > 0.0F; }
    // 0 when it goes nowhere.
    float left_to_go() const { return goal_ ? distance_to(*goal_) : 0.0F; }
    float distance_to(const formats::Vec3& place) const;
    formats::Vec3 eyes() const { return {position.x, position.y + eye_height, position.z}; }

    // False when something has been in its way for so long that it gives up.
    bool update(float seconds, const Paths& paths);
    // Turns towards a heading and gives what is left to turn, from -512 to 512.
    float turn_to(float wanted, float seconds);

private:
    // Looks whether the way to `next` is free, and has another looked for if it is not or may not be.
    void look_ahead(const formats::Vec3& next, const Paths& paths);
    // How far it walks in that time.
    float reach_in(float seconds) const;

    std::optional<formats::Vec3> goal_;
    // The waypoints on its way there, the last first.
    std::vector<std::size_t> route_;
    // Where it goes is so near that a prop there is where it belongs.
    WayOn way_on_;
    float until_look_ = 0;
    // The next way on, from another thread. It is taken after a set time, so that how fast that
    // thread is changes nothing. The search uses the paths, and a walk that ends waits for it.
    std::future<WayOn> way_to_come_;
    float until_way_ = 0;
    // How long something has kept it from going on.
    float held_ = 0;
    // Grows from 0 to 1, or to -1, in the first second of a turn.
    float turning_ = 0;
};

// How fast the game turns a creature of a body (1.5C `00493560`).
float turn_rate_of(std::size_t body);

} // namespace odl::simulation
