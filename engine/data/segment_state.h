#pragma once

#include "engine/data/item_make.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::data {

// How a creature behaves, and whom it minds. The script of a character reads it and changes it.
struct Behaviour {
    // The modes. In any other, which only scripts ask for, a creature stays where it is.
    static constexpr std::int32_t goes_about = 0;
    static constexpr std::int32_t stays = -1;
    static constexpr std::int32_t waking = 12;
    static constexpr std::int32_t dormant = 13;

    std::int32_t mode = goes_about;
    // Whether it stays where it is once it has woken.
    bool stays_awake_in_place = false;
    // Whether the member of the party is its target, which it goes after and faces.
    bool has_target = false;
    // A character minds nobody but those its script tells it to until something provokes it.
    bool provoked = false;
    // Takes no target by itself.
    bool ignores = false;

    bool operator==(const Behaviour&) const = default;
};

// How far the script of a character has come: see `simulation::CharacterScript`.
struct ScriptState {
    // A time at which the script goes on by itself.
    struct Wait {
        // The index of an instruction.
        std::size_t next = 0;
        float seconds = 0;
        // It greets the member, unless they have gone by then.
        bool greets = false;

        bool operator==(const Wait&) const = default;
    };

    struct Destination {
        // The level's number in its segment, or a negative number for the open.
        std::int32_t level = 0;
        // A waypoint's id, or else a position in world units from the level's origin.
        std::optional<std::uint16_t> waypoint;
        formats::Vec3 position;

        bool operator==(const Destination&) const = default;
    };

    // What the script has asked of its character so far, besides how it is to behave.
    struct Orders {
        // Where it goes and then stays. Without one it strolls about.
        std::optional<Destination> destination;
        // The heading that it turns to while it stands.
        std::optional<float> facing;
        bool runs = false;
        bool flees = false;
        bool gone = false;
        bool cannot_be_hurt = false;
        // shortcut: it fades out and in at once; fade it over a while once the renderer blends
        // the bodies of creatures.
        bool unseen = false;

        bool operator==(const Orders&) const = default;
    };

    // What the character says to the member of the party, without the marks of its topics.
    struct Line {
        std::string text;
        // A short one over its head, which is no part of a conversation.
        bool overhead = false;

        bool operator==(const Line&) const = default;
    };

    std::vector<Wait> waits{Wait{}};
    // The index of the instruction that handles each event.
    std::array<std::optional<std::size_t>, 17> handlers{};
    float greets_within = 4096.0F;
    float lets_go_beyond = 10240.0F;
    // Whether the member takes part in what the character does, and has gone away since.
    bool linked = false;
    bool left = false;
    // What the next update begins with, or this one ends with.
    bool goes = false;
    bool alone = false;
    bool spoken_to = false;
    bool attacked = false;
    bool said_goodbye = false;
    std::array<std::int32_t, 32> flags{};
    std::array<std::int32_t, 8> member_flags{};
    std::uint32_t bits = 0;
    std::array<float, 4> timers{};
    Orders orders;
    std::optional<std::size_t> action;

    bool talks = false;
    // Offers no topics, between the parts of a long speech.
    bool holds_topics = false;
    // The topics that it offers to everybody.
    std::vector<std::string> offered;
    // Where it goes on once the member has read what it said.
    std::optional<std::size_t> awaits;
    bool read = false;
    bool done = false;
    std::optional<std::string> asked;
    // What the member asked about last.
    std::string keyword;
    // A message that it puts together from parts.
    std::string in_parts;
    std::vector<Line> lines;
    std::optional<std::int32_t> shown_quest;

    bool operator==(const ScriptState&) const = default;
};

struct CreatureState {
    // Its number among the objects of its level or of the overworld.
    std::uint32_t object = 0;
    // The floor under it, in world units.
    formats::Vec3 position;
    float heading = 0;
    std::int32_t hit_points = 0;
    std::size_t action = 0;
    // The seconds that it still lies there, once it is dead: 0 when it is gone.
    std::optional<float> lies_for;
    // The items on its body then.
    std::vector<std::uint16_t> holds;
    // What is left of the durability of its shield: nothing for all of it.
    std::optional<std::int32_t> shield_condition;
    // Under the ground, unseen until it wakes.
    bool hides = false;
    Behaviour behaviour;
    std::optional<ScriptState> script;

    bool operator==(const CreatureState&) const = default;
};

struct LevelState {
    struct Door {
        // Its id in the level.
        std::uint32_t door = 0;
        // See `level::Door::open_at`.
        float position = 0;
        // How far it still goes, for one on its way that stops before its end.
        std::optional<float> left;

        bool operator==(const Door&) const = default;
    };
    // One at a door, where creatures pass or not.
    struct Waypoint {
        std::uint16_t id = 0;
        bool shut = false;

        bool operator==(const Waypoint&) const = default;
    };

    // An item that a creature or a prop has dropped.
    struct Dropped {
        std::uint16_t item = 0;
        // In world units.
        formats::Vec3 position;
        float heading = 0;
        // The seconds until it is gone, for one that does not stay.
        std::optional<float> seconds_left;
        // Whether stars rise from it, as from what a prop held.
        bool stars = false;
        // Nothing for one that is made as its record says.
        std::optional<ItemMake> make{};

        bool operator==(const Dropped&) const = default;
    };

    // In its segment, from 1, and 0 on the overworld.
    std::size_t number = 0;
    // The doors that are not shut, and the waypoints that are not as they are with every door shut.
    std::vector<Door> doors;
    std::vector<Waypoint> waypoints;
    std::vector<CreatureState> creatures;
    // The props in pieces, by their numbers among the objects of the level.
    std::vector<std::uint32_t> broken;
    // Likewise the items placed there that somebody has picked up.
    std::vector<std::uint32_t> taken;
    std::vector<Dropped> dropped;

    bool operator==(const LevelState&) const = default;
};

// What has become of a segment that the party has been in, besides its state flags: what differs from
// the scene tables of the game, whose records count from 1 and the traps from 0.
struct SegmentState {
    struct Trigger {
        std::int32_t number = 0;
        bool active = false;
        // The value that its flag had when last looked at.
        std::int32_t last_seen = 0;
        // None when they are those of the table.
        std::vector<std::int32_t> arguments;

        bool operator==(const Trigger&) const = default;
    };
    struct Area {
        std::int32_t number = 0;
        bool active = false;
        // Whether the member of the party is in it.
        bool inside = false;

        bool operator==(const Area&) const = default;
    };
    struct Switch {
        std::int32_t number = 0;
        bool on = false;
        bool enabled = false;

        bool operator==(const Switch&) const = default;
    };
    // A prop that the events have shown, hidden or moved.
    struct Prop {
        formats::SceneObjectId prop;
        std::optional<bool> shown;
        // From where it was made: where it is, and where its walk ends.
        formats::Vec3 offset;
        formats::Vec3 walks_to;
        // In world units a second. It stands still at 0.
        float speed = 0;

        bool operator==(const Prop&) const = default;
    };
    // Who sets off an event.
    struct Occupant {
        // Halfway up, in world units from the origin of the level.
        formats::Vec3 position;
        // None for the member of the party.
        std::optional<formats::SceneObjectId> creature;

        bool operator==(const Occupant&) const = default;
    };
    // An event that goes on once time has passed or a door has arrived.
    struct Waiting {
        // The index of its trigger, and in its event that of the instruction it waits at.
        std::size_t trigger = 0;
        std::size_t at = 0;
        // None for an event that nobody set off.
        std::optional<Occupant> actor;
        float seconds_left = 0;
        // What a door instruction waits for.
        std::optional<formats::SceneObjectId> door;
        // The flag that it waits to be clear, of a door that goes on and on.
        std::optional<std::int32_t> while_set = {};

        bool operator==(const Waiting&) const = default;
    };

    std::size_t number = 0;
    std::vector<Trigger> triggers;
    std::vector<Area> areas;
    std::vector<Switch> switches;
    // Those that are over, and the traps that have been dealt with.
    std::vector<std::int32_t> specials;
    std::vector<std::size_t> traps;
    std::vector<Prop> props;
    std::vector<Waiting> waiting;
    // The creatures that events have woken on levels that nobody has been on since.
    std::vector<formats::SceneObjectId> woken;
    // Those that the party has been on.
    std::vector<LevelState> levels;

    bool operator==(const SegmentState&) const = default;
};

} // namespace odl::data
