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

// The transform of a model of a level: a point p of the file is at rotation · p + translation.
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
    // What an event names the door by, together with the level's slot in its segment.
    std::uint32_t id = 0;
    Kind kind = Kind::Sliding;
    // 0, 1 or 2 for x, y or z: the axis the door slides along or rotates about.
    std::uint8_t axis = 0;
    // The door's position when it is open, its position when shut being 0: in level units along
    // the axis for a sliding door, in 1024ths of a turn about it for a rotating one.
    float open_at = 0;
    // A point on the axis of rotation of a rotating door.
    formats::Vec3 hinge;
    // One of the few that hurt those they crush more than others do.
    bool heavy = false;

    // Such a door has no open and no shut: whichever it is moved towards, it rotates in the one
    // direction and its position stays within one turn.
    bool rotates_endlessly() const;
    // The position of a door that was at `position` and has moved by `amount`, which is not negative.
    float nearer_open(float position, float amount) const;
    float nearer_shut(float position, float amount) const;

    ModelPlacement placement(float position) const;

    bool operator==(const Door&) const = default;
};

// The doors of a level in the order of its entities: as in the game, every entity that names a
// model. Throws a FormatError when one lacks what the game reads of it or holds what the game
// cannot use.
std::vector<Door> doors_of(const formats::LevelBsp& bsp);

// The game's code names the heavy doors by their ids (1.5C `0045ae10`): six of one level.
// `level` is counted from 1 in the segment.
void mark_heavy(std::span<Door> doors, std::size_t segment, std::size_t level);

// The transform of every model of a level when `positions[i]` is the position of `doors[i]`.
std::vector<ModelPlacement> placements(const formats::LevelBsp& bsp, std::span<const Door> doors,
                                       std::span<const float> positions);

// What becomes of a door's next move when somebody may be in its way.
enum class Clearance : std::uint8_t { Free, Waits, Blocked };
// Asked before each move: `next` has the models with the door moved, and `by` is how far one that
// slides goes, in level units.
using AskClearance = std::function<Clearance(const Door& door, const std::vector<ModelPlacement>& next,
                                             const formats::Vec3& by)>;

// The doors of a level where they are at the moment, each on its way to where it was last sent.
class MovingDoors {
public:
    // What most of the game's triggers give a door.
    static constexpr float usual_speed = 4.0F;

    // What a door is sent to do.
    struct Order {
        bool open = false;
        // How far it moves in `seconds_per_door_speed`.
        float speed = usual_speed;
        // It goes no farther than this, and when it is blocked it turns round for good.
        std::optional<float> at_most = {};
        // It never arrives: once it is open it starts again from shut, and one that is blocked
        // waits. It goes until `stop`, or until it is sent again.
        bool on_and_on = false;
    };
    // A door that has done what it was sent to do.
    struct Arrival {
        // The id of the door.
        std::uint32_t door = 0;
        // The way it went last.
        bool open = false;
        // Whether it is as far that way as it goes.
        bool at_the_end = false;

        bool operator==(const Arrival&) const = default;
    };

    MovingDoors() = default;
    // `open` goes from 0 for shut to 1. The level has to outlive it.
    MovingDoors(const formats::LevelBsp& bsp, std::vector<Door> doors, float open);

    std::optional<std::size_t> with_id(std::uint32_t id) const;
    // One by itself, as an event has it: one that rotates endlessly then does so either way. With
    // `partner`, that one goes along, and both turn back when either is blocked.
    void send(std::size_t door, const Order& order, std::optional<std::size_t> partner = std::nullopt);
    // Has one stay where it is.
    void stop(std::size_t door);
    // All of them at once, at the usual speed.
    void open(bool wanted);
    // Whether any is, or is to be.
    bool are_open() const;
    // Whether any is still on its way. One that never arrives does not count.
    bool moving() const { return moving_; }
    // False when none has moved.
    bool update(float seconds, const AskClearance& ask = {});
    // Of those that were sent by themselves, since the last call.
    std::vector<Arrival> take_arrivals() { return std::exchange(arrivals_, {}); }

    // Those that are not shut, or are on their way for a distance.
    std::vector<data::LevelState::Door> state() const;
    // Has one that the level has be there, and stay.
    void put(const data::LevelState::Door& where);

    // None for a level without doors.
    const std::vector<ModelPlacement>& placements() const { return placements_; }

    // A door that is blocked goes all the way back. In the game it then comes again, for as long
    // as somebody is in its way, and can crush a creature to death; without this it stays there.
    bool blocked_try_again = true;

private:
    enum class Course : std::uint8_t { Forth, Back, GaveUp, Stopped };
    struct Moving {
        Door door;
        float position = 0;
        bool opens = false;
        Course course = Course::Forth;
        float speed = usual_speed;
        // Sent by itself, and not yet arrived.
        bool sent = false;
        // Of an order that goes no farther.
        std::optional<float> left = {};
        std::optional<std::size_t> partner = {};
        bool on_and_on = false;
    };
    void turn_back(Moving& moving) const;
    void part(std::size_t door);
    bool arrives(std::size_t door);

    std::vector<Moving> doors_;
    std::vector<ModelPlacement> placements_;
    std::vector<Arrival> arrivals_;
    bool moving_ = false;
};

} // namespace odl::level
