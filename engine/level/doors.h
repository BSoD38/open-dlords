#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::level {

// A rotating door's position counts this many units to a full turn.
inline constexpr float door_units_per_turn = 1024.0F;
// An event gives a door's speed as the amount the door moves in this time (`0045ae10`).
inline constexpr float seconds_per_door_speed = 0.035F;

// The transform of a level model: a point p of the file is at rotation · p + translation.
struct ModelPlacement {
    std::array<float, 9> rotation{1.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 1.0F}; // row-major
    formats::Vec3 translation;

    formats::Vec3 to_world(const formats::Vec3& in_model_space) const;
    formats::Vec3 to_model(const formats::Vec3& in_world_space) const;

    bool operator==(const ModelPlacement&) const = default;
};

// A model of a level that the game's events move.
struct Door {
    enum class Kind : std::uint8_t { Sliding = 1, Rotating = 2 };

    std::uint32_t model = 0;
    // The id by which events refer to the door, together with the level's slot in its segment.
    std::uint32_t id = 0;
    Kind kind = Kind::Sliding;
    // 0, 1 or 2 for x, y or z: the axis the door slides along or rotates about.
    std::uint8_t axis = 0;
    // The door's position when it is open, its position when shut being 0: in level units along
    // the axis for a sliding door, in 1024ths of a turn about it for a rotating one.
    float open_at = 0;
    // A point on the axis of rotation of a rotating door.
    formats::Vec3 hinge;
    // One of the few doors that do more crushing damage than the others.
    bool heavy = false;

    // A door with no open or shut state. Whichever way it is sent, it rotates in the same direction, and its position
    // stays within one turn.
    bool rotates_endlessly() const;
    // The new position of a door at `position` after it moves by `amount` towards open or shut. `amount` is not
    // negative.
    float nearer_open(float position, float amount) const;
    float nearer_shut(float position, float amount) const;

    ModelPlacement placement(float position) const;

    bool operator==(const Door&) const = default;
};

// The doors of a level, in entity order. As in the game, every entity that names a model is a door. Throws a
// FormatError when an entity lacks a value that the game reads or has one that the game cannot use.
std::vector<Door> doors_of(const formats::LevelBsp& bsp);

// The game's code names the heavy doors by their ids (1.5C `0045ae10`): six of one level.
// `level` is counted from 1 in the segment.
void mark_heavy(std::span<Door> doors, std::size_t segment, std::size_t level);

// The transform of every model of a level when `positions[i]` is the position of `doors[i]`.
std::vector<ModelPlacement> placements(const formats::LevelBsp& bsp, std::span<const Door> doors,
                                       std::span<const float> positions);

// Whether a door can make its next move, when somebody may be in its way.
enum class Clearance : std::uint8_t { Free, Waits, Blocked };
// Called before each move. `next` holds the model placements with the door moved. `by` is how far a sliding door
// moves, in level units.
using AskClearance = std::function<Clearance(const Door& door, const std::vector<ModelPlacement>& next,
                                             const formats::Vec3& by)>;

// The doors of a level where they are at the moment, each on its way to where it was last sent.
class MovingDoors {
public:
    // What most of the game's triggers give a door.
    static constexpr float usual_speed = 4.0F;

    struct Order {
        bool open = false;
        // How far it moves in `seconds_per_door_speed`.
        float speed = usual_speed;
        // The maximum distance to move. When blocked, the door reverses and keeps the new direction.
        std::optional<float> max_distance = {};
        // The door never arrives: once open it starts again from shut, and when blocked it waits. It moves until
        // `stop` or a new order.
        bool loops = false;
    };
    // A door that has finished its order.
    struct Arrival {
        // The id of the door.
        std::uint32_t door = 0;
        // True if it last moved towards open.
        bool open = false;
        // Whether it reached the end of its travel in that direction.
        bool is_at_end = false;

        bool operator==(const Arrival&) const = default;
    };
    // A door moved with `send` starts to move one way, or gets to the end of its way. Of a pair only the first counts.
    struct Leg {
        // The id of the door.
        std::uint32_t door = 0;
        bool is_over = false;

        bool operator==(const Leg&) const = default;
    };

    MovingDoors() = default;
    // `open` goes from 0 for shut to 1. The level has to outlive it.
    MovingDoors(const formats::LevelBsp& bsp, std::vector<Door> doors, float open);

    std::optional<std::size_t> with_id(std::uint32_t id) const;
    const Door& door(std::size_t which) const { return doors_.at(which).door; }
    // Sends one door, as an event does. A door that rotates endlessly then rotates whether `order.open` is true or
    // false. A `partner` door moves with it, and both turn back when either is blocked.
    void send(std::size_t door, const Order& order, std::optional<std::size_t> partner = std::nullopt);
    void stop(std::size_t door);
    // Opens or shuts all doors at the usual speed.
    void open(bool wanted);
    // Whether any door is open or has been sent open.
    bool are_open() const;
    // Whether any door is still moving. A door with `loops` does not count.
    bool moving() const { return moving_; }
    // False when none has moved.
    bool update(float seconds, const AskClearance& ask = {});
    // The arrivals, since the last call, of doors moved with `send`.
    std::vector<Arrival> take_arrivals() { return std::exchange(arrivals_, {}); }
    // What the doors have done since the last call, in order.
    std::vector<Leg> take_legs() { return std::exchange(legs_, {}); }

    // The doors to save: those not shut, and those with some `max_distance` left to move.
    std::vector<data::LevelState::Door> state() const;
    // Moves one of the level's doors to a given state and stops it there.
    void put(const data::LevelState::Door& where);

    // None for a level without doors.
    const std::vector<ModelPlacement>& placements() const { return placements_; }

    // A blocked door goes all the way back. In the game it then tries again, for as long as somebody is in its way,
    // and can crush them to death. With this false, it stays back.
    bool blocked_try_again = true;

private:
    enum class Course : std::uint8_t { Forth, Back, GaveUp, Stopped };
    struct Moving {
        Door door;
        float position = 0;
        bool opens = false;
        Course course = Course::Forth;
        float speed = usual_speed;
        // Moved with `send` and not yet arrived.
        bool sent = false;
        // The distance left to move, for an order with `max_distance`.
        std::optional<float> left = {};
        std::optional<std::size_t> partner = {};
        bool loops = false;
        // Whether `legs_` tells of the door, and whether it has told of the start of this one.
        bool counts = false;
        bool under_way = false;
    };
    void finish_leg(Moving& moving);
    void turn_back(Moving& moving) const;
    void part(std::size_t door);
    bool arrives(std::size_t door);

    std::vector<Moving> doors_;
    std::vector<ModelPlacement> placements_;
    std::vector<Arrival> arrivals_;
    std::vector<Leg> legs_;
    bool moving_ = false;
};

} // namespace odl::level
