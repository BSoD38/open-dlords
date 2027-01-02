#pragma once

#include "engine/data/character.h"
#include "engine/data/encounter_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/segment_state.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/vec3.h"
#include "engine/rules/lock_attempt.h"
#include "engine/simulation/notice.h"
#include "engine/simulation/world_flags.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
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
// shortcut: opcodes that `run` has no case for are passed over, and specials about the clock and about items never
// hold. Add each with what it needs.
class SceneEvents {
public:
    using Occupant = data::SegmentState::Occupant;
    using Vulnerability = data::SegmentState::Vulnerability;
    using AttachedItem = data::SegmentState::AttachedItem;
    using NewCreature = data::SegmentState::NewCreature;
    using Spawner = data::SegmentState::Spawner;
    struct SwitchedProp {
        formats::SceneObjectId prop;
        bool on = false;
        // The prop is in its new position at once, as an event leaves it, instead of turning there.
        bool at_rest = false;
    };
    // A prop that an event shows or hides. For a prop with an emitter, this turns emission on or off instead.
    struct ShownProp {
        formats::SceneObjectId prop;
        bool shown = false;

        bool operator==(const ShownProp&) const = default;
    };
    // A door that is told to move: the arguments of `level::MovingDoors::send`.
    struct SentDoor {
        formats::SceneObjectId door;
        // The second door of a pair that moves together.
        std::optional<formats::SceneObjectId> with;
        bool open = false;
        float speed = 0;
        std::optional<float> max_distance;
        bool loops = false;
        // The row of `data::SceneRules::door_sounds`.
        std::int32_t sounds = 0;

        bool operator==(const SentDoor&) const = default;
    };
    // The waypoint at a door that has opened or shut, by its id in the level of the door.
    struct DoorWaypoint {
        formats::SceneObjectId door;
        std::uint16_t waypoint = 0;
        bool shut = false;

        bool operator==(const DoorWaypoint&) const = default;
    };
    // A creature or the player, moved elsewhere in the segment.
    struct Teleport {
        // None for the player.
        std::optional<formats::SceneObjectId> creature;
        // A level of the segment, or `SceneBounds::terrain`.
        std::int32_t level = formats::SceneBounds::terrain;
        // The feet, in world units from the origin of the level.
        formats::Vec3 position;
        bool snaps_to_ground = false;

        bool operator==(const Teleport&) const = default;
    };
    // Creatures that an event has spawned around a spot, as a random encounter spawns them.
    struct SpawnRequest {
        // Of the table of monsters, or -1 for one drawn from the tables of the place. Nothing is spawned for another.
        std::int32_t monster = 0;
        // A level of the segment, or `SceneBounds::terrain`.
        std::int32_t level = formats::SceneBounds::terrain;
        // In world units from the origin of the level.
        formats::Vec3 position;
        // See `level::SpawnFlag`.
        std::uint32_t spawn_flags = 0;
        // The most cells around the spot that are tried, and the creatures asked for. 0 stands for 25 cells, and for
        // as many creatures as a random encounter would spawn.
        std::int32_t cells = 0;
        std::int32_t count = 0;
        bool snaps_to_ground = true;

        bool operator==(const SpawnRequest&) const = default;
    };
    // The player goes to another segment.
    struct SegmentChange {
        std::int32_t segment = 0;
        std::int32_t level = formats::SceneBounds::terrain;
        formats::Vec3 position;
        // A switch of that segment, and the position that it takes when the player arrives.
        std::optional<std::int32_t> turned;
        bool on = false;

        bool operator==(const SegmentChange&) const = default;
    };
    // The treasure in a prop that a player character has opened: a record of D6TREAS.DAT, 0 for none, and the level of
    // the prop's lock or trap.
    struct Treasure {
        formats::SceneObjectId prop;
        std::size_t record = 0;
        int level = 0;

        bool operator==(const Treasure&) const = default;
    };
    // A lock or a trap that a player character has come to, for `rules::LockAttempt`.
    struct Attempt {
        formats::SceneObjectId prop;
        // 0 for a lock, otherwise the one effect that the trap has kept of those of its record.
        int effect = 0;
        int level = 0;
        bool jammed = false;

        bool operator==(const Attempt&) const = default;
    };
    // A trap that has gone off at the player who tried it.
    struct Sprung {
        formats::SceneObjectId prop;
        int effect = 0;
        int level = 0;

        bool operator==(const Sprung&) const = default;
    };
    // The monster that a trap without an effect spawns at its prop.
    struct Ambush {
        formats::SceneObjectId prop;
        std::uint16_t monster = 0;
        // The monster is spawned 160 units above the prop.
        bool raised = false;

        bool operator==(const Ambush&) const = default;
    };
    // Someone in the doorway of a door that moves is moved out of it.
    struct Push {
        // None for the player character.
        std::optional<formats::SceneObjectId> creature;
        // In world units.
        formats::Vec3 by;

        bool operator==(const Push&) const = default;
    };
    // A sound effect of an event or of a switch.
    struct Sound {
        // In MONSOUND.DAT. 0 for the sound of the prop itself.
        std::int32_t number = 0;
        // None for a sound without a place.
        std::optional<formats::SceneObjectId> prop{};

        bool operator==(const Sound&) const = default;
    };
    // An effect that an event launches, from a prop or from a place.
    struct Launched {
        // 0 for the sound alone.
        std::uint8_t kind = 0;
        // The sound effect that is heard where it goes to. None for 0 and below.
        std::int32_t sound = 0;
        // The first number of the spell's record, 0 for none.
        std::uint16_t spell = 0;
        // A level of the segment, or `SceneBounds::terrain`.
        std::int32_t level = formats::SceneBounds::terrain;
        std::optional<formats::SceneObjectId> prop{};
        // From the bone `EmitBase` of the prop instead of the prop's position.
        bool is_from_bone = false;
        // For an effect without a prop: in world units from the origin of the level.
        formats::Vec3 from{};
        bool snaps_to_ground = false;
        // From where it starts to its target.
        formats::Vec3 direction{};

        bool operator==(const Launched&) const = default;
    };
    // Everybody near a point is pushed away from it.
    struct Blast {
        // A level of the segment, or `SceneBounds::terrain`.
        std::int32_t level = formats::SceneBounds::terrain;
        // In world units from the origin of the level.
        formats::Vec3 centre;
        float radius = 0;
        // Pushes as hard as a hit of so much damage.
        std::int32_t strength = 0;
        // The creature that stays where it is.
        formats::SceneObjectId spared;

        bool operator==(const Blast&) const = default;
    };
    // The player character stands in a pool or in a fire.
    struct Exposure {
        bool is_fire = false;
        // The row of `data::SceneRules::pools` or `fires`.
        std::int32_t row = 0;
        // In world units: full strength up to this distance from `centre`, and none from twice as far. 0 for full
        // strength everywhere.
        float radius = 0;
        formats::Vec3 centre;

        bool operator==(const Exposure&) const = default;
    };
    // What a man of the chess puzzle does now.
    struct ChessMove {
        formats::SceneObjectId creature;
        // From 0, as in `data::ChessPuzzle`.
        std::int32_t man = 0;
        // The square of his row that he walks to. Empty for one who stays where he is.
        std::optional<std::int32_t> square;
        // From now on he is a monster like any other.
        bool set_free = false;

        bool operator==(const ChessMove&) const = default;
    };
    using Chessmen = std::array<formats::SceneObjectId, data::ChessPuzzle::men>;
    // What the events have done to the objects of one level of the segment.
    struct Outcome {
        std::vector<formats::SceneObjectId> woken;
        std::vector<Vulnerability> vulnerabilities;
        // The props that turn on or off with their switches.
        std::vector<SwitchedProp> switched;
        // The props whose traps or locks have been dealt with. A container among them opens.
        std::vector<formats::SceneObjectId> opened;
        std::vector<Treasure> treasures;
        std::vector<Sprung> sprung;
        std::vector<Ambush> ambushes;
        std::vector<SentDoor> doors;
        // Doors that stop where they are.
        std::vector<formats::SceneObjectId> stopped;
        std::vector<DoorWaypoint> waypoints;
        std::vector<Teleport> teleports;
        std::vector<ShownProp> shown;
        // The props and the items that have moved: `prop_position` says where they are.
        std::vector<formats::SceneObjectId> walked;
        // The props whose `transparency` or `is_passable` has changed.
        std::vector<formats::SceneObjectId> changed;
        // shortcut: what an event spawns on a level that the player is not on waits until the player is there, and is
        // not saved; spawn it at once when several levels run at a time.
        std::vector<SpawnRequest> spawn_requests;
        std::vector<NewCreature> new_creatures;
        std::vector<AttachedItem> attached;
        std::vector<Launched> launched;
        std::vector<Blast> blasts;
        std::vector<ChessMove> chess_moves;
        // The men, in order, once the chess puzzle goes back to its start.
        std::optional<Chessmen> chess_reset;
        std::vector<Sound> sounds;
    };

    // `scripts` and `flags` have to outlive it. With `state`, it resumes from that state, and each level's outcome
    // reports the changes to its props again.
    SceneEvents(std::int32_t segment, SceneTables tables, const formats::EventScripts& scripts, WorldFlags& flags,
                const data::SegmentState* state = nullptr);
    // The saved state, without the segment number and the levels.
    data::SegmentState state() const;
    std::int32_t segment() const { return segment_; }

    // Advances by `seconds`. `level` is the number of the level that the occupants are on, or `SceneBounds::terrain`.
    // `gone` tells whether a creature is dead or no longer there. `character`, here and below, is that of the player,
    // whose quests events ask for and set. Without it, they do neither. `dead_player` is where a player lies who is
    // not among the occupants, and who counts in a few areas all the same.
    void update(float seconds, std::int32_t level, std::span<const Occupant> occupants,
                const std::function<bool(formats::SceneObjectId)>& gone, data::Character* character = nullptr,
                const std::optional<formats::Vec3>& dead_player = std::nullopt);
    // The player character uses a prop. The first use rolls the record that the trap table has for the prop (1.5C
    // `0053be80`, Steam `0056f0b0`): one that is left without an effect is dealt with at once, as is any for a player
    // with the key of the prop's switch. Otherwise a lock or a trap waits in `take_attempt` at each use until
    // `conclude` deals with it. A switch whose key the player lacks stays as it is. False when the prop has no armed
    // trap and is no switch.
    bool operate(formats::SceneObjectId prop, data::Character* character = nullptr);
    std::optional<Attempt> take_attempt() { return std::exchange(attempt_, std::nullopt); }
    // What an attempt at the lock or the trap of a prop has come to (1.5C `0053c650` and `0053c7a0`, Steam
    // `0056f8b0` and `0056f9f0`). False when no lock or trap waits at the prop.
    bool conclude(formats::SceneObjectId prop, rules::LockAttempt::Outcome outcome, bool steam_version,
                  data::Character* character = nullptr);
    // Whether the prop is a switch or has a trap that is still armed.
    bool can_operate(formats::SceneObjectId prop) const;
    // What an event has said last: whether anybody can use the prop, or pick up the item. Empty while it is as placed.
    std::optional<bool> usable(formats::SceneObjectId prop) const;
    // Whether what has happened so far leaves a prop on: an event or a switch has turned it on, or its trap or lock
    // has been dealt with, which opens a container. For a prop that is made after the outcome that told of it.
    bool has_turned_on(formats::SceneObjectId prop, bool is_container) const;
    // A door has finished the move of its `SentDoor`: see `level::MovingDoors::Arrival`.
    void door_arrived(formats::SceneObjectId door, bool open, bool is_at_end, data::Character* character = nullptr);
    // The door moves that events wait for in a level, with their original parameters. They are removed from the
    // outcome.
    std::vector<SentDoor> take_doors_under_way(std::uint32_t level);
    // Sets a switch as an event does. Used for the switch that the player's arrival in the segment sets.
    void turn_switch(std::int32_t number, bool on) { turn_by_event(number, on); }
    // Sets the position where a prop or an item was placed, in world units from the origin of its level, for events
    // that depend on it. A prop without a known position can still walk relative to where it is.
    void place_prop(formats::SceneObjectId prop, const formats::Vec3& position);
    // How far events have moved a prop from where it was placed, and where it is now. The position is empty for one
    // that was not placed, or that has the place of another that was not.
    formats::Vec3 prop_offset(formats::SceneObjectId prop) const;
    std::optional<formats::Vec3> prop_position(formats::SceneObjectId prop) const;
    // Null for a prop that does not go round in a circle.
    const data::SegmentState::Circle* circle_of(formats::SceneObjectId prop) const;
    // The ids of the objects that some event of the segment moves or takes out of the way.
    std::set<std::uint32_t> moving_objects() const;
    // The transparency of a prop that is not drawn. A prop at 0 is opaque.
    static constexpr float not_drawn = 255.0F;
    // For a prop that is not made opaque: events fade it from there.
    void set_made_transparency(formats::SceneObjectId prop, float transparency);
    float transparency(formats::SceneObjectId prop) const;
    // Whether an event has had everything stop colliding with the prop.
    bool is_passable(formats::SceneObjectId prop) const;
    // Null for a prop that no event has given a light.
    const data::SegmentState::AddedLight* light_of(formats::SceneObjectId prop) const;
    std::span<const data::SegmentState::Beam> beams() const { return beams_; }
    // What has happened to the objects of a level since the last call. Level 0 is the terrain. Effects, blasts and
    // sounds on other levels are dropped: nobody is there.
    Outcome take_outcome(std::uint32_t level);
    // The items that events have placed and that are still there, on every level.
    std::span<const data::SegmentState::PlacedItem> placed_items() const { return placed_items_; }
    // Somebody has picked up the item of a slot, or an event removes it.
    void empty_slot(std::int32_t slot);
    // Those on the level of the last update.
    std::vector<Push> take_pushes() { return std::exchange(pushes_, {}); }
    std::vector<Exposure> take_exposures() { return std::exchange(exposures_, {}); }
    // What the player has been given, and the keys that switches have asked it for, since the last call.
    std::vector<Notice> take_notices() { return std::exchange(notices_, {}); }
    // Whether an event has fully healed the player character since the last call.
    bool take_healing() { return std::exchange(heals_player_, false); }
    // See `data::SegmentState::stops_healing`.
    bool stops_healing() const { return stops_healing_; }
    // An event has ended the game.
    bool game_is_over() const { return game_is_over_; }
    // Whether it ends with the film of the end and the credits.
    bool has_ending_films() const { return has_ending_films_; }
    // Moves the player as an event does.
    void move_player(const Teleport& teleport) { player_teleport_ = teleport; }
    std::optional<Teleport> take_player_teleport() { return std::exchange(player_teleport_, std::nullopt); }
    // Whether the game makes random encounters in the segment, as an event or a pick-up has set it. Empty while the
    // setting of the segment holds.
    std::optional<bool> encounters_on() const { return encounters_on_; }
    // Picking up one of two items of the game turns them on (1.5C `0042a810`).
    void enable_encounters() { encounters_on_ = true; }
    // The tables that events have given the levels: see `data::EncounterTable::table_at`.
    std::span<const data::GivenEncounterTable> encounter_tables() const { return encounter_tables_; }
    // The spawners that events have started. The simulation of the level runs them and removes those that are done.
    std::vector<Spawner>& spawners() { return spawners_; }
    // Whether one of the occupants, on the level of the last update, is in the box of an area, on or off.
    bool is_occupied(std::int32_t area, std::span<const Occupant> occupants) const;
    std::optional<SegmentChange> take_segment_change() { return std::exchange(segment_change_, std::nullopt); }

private:
    using Trigger = formats::SceneTriggers::Trigger;

    void test_areas(std::span<const Occupant> occupants, const std::optional<formats::Vec3>& dead_player);
    void test_specials(const std::function<bool(formats::SceneObjectId)>& gone);
    void follow_flags();
    bool inside(const formats::SceneBounds::Area& area, const Occupant& occupant) const;
    // Empty for an event that nobody triggered.
    using Actor = std::optional<Occupant>;
    using Waiting = data::SegmentState::Waiting;

    // A prop that an event depends on or has changed.
    struct Prop {
        std::optional<formats::Vec3> made_at;
        data::SegmentState::Prop now;
        float made_transparency = 0;
    };

    void resume(const data::SegmentState& state);
    // Before anything that runs triggers.
    void begin(data::Character* character);
    void pass_time(float seconds);
    void walk_props(float seconds);
    void fade_props(float seconds);
    Prop& prop_with(formats::SceneObjectId id) { return props_.try_emplace(id.value, Prop{{}, {id}}).first->second; }
    formats::SceneObjectId object_of(std::int32_t operand) const {
        return formats::SceneObjectId::in_segment(segment_, static_cast<std::uint32_t>(operand));
    }
    // Where the prop was placed whose place this one has.
    std::optional<formats::Vec3> place_of(const Prop& prop) const;
    void has_moved(formats::SceneObjectId prop);
    void has_changed(formats::SceneObjectId prop);
    void change_prop(formats::SceneObjectId id, std::int32_t change, std::int32_t value);
    // Runs a trigger and those that it calls.
    void run(Trigger& trigger, const Actor& actor, std::size_t from = 0);
    // Runs a trigger from the instruction `at` until it calls another one, which is returned, or is over.
    Trigger* run_until_call(Trigger& trigger, const Actor& actor, std::size_t& at);
    // Null for an actor that is not the player character.
    data::Character* character_of(const Actor& actor) const;
    // The value of a quest of the actor. Null for an actor that is not the player character.
    std::int8_t* quest_of(const Actor& actor, std::int32_t number) const;
    bool quest_holds(Trigger& trigger, const formats::EventScripts::Instruction& instruction, const Actor& actor) const;
    void set_quest(Trigger& trigger, const formats::EventScripts::Instruction& instruction, const Actor& actor);
    // Sets a flag if four others are the digits of a number.
    void match_flags(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    // Sets a flag unless the first few of five others are all 1.
    void check_runes(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    // Of five places, one has its flag set. Stepping on that one sets the flag of the next instead, and stepping on
    // any other starts again from the first.
    void advance_place(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void set_can_be_hurt(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void spawn_creature(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void start_spawner(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    bool has_item(Trigger& trigger, const formats::EventScripts::Instruction& instruction, const Actor& actor) const;
    void take_item(Trigger& trigger, const formats::EventScripts::Instruction& instruction, const Actor& actor);
    void attach_item(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void turn_prop(formats::SceneObjectId prop, bool on);
    void swap_props(formats::SceneObjectId first, formats::SceneObjectId second);
    void circle_prop(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void push_out(Trigger& trigger, const formats::EventScripts::Instruction& instruction, const Actor& actor);
    void launch(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void add_light(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void join_with_beam(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void give(Trigger& trigger, const formats::EventScripts::Instruction& instruction, const Actor& actor);
    void set_game_status(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    // Null for a free slot.
    data::SegmentState::PlacedItem* item_in(std::int32_t slot);
    void place_item(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void move_chessman(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    void reset_chess(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    // Runs a trigger, then disables it unless its record says that it repeats.
    void fire(Trigger& trigger, const Actor& actor);
    static void has_fired(Trigger& trigger);
    // False when the event has nothing to wait for.
    bool send_door(Trigger& trigger, const formats::EventScripts::Instruction& instruction, std::size_t at,
                   const Actor& actor);
    static SentDoor order_of(Trigger& trigger, const formats::EventScripts::Instruction& instruction);
    // What the first use of a record of the trap table has left it as.
    struct Roll {
        int effect = 0;
        bool jammed = false;
        int times_sprung = 0;
    };
    void roll(std::size_t trap);
    // The record is done: its prop opens or is operated (1.5C `0053c130`, Steam `0056f390`).
    void resolve_trap(formats::SceneTraps::Trap& trap);
    // The end of the switches for a prop that is none.
    std::vector<formats::SceneSwitches::Switch>::iterator switch_on(formats::SceneObjectId prop);
    bool has_matching_key(const formats::SceneSwitches::Switch& one) const {
        return one.key > 0 && character_ != nullptr && character_->carries(one.key);
    }
    // False for a prop that is no switch. `forced` when the lock or trap of the prop has just been dealt with without
    // the key.
    bool operate_switch(formats::SceneObjectId prop, bool forced);
    // Switches the prop of a switch too, if the switch has one that changes with it.
    void show_switch(const formats::SceneSwitches::Switch& one, bool on, bool at_rest);
    // Sets a switch and the others of its ring to a position. The flag of the first switch follows.
    void turn(std::int32_t number, bool on, bool at_rest);
    // Sets a switch as an event does: triggers that watch the flag run even if the flag already had that value.
    void turn_by_event(std::int32_t number, bool on);

    std::int32_t flag(std::int32_t number) const { return flags_->get(segment_, number); }
    void set_flag(std::int32_t number, std::int32_t value) { flags_->set(segment_, number, value); }

    std::int32_t segment_ = 0;
    SceneTables initial_playback_;
    SceneTables tables_;
    const formats::EventScripts* scripts_;
    WorldFlags* flags_;
    // For each trigger, the value of its flag at the last check.
    std::vector<std::int32_t> last_seen_;
    // Of every area, whether the player character was in it.
    std::vector<bool> was_inside_;
    // Of every record of the trap table: nothing until its first use, and for one that it left without an effect.
    std::vector<std::optional<Roll>> rolls_;
    std::optional<Attempt> attempt_;
    std::minstd_rand random_{std::random_device{}()};
    std::int32_t level_ = formats::SceneBounds::terrain;
    std::optional<Occupant> player_;
    // Only valid during the call that `begin` starts.
    data::Character* character_ = nullptr;
    int steps_left_ = 0;
    std::vector<Waiting> waiting_;
    // Keyed by object id.
    std::map<std::uint32_t, Prop> props_;
    Outcome outcome_;
    std::vector<Push> pushes_;
    std::vector<Exposure> exposures_;
    std::vector<Notice> notices_;
    bool heals_player_ = false;
    bool stops_healing_ = false;
    bool game_is_over_ = false;
    bool has_ending_films_ = false;
    std::vector<data::SegmentState::Beam> beams_;
    std::vector<data::SegmentState::PlacedItem> placed_items_;
    std::array<data::SegmentState::Chessman, data::ChessPuzzle::men> chessmen_{};
    // Of the update under way.
    float seconds_ = 0;
    std::optional<Teleport> player_teleport_;
    std::optional<SegmentChange> segment_change_;
    std::optional<bool> encounters_on_;
    std::vector<data::GivenEncounterTable> encounter_tables_;
    std::vector<Spawner> spawners_;
};

} // namespace odl::simulation
