#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/vec3.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The scene logic of one segment.
struct SceneTables {
    formats::SceneBounds bounds;
    formats::SceneSpecials specials;
    formats::SceneSwitches switches;
    formats::SceneTraps traps;
    formats::SceneTriggers triggers;
};

// Runs the scene logic of a segment: docs/systems/scene-logic.md.
// shortcut: of what an event does, only what concerns flags, records of the scene tables, dormant
// creatures, doors, props that walk and where the party is gets done; specials about the clock and
// about items never hold, and a switch needs no key. Add each with what it needs.
class SceneEvents {
public:
    using Occupant = data::SegmentState::Occupant;
    struct SwitchedProp {
        formats::SceneObjectId prop;
        bool on = false;
    };
    // A prop that an event shows or hides. One with an emitter emits or not instead.
    struct ShownProp {
        formats::SceneObjectId prop;
        bool shown = false;

        bool operator==(const ShownProp&) const = default;
    };
    // A door on its way: what `level::MovingDoors::send` takes.
    struct SentDoor {
        formats::SceneObjectId door;
        // The other of two that go together.
        std::optional<formats::SceneObjectId> with;
        bool open = false;
        float speed = 0;
        std::optional<float> at_most;
        bool on_and_on = false;

        bool operator==(const SentDoor&) const = default;
    };
    // The waypoint at a door that has opened or shut, by its id in the level of the door.
    struct DoorWaypoint {
        formats::SceneObjectId door;
        std::uint16_t waypoint = 0;
        bool shut = false;

        bool operator==(const DoorWaypoint&) const = default;
    };
    // One who is put elsewhere in the segment.
    struct Moved {
        // None for the party.
        std::optional<formats::SceneObjectId> creature;
        // A level of the segment, or `SceneBounds::terrain`.
        std::int32_t level = formats::SceneBounds::terrain;
        // The feet, in world units from the origin of the level.
        formats::Vec3 position;
        bool onto_the_ground = false;

        bool operator==(const Moved&) const = default;
    };
    // The party goes to another segment.
    struct Journey {
        std::int32_t segment = 0;
        std::int32_t level = formats::SceneBounds::terrain;
        formats::Vec3 position;
        // A switch of that segment, and the position that it takes when the party arrives.
        std::optional<std::int32_t> turned;
        bool on = false;

        bool operator==(const Journey&) const = default;
    };
    // The treasure that comes out of a prop that a member has opened: a record of D6TREAS.DAT, and the level
    // of what kept it shut.
    struct Treasure {
        formats::SceneObjectId prop;
        std::size_t record = 0;
        int level = 0;

        bool operator==(const Treasure&) const = default;
    };
    // What the events have done to the objects of one level of the segment.
    struct Outcome {
        std::vector<formats::SceneObjectId> woken;
        // The props that turn on or off with their switches.
        std::vector<SwitchedProp> switched;
        // The props whose traps have been dealt with, or have turned out harmless.
        std::vector<formats::SceneObjectId> opened;
        std::vector<Treasure> treasures;
        std::vector<SentDoor> doors;
        // Doors that stay where they are.
        std::vector<formats::SceneObjectId> stopped;
        std::vector<DoorWaypoint> waypoints;
        std::vector<Moved> moved;
        std::vector<ShownProp> shown;
        // The props that have gone on along their walks: `prop_offset` says how far.
        std::vector<formats::SceneObjectId> walked;
    };

    // `scripts` and `flags` have to outlive it. With `state` it goes on from there, and what became of the
    // props is an outcome again for each level.
    SceneEvents(std::int32_t segment, SceneTables tables, const formats::EventScripts& scripts, WorldFlags& flags,
                const data::SegmentState* state = nullptr);
    // Without its number and its levels.
    data::SegmentState state() const;
    std::int32_t segment() const { return segment_; }

    // Has the last `seconds` pass. `level` is the number of the level that the occupants are on, or
    // `SceneBounds::terrain`. `gone` tells whether a creature is dead or no longer there.
    void update(float seconds, std::int32_t level, std::span<const Occupant> occupants,
                const std::function<bool(formats::SceneObjectId)>& gone);
    // The member of the party uses a prop, and with it the trap that it has the first time. False
    // when it is no switch either.
    bool operate(formats::SceneObjectId prop);
    // Whether that is a switch or has a trap that has not been dealt with.
    bool can_operate(formats::SceneObjectId prop) const;
    // A door has done what `SentDoor` had it do: see `level::MovingDoors::Arrival`.
    void door_arrived(formats::SceneObjectId door, bool open, bool at_the_end);
    // The doors of a level that events wait for, sent as at first. They are no outcome any more.
    std::vector<SentDoor> take_doors_under_way(std::uint32_t level);
    // As an event sets a switch: for the one that the party's arrival in the segment turns.
    void turn_switch(std::int32_t number, bool on) { turn_by_event(number, on); }
    // Says where a prop was made, in world units from the origin of its level, for the events that
    // go by where it is. One that nobody has told of walks all the same.
    void place_prop(formats::SceneObjectId prop, const formats::Vec3& position);
    // How far the events have taken a prop from where it was made.
    formats::Vec3 prop_offset(formats::SceneObjectId prop) const;
    // What has happened since the last call to the objects of a level, which is 0 for the terrain.
    Outcome take_outcome(std::uint32_t level);
    std::optional<Moved> take_party_move() { return std::exchange(party_move_, std::nullopt); }
    std::optional<Journey> take_journey() { return std::exchange(journey_, std::nullopt); }

private:
    using Trigger = formats::SceneTriggers::Trigger;

    void test_areas(std::span<const Occupant> occupants);
    void test_specials(const std::function<bool(formats::SceneObjectId)>& gone);
    void follow_flags();
    bool inside(const formats::SceneBounds::Area& area, const Occupant& occupant) const;
    // None for an event that nobody set off.
    using Actor = std::optional<Occupant>;
    using Waiting = data::SegmentState::Waiting;

    // A prop that an event goes by or has moved.
    struct Prop {
        std::optional<formats::Vec3> made_at;
        // From where it was made: where it is, and where its walk ends.
        formats::Vec3 offset;
        formats::Vec3 walks_to;
        // In world units a second. It stands still at 0.
        float speed = 0;
        // As an event had it last.
        std::optional<bool> shown;
    };

    void resume(const data::SegmentState& state);
    void pass_time(float seconds);
    void walk_props(float seconds);
    void run(Trigger& trigger, const Actor& actor, std::size_t from = 0);
    // Runs a trigger as one that is not to run again, if its record says so.
    void fire(Trigger& trigger, const Actor& actor);
    // False when the event has nothing to wait for.
    bool send_door(Trigger& trigger, const formats::EventScripts::Instruction& instruction, std::size_t at,
                   const Actor& actor);
    static SentDoor order_of(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    // The prop of a switch turns with it, if it is one that does.
    void show_switch(const formats::SceneSwitches::Switch& one, bool on);
    // Has a switch and those of its ring take a position, and the flag of the first follow it.
    void turn(std::int32_t number, bool on);
    // As an event does it: triggers that follow the flag run even if it was so before.
    void turn_by_event(std::int32_t number, bool on);

    std::int32_t flag(std::int32_t number) const { return flags_->get(segment_, number); }
    void set_flag(std::int32_t number, std::int32_t value) { flags_->set(segment_, number, value); }

    std::int32_t segment_ = 0;
    SceneTables as_made_;
    SceneTables tables_;
    const formats::EventScripts* scripts_;
    WorldFlags* flags_;
    // Of every trigger the value that its flag had when last looked at.
    std::vector<std::int32_t> last_seen_;
    // Of every area, whether the member of the party was in it.
    std::vector<bool> was_inside_;
    std::int32_t level_ = formats::SceneBounds::terrain;
    std::optional<Occupant> member_;
    int steps_left_ = 0;
    std::vector<Waiting> waiting_;
    // By the values of their ids.
    std::map<std::uint32_t, Prop> props_;
    Outcome outcome_;
    std::optional<Moved> party_move_;
    std::optional<Journey> journey_;
};

} // namespace odl::simulation
