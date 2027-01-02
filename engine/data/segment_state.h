#pragma once

#include "engine/data/status_effects.h"
#include "engine/data/character.h"
#include "engine/data/encounter_table.h"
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

// A creature's behaviour mode and targeting. An NPC's script reads and changes it.
struct Behaviour {
    // Values of `mode`. Scripts can set other values; a creature then stays where it is.
    static constexpr std::int32_t roaming = 0;
    static constexpr std::int32_t stays = -1;
    static constexpr std::int32_t waking = 12;
    static constexpr std::int32_t dormant = 13;

    std::int32_t mode = roaming;
    // Whether it stays where it is once it has woken.
    bool is_stationary = false;
    // Whether it targets the player character. It chases and faces its target.
    bool has_target = false;
    // An NPC targets nobody, except as its script tells it to, until something provokes it.
    bool provoked = false;
    // Takes no target by itself.
    bool ignores = false;
    // The number of the creature that it targets in place of the player character. `has_target` is false while this is
    // set.
    std::optional<std::uint32_t> target{};
    // Sides with the player: it takes no player for its target by itself, and no ally takes it for a foe.
    bool ally = false;
    // The number of whom it stays with while it has no target: `level::player_number`, or a creature.
    std::optional<std::uint32_t> follows{};

    bool operator==(const Behaviour&) const = default;
};

// The execution state of an NPC's script: see `simulation::NpcScript`.
struct ScriptState {
    // A point where the script resumes by itself after `seconds`.
    struct Wait {
        // The index of an instruction.
        std::size_t next = 0;
        float seconds = 0;
        // A greeting. It runs only if the player is still `linked`.
        bool greets = false;

        bool operator==(const Wait&) const = default;
    };

    struct Destination {
        // The level's number in its segment, or a negative number for outdoors.
        std::int32_t level = 0;
        // A waypoint's id, or else a position in world units from the level's origin.
        std::optional<std::uint16_t> waypoint;
        formats::Vec3 position;

        bool operator==(const Destination&) const = default;
    };

    // Orders that the script has given its NPC, other than its behaviour.
    struct Orders {
        // Where the NPC goes and then stays. Without one it wanders.
        std::optional<Destination> destination;
        // The heading that it turns to while it stands.
        std::optional<float> facing;
        bool runs = false;
        bool flees = false;
        bool gone = false;
        bool cannot_be_hurt = false;
        // shortcut: the NPC vanishes and reappears instantly; fade it over time once the renderer can blend the meshes
        // of creatures.
        bool unseen = false;
        // The items that the script has put on the NPC, in the order in which it did.
        std::vector<std::uint16_t> equipped;
        // Whether others collide with the NPC. Nothing: as the record of its monster says.
        std::optional<bool> collides;

        bool operator==(const Orders&) const = default;
    };

    // A line that the NPC says to the player character, or they to it, with the topic markers removed. Or a line of the
    // game itself, which has a `number` instead of a text.
    struct Line {
        // `Cleared` is no line: it empties what was said before it. Saved games have these as numbers.
        enum class Kind : std::uint8_t {
            Npc,
            Player,
            ItemGiven,
            ItemTaken,
            GoldGiven,
            GoldTaken,
            Experience,
            Cleared,
            AttributeGained,
            AttributeLost,
            HeraldryGained
        };

        std::string text{};
        // A short line shown over its head, outside a conversation.
        bool overhead = false;
        // The number of the message in the script, which names its recording. Empty for a text of several messages and
        // for what the player says.
        std::optional<std::int32_t> message{};
        Kind kind = Kind::Npc;
        // The number of the item, the attribute or the heraldry, or how much gold or experience it is.
        std::int32_t number = 0;
        // What the attribute is from then on.
        std::int32_t value = 0;

        bool operator==(const Line&) const = default;
    };

    std::vector<Wait> waits{Wait{}};
    // The index of the instruction that handles each event.
    std::array<std::optional<std::size_t>, 17> handlers{};
    float greeting_range = 4096.0F;
    float goodbye_range = 10240.0F;
    // `linked`: the player is engaged with the NPC. `left`: the player has since gone beyond `goodbye_range`.
    bool linked = false;
    bool left = false;
    // Pending events, which the next update handles at its start, or the current update at its end.
    bool goes = false;
    bool alone = false;
    bool spoken_to = false;
    bool attacked = false;
    bool said_goodbye = false;
    std::array<std::int32_t, 32> flags{};
    std::array<std::int32_t, 8> player_flags{};
    std::uint32_t bits = 0;
    std::array<float, 4> timers{};
    Orders orders;
    std::optional<std::size_t> action;

    bool talks = false;
    // Offers no topics, between the parts of a long speech.
    bool holds_topics = false;
    // The topics that it offers to everyone.
    std::vector<std::string> offered;
    // Those of `offered` that it holds back for now.
    std::vector<std::string> withheld;
    // Where the script continues once the player has read what the NPC said.
    std::optional<std::size_t> awaits;
    bool read = false;
    // Where the script continues after each line over the NPC's head that is not over yet, oldest first.
    std::vector<std::size_t> overhead;
    bool done = false;
    std::optional<std::string> asked;
    // What the player asked about last.
    std::string keyword;
    // The message being built from parts.
    std::string in_parts;
    // The replies to the question that the player has been asked. `awaits` is where its script continues with one.
    std::vector<std::string> replies;
    // The index of the reply that the player has picked, pending, and of the last one that a script continued with.
    std::optional<std::size_t> answered;
    std::size_t reply = 0;
    // What the NPC has to give and has been given.
    std::int32_t gold = 0;
    std::vector<Line> lines;
    std::optional<std::int32_t> shown_quest;

    bool operator==(const ScriptState&) const = default;
};

struct CreatureState {
    // Its number among the objects of its level or of the overworld.
    std::uint32_t object = 0;
    // Position of its feet, in world units.
    formats::Vec3 position;
    float heading = 0;
    std::int32_t hit_points = 0;
    std::size_t action = 0;
    // Once dead: the seconds that the corpse remains, 0 when it is gone.
    std::optional<float> corpse_seconds;
    // The loot on its corpse, as in `simulation::Actor::holds`.
    std::vector<std::uint16_t> holds;
    // The durability points that its shield has left. Empty when it has all of them.
    std::optional<std::int32_t> shield_condition;
    // The same of the weapons in its main and its second hand.
    std::optional<std::int32_t> weapon_condition;
    std::optional<std::int32_t> second_weapon_condition;
    // Hidden underground until it wakes.
    bool hides = false;
    // Set by an event. For a creature with a script, `ScriptState::Orders` has it instead.
    bool cannot_be_hurt = false;
    // Whether it is in the air by its own wings. Empty for a creature of a kind that never changes this.
    std::optional<bool> flies;
    Behaviour behaviour;
    std::optional<ScriptState> script;
    // Empty when it has none.
    std::optional<StatusEffects> status_effects{};

    bool operator==(const CreatureState&) const = default;
};

struct LevelState {
    struct Door {
        // Its id in the level.
        std::uint32_t door = 0;
        // See `level::Door::open_at`.
        float position = 0;
        // Only for a moving door that stops before its end: the distance it still has to go.
        std::optional<float> left;

        bool operator==(const Door&) const = default;
    };
    // A waypoint at a door. `shut` tells whether creatures are blocked there.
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
        formats::Vec3 angles;
        // Seconds until it despawns. Empty for an item that stays.
        std::optional<float> seconds_left;
        // Whether it emits star particles, as items dropped by a prop do.
        bool stars = false;
        // Empty for an item that is made as its record says.
        std::optional<ItemMake> make{};
        // The object number of the prop that holds it, which nobody takes it from. 0 for none.
        std::uint32_t held_by = 0;
        // See `simulation::GroundItems::Item`.
        std::optional<Character::Carried> carried{};

        bool operator==(const Dropped&) const = default;
    };

    // What is known of a creature that a spell has summoned.
    struct Summoned {
        // The number of whom it belongs to: `level::player_number`, or a creature. Nobody once it has broken free.
        std::optional<std::uint32_t> owner;
        // The seconds until it leaves.
        float seconds_left = 0;
        // The seconds until it may break free. Empty for one that never does.
        std::optional<float> loyal_seconds{};

        bool operator==(const Summoned&) const = default;
    };

    // A living creature that was spawned around the player in mid-play: see `simulation::Simulation::set_spawning`.
    struct Spawned {
        // Its record in D6MONS.DAT.
        std::uint16_t monster = 0;
        // See `level::SpawnFlag`.
        std::uint32_t flags = 0;
        // Its number among the creatures, which its gear is rolled from.
        std::uint32_t number = 0;
        // Without an object number.
        CreatureState state;
        // What its encounter added to its strength, in tenths: see `rules::CombatRules::roll_creature_strength`.
        int stronger = 0;
        std::optional<Summoned> summoned{};

        bool operator==(const Spawned&) const = default;
    };

    // A prop that spins: see `SceneRules::spinners`.
    struct Spinner {
        // Its number among the objects of the level.
        std::uint32_t prop = 0;
        // In units of angle, 1024 to a full turn, and in those a second.
        float heading = 0;
        float speed = 0;
        // Until it slows down to stop, or until it closes.
        float seconds_left = 0;
        bool is_open = false;
        // It is slow enough to stop on the next quarter turn.
        bool is_stopping = false;

        bool operator==(const Spinner&) const = default;
    };

    // Level number in its segment, from 1; 0 is the overworld.
    std::size_t number = 0;
    // Only the doors that are not shut, and the waypoints that differ from their state with every door shut.
    std::vector<Door> doors;
    std::vector<Waypoint> waypoints;
    std::vector<CreatureState> creatures;
    std::vector<Spawned> spawned;
    // Broken props, by their numbers among the objects of the level.
    std::vector<std::uint32_t> broken;
    // The placed items that have been picked up, numbered the same way.
    std::vector<std::uint32_t> taken;
    std::vector<Dropped> dropped;
    std::vector<Spinner> spinners;
    // The row of `SceneRules::force_areas` that throws the player. Empty when none does.
    std::optional<std::uint32_t> thrown_by{};
    // The seconds for which a force area has pulled the player.
    float pull_seconds = 0;

    bool operator==(const LevelState&) const = default;
};

// The saved changes of a segment that the player has been in, other than its state flags: what differs from the game's
// scene tables. Records are numbered from 1, traps from 0.
struct SegmentState {
    struct Trigger {
        std::int32_t number = 0;
        bool active = false;
        // The value of its flag when last checked.
        std::int32_t last_seen = 0;
        // Empty when unchanged from the table.
        std::vector<std::int32_t> arguments;

        bool operator==(const Trigger&) const = default;
    };
    struct Area {
        std::int32_t number = 0;
        bool active = false;
        bool inside = false;

        bool operator==(const Area&) const = default;
    };
    struct Switch {
        std::int32_t number = 0;
        bool on = false;
        bool enabled = false;
        // Needs its key no more.
        bool unlocked = false;

        bool operator==(const Switch&) const = default;
    };
    // The way of an object that goes round a point for good.
    struct Circle {
        // In world units, from the origin of the level of the object.
        formats::Vec3 centre;
        float radius = 0;
        // In units of angle: 0 is towards +z and 256 towards +x.
        float angle = 0;
        // In units of angle a second. The sign is the way round.
        float speed = 0;
        // How many objects were under way before it, which tilts it.
        std::int32_t launch_order = 0;

        // Its angle about the x axis. 1.5C `00453e30`.
        float tilt() const { return angle + 128.0F * static_cast<float>(launch_order); }

        bool operator==(const Circle&) const = default;
    };
    // The light that an event gives a prop with an emitter, at that emitter.
    struct AddedLight {
        // In level units: see `level::PointLight::range`.
        float radius = 0;
        std::array<std::uint8_t, 3> colour{};

        bool operator==(const AddedLight&) const = default;
    };
    // What the events have done to a prop, or to an item that lies in the world.
    struct Prop {
        formats::SceneObjectId prop;
        std::optional<bool> shown{};
        // Relative to where it was placed: its current position, and the destination of its walk.
        formats::Vec3 offset{};
        formats::Vec3 target_offset{};
        // In world units a second. It stands still at 0.
        float speed = 0;
        // The prop that it was swapped with: `offset` and `target_offset` are relative to where that one was placed.
        // 0 for none.
        formats::SceneObjectId in_place_of{};
        std::optional<Circle> circle{};
        std::optional<bool> usable{};
        std::optional<bool> on{};
        std::optional<AddedLight> light{};
        // An event has taken it out of the way: nothing collides with it.
        bool is_passable = false;
        // From 0, which is opaque, to 255, at which it is not drawn. Empty while it is as it was made.
        std::optional<float> transparency{};
        // The transparency that it fades to. Empty when it does not fade.
        std::optional<float> fade_target{};

        bool operator==(const Prop&) const = default;
    };
    // A beam of light that joins a socket of one prop to a socket of another.
    struct Beam {
        // The row of `SceneRules::beams`.
        std::int32_t kind = 0;
        // An event ends a beam by its number, which several may share.
        std::int32_t number = 0;
        formats::SceneObjectId from;
        std::int32_t from_socket = 0;
        formats::SceneObjectId to;
        std::int32_t to_socket = 0;
        // Both ends are this many world units above their sockets.
        float raised_by = 0;

        bool operator==(const Beam&) const = default;
    };
    // A lock or a trap that waits for an attempt: what the first use of its record has left the record as.
    struct RolledTrap {
        // Of the trap table, counted from 0.
        std::size_t trap = 0;
        // 0 for a lock, otherwise the one effect that the trap has kept of those of its record.
        std::int32_t effect = 0;
        bool jammed = false;
        std::int32_t times_sprung = 0;

        bool operator==(const RolledTrap&) const = default;
    };
    // Who sets off an event.
    struct Occupant {
        // At half the actor's height, in world units from the origin of the level.
        formats::Vec3 position;
        // Empty for the player character.
        std::optional<formats::SceneObjectId> creature;

        bool operator==(const Occupant&) const = default;
    };
    // Whether a creature can be hurt from now on, as an event has set it.
    struct Vulnerability {
        formats::SceneObjectId creature;
        bool can_be_hurt = true;

        bool operator==(const Vulnerability&) const = default;
    };
    // An item put at the bone `GemBase` of a prop, or taken away from there.
    struct AttachedItem {
        formats::SceneObjectId prop;
        // 0 takes away what the prop holds.
        std::int32_t item = 0;
        // Nobody can pick it up.
        bool held = false;

        bool operator==(const AttachedItem&) const = default;
    };
    // An item that an event has placed over a prop, and that is still there.
    struct PlacedItem {
        // No two of them have the same. From 0 to 7.
        std::int32_t slot = 0;
        std::int32_t item = 0;
        formats::SceneObjectId prop;
        // From the prop to the item, in world units.
        formats::Vec3 offset;
        float heading = 0;
        // Whether anybody can pick it up.
        bool usable = true;

        bool operator==(const PlacedItem&) const = default;
    };
    // A man of the chess puzzle, who goes to and fro over the four squares of his row.
    struct Chessman {
        // 1 or -1.
        std::int32_t direction = 1;
        // Counted from 0. -1 before his first move.
        std::int32_t square = -1;

        bool operator==(const Chessman&) const = default;
    };
    // One creature that an event asks for at a spot.
    struct NewCreature {
        // Bit of `spawn_flags`: the creature is spawned there even where there is no room for it.
        static constexpr std::uint32_t forced_position = 0x80;

        // Of the table of monsters. Nothing is spawned for a number that the table does not have.
        std::int32_t monster = 0;
        // A level of the segment, or `formats::SceneBounds::terrain`.
        std::int32_t level = formats::SceneBounds::terrain;
        // The feet, in world units from the origin of the level.
        formats::Vec3 position;
        float heading = 0;
        // The room that it needs around the spot, in world units.
        float radius = 0;
        // See `level::SpawnFlag`, and `forced_position`.
        std::uint32_t spawn_flags = 0;
        bool snaps_to_ground = false;
        // The sound effect that is heard when it comes. None for 0 and below.
        std::int32_t sound = 0;

        bool operator==(const NewCreature&) const = default;
    };
    // Spawns creatures at a spot, one after the other, each once nobody is in an area: see `simulation::Simulation`.
    struct Spawner {
        NewCreature next;
        // The number of the area.
        std::int32_t area = 0;
        // The kind of the effect that comes before each creature, -1 for none. It starts from the prop, or from the
        // spot when `prop` is 0, and goes up by `effect_height`.
        std::int32_t effect = -1;
        // The sound effect that goes with it. None for 0 and below.
        std::int32_t effect_sound = 0;
        formats::SceneObjectId prop;
        float effect_height = 0;
        // The seconds from the effect to the creature, and from there to the next effect.
        float delay = 0;
        float pause = 0;
        // With `counts`, the flag that is set once all of its creatures are dead. Without, it only runs while the flag
        // is set. 0 for none.
        std::int32_t flag = 0;
        // The most of its creatures that live at a time, 0 for any number. With `counts`, also the number that it
        // spawns. Without `counts` and a flag, it spawns as many as the largest group of the monster.
        std::int32_t limit = 0;
        bool counts = false;

        float seconds_left = 0;
        // The effect has been shown, and its creature is due.
        bool effect_shown = false;
        std::int32_t spawned = 0;
        // How many are left of the group. Empty until the group begins.
        std::optional<std::int32_t> left_in_group{};
        // The numbers of its creatures that may still live: see `LevelState::Spawned`.
        std::vector<std::uint32_t> living;

        bool operator==(const Spawner&) const = default;
    };
    // An event that resumes once time has passed or a door has finished moving.
    struct Waiting {
        // The index of its trigger, and the index in its event of the instruction it waits at.
        std::size_t trigger = 0;
        std::size_t at = 0;
        // Empty for an event that nobody set off.
        std::optional<Occupant> actor;
        float seconds_left = 0;
        // What a door instruction waits for.
        std::optional<formats::SceneObjectId> door;
        // For a door that keeps moving: the event waits until this flag is clear.
        std::optional<std::int32_t> awaited_flag = {};

        bool operator==(const Waiting&) const = default;
    };

    std::size_t number = 0;
    std::vector<Trigger> triggers;
    std::vector<Area> areas;
    std::vector<Switch> switches;
    // The numbers of finished specials, and of traps that have been dealt with.
    std::vector<std::int32_t> specials;
    std::vector<std::size_t> traps;
    std::vector<RolledTrap> rolled_traps;
    std::vector<Prop> props;
    std::vector<Beam> beams;
    std::vector<Waiting> waiting;
    // Creatures that events have woken on levels that nobody has visited since.
    std::vector<formats::SceneObjectId> woken;
    // The same for creatures that events have made invulnerable, or vulnerable again, in order.
    std::vector<Vulnerability> vulnerabilities;
    std::vector<AttachedItem> attached;
    std::vector<PlacedItem> placed_items;
    std::array<Chessman, 4> chessmen{};
    // Whether the game makes random encounters in the segment. Empty while the setting of the segment holds.
    std::optional<bool> encounters_on;
    std::vector<GivenEncounterTable> encounter_tables;
    std::vector<Spawner> spawners;
    // Nothing gives hit points back, and no cure works on a player character.
    bool stops_healing = false;
    // The levels that the player has visited.
    std::vector<LevelState> levels;

    bool operator==(const SegmentState&) const = default;
};

} // namespace odl::data
