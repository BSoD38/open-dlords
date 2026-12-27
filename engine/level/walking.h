#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/vec3.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace odl::level {

// A full turn in the game's units of angle, which a creature's heading is in.
inline constexpr float heading_units_per_turn = 1024.0F;

// From 0 to `count` - 1.
std::size_t random_below(std::minstd_rand& random, std::size_t count);

// Which waypoints a creature uses.
enum class Medium : std::uint8_t { Land, Water, Both };

// The height of what a creature of the overworld stands on that steps to `feet`, in world units.
using FloorUnder = std::function<float(const formats::Vec3& feet)>;

// Where the creatures of a level walk, in world units: by its waypoints and on its floors, the
// level must outlive it. Or those of the overworld: straight to where they go.
class Paths {
public:
    Paths(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation);
    // shortcut: nothing stops them at water or at a prop; the ways that the game's scripts send
    // them avoid all water and nearly every prop, so look for both when something else sends them.
    explicit Paths(FloorUnder floor) : floor_(std::move(floor)) {}

    std::optional<std::size_t> with_id(std::uint16_t id) const;
    const formats::Vec3& position(std::size_t waypoint) const { return waypoints_[waypoint].position; }

    // The waypoint a creature starts from (1.5C `004d6a00`): of the three nearest the first with
    // a clear line to it, or else the nearest. Nothing in a level without any for `medium`.
    std::optional<std::size_t> nearest(const formats::Vec3& eyes, Medium medium) const;
    // Where a creature with nothing to do goes next (1.5C `004d5c10`): from link to link at
    // random, never twice to one waypoint, until it has come far enough or cannot go on.
    std::optional<std::size_t> stroll(std::size_t from, Medium medium, std::minstd_rand& random) const;
    // The waypoints of the shortest way, the last first and `from` left out. Nothing without one.
    std::optional<std::vector<std::size_t>> route(std::size_t from, std::size_t to, Medium medium) const;

    // Whether the way straight from where a creature stands to `place` has a floor, and no wall.
    bool walkable(const formats::Vec3& feet, const formats::Vec3& place) const;
    // The height of the feet at a waypoint, which is as high over them as the eyes are.
    float standing_height(const formats::Vec3& waypoint) const;
    // Where a creature that steps to `feet` stands. Nothing in a wall or without a floor in reach.
    std::optional<formats::Vec3> footing(const formats::Vec3& feet) const;

private:
    bool clear(const formats::Vec3& from, const formats::Vec3& to) const;

    struct Waypoint {
        formats::Vec3 position;
        std::vector<std::size_t> links;
        std::uint16_t id = 0;
        // Behind a door that is shut.
        bool blocked = false;
        // Not picked on a stroll.
        bool avoided = false;
        bool in_water = false;
        bool in_lava = false;
    };
    static bool suits(const Waypoint& waypoint, Medium medium) {
        return medium == Medium::Both || waypoint.in_water == (medium == Medium::Water);
    }

    // None on the overworld, which has `floor_` instead.
    const formats::LevelBsp* bsp_ = nullptr;
    FloorUnder floor_;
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
    // In units of angle a second: see `turn_rate_of`.
    float turn_rate = 0;
    bool runs = false;
    Medium medium = Medium::Land;

    // False, and it stays where it is, when there is no way.
    bool go_to(const formats::Vec3& place, const Paths& paths);
    void stay() { goal_.reset(); }
    // Whether it has somewhere to go to: it goes on until it is there or something stops it.
    bool on_its_way() const { return goal_.has_value(); }
    // 0 when it goes nowhere.
    float left_to_go() const { return goal_ ? distance_to(*goal_) : 0.0F; }
    float distance_to(const formats::Vec3& place) const;
    formats::Vec3 eyes() const { return {position.x, position.y + eye_height, position.z}; }

    void update(float seconds, const Paths& paths);
    // Turns towards a heading and gives what is left to turn, from -512 to 512.
    float turn_to(float wanted, float seconds);

private:
    std::optional<formats::Vec3> goal_;
    // The waypoints on its way there, the last first.
    std::vector<std::size_t> route_;
    // Grows from 0 to 1, or to -1, in the first second of a turn.
    float turning_ = 0;
};

// How fast the game turns a creature of a body (1.5C `00493560`).
float turn_rate_of(std::size_t body);

} // namespace odl::level
