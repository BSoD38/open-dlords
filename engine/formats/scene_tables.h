#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// Scene table records are numbered from 1 in file order, except traps, which are numbered from 0.

// Every segment owns this many state flags. Nothing in the game data writes flag 0.
constexpr std::size_t scene_state_count = 256;
// Level slots of a segment are numbered from 1.
constexpr std::int16_t scene_max_level = 15;

// An object of a segment: a level slot and a record number of that level's .bol.
// Level 0 holds the objects placed on the terrain.
struct SceneObjectId {
    static constexpr std::uint32_t ids_per_level = 100000;

    std::uint32_t value = 0;

    // An id without a level part means the terrain in segment 0, and the first level in any other segment.
    static SceneObjectId in_segment(std::int32_t segment, std::uint32_t value) {
        return {segment != 0 && value < ids_per_level ? ids_per_level + value : value};
    }

    std::uint32_t level() const { return value / ids_per_level; }
    std::uint32_t record() const { return value % ids_per_level; }
    bool operator==(const SceneObjectId&) const = default;
};

enum class SceneRepeat : std::uint8_t {
    Always = 0,
    Once = 1,
    OncePerPartyMember = 2,
};

// D6BOUNnn.DAT: axis-aligned boxes that report who is inside them.
struct SceneBounds {
    static constexpr std::size_t record_size = 38;
    static constexpr std::size_t max_areas = 279;
    static constexpr std::int16_t terrain = -1;

    enum class Watch : std::uint8_t {
        PartyMember = 0,
        PlayerSlot = 1,         // creature slots 0 to 7
        Creature = 2,
        OtherCreature = 3,      // creature slots from 8 up
        NamedCreature = 4,
        CreatureUnfiltered = 5, // also counts creatures flagged 0x10000000
        WholeParty = 6,         // occupied only while every party member is inside
    };

    struct Area {
        // Without a trigger, this state flag follows whether the area is occupied.
        std::int16_t state = 0;
        // The box is relative to this level's origin, or to the world for terrain.
        std::int16_t level = terrain;
        // Above 0: the trigger run for the creatures inside the area.
        std::int16_t trigger = 0;
        bool active = false;
        SceneRepeat repeat = SceneRepeat::Always;
        Watch watch = Watch::PartyMember;
        Vec3 min; // world units
        Vec3 max;
        SceneObjectId creature; // for Watch::NamedCreature
    };

    std::vector<Area> areas;
    static SceneBounds parse(std::span<const std::byte> data);
};

// D6SPECnn.DAT: conditions the game keeps testing.
struct SceneSpecials {
    static constexpr std::size_t record_size = 26;
    static constexpr std::size_t max_specials = 127;

    enum class Kind : std::uint8_t {
        None = 0,
        TimeWindow = 1,    // values[0] and values[1] bound the clock
        CreaturesGone = 2, // every creature named in values is dead or absent
        PartyItem = 3,     // a party member carries item values[0]
    };

    struct Special {
        std::int16_t state = 0;
        std::int16_t level = 0; // not read by the game
        std::int16_t trigger = 0;
        Kind kind = Kind::None;
        bool active = false;
        bool once = false;
        std::array<std::uint32_t, 4> values{};
    };

    std::vector<Special> specials;
    static SceneSpecials parse(std::span<const std::byte> data);
};

// D6SWITnn.DAT: props the player switches on and off.
struct SceneSwitches {
    static constexpr std::size_t record_size = 21;
    static constexpr std::size_t max_switches = 254;

    enum Flag : std::uint8_t {
        Animated = 0x01,
        ConsumesKey = 0x02,
        GivesKeyBack = 0x04,   // to whoever switches it off
        HoldsKey = 0x08,       // the key item sits on the prop while the switch is on
        StaysUnlocked = 0x10,
        LockedBothWays = 0x20, // the key is needed to switch it off too
        LockStandsIn = 0x40,   // whoever has just dealt with the lock or trap of the prop needs no key
    };

    struct Switch {
        // Bit of `flags`: the prop turns on and off together with the switch.
        static constexpr std::uint8_t turns_prop = 0x01;

        SceneObjectId object;
        // The next switch of a ring that changes together, or 0.
        std::uint32_t next = 0;
        // 0 and up: the state flag that follows the switch. Below 0: the negated number of the trigger that it runs.
        std::int16_t target = 0;
        std::int16_t sound = 0;  // replaces the prop's own sound when not 0
        std::int16_t key = 0;    // item number, 0 for none
        bool level_part = false; // object names a part of a level instead of a prop
        std::uint8_t flags = 0;
        bool enabled = false;
        bool on = false;
        bool once = false;
        // Needs its key no more. Not read from the file, whose value the game ignores.
        bool unlocked = false;
    };

    std::vector<Switch> switches;
    static SceneSwitches parse(std::span<const std::byte> data);
};

// D6TRAPnn.DAT: the trap and the treasure of props that open.
struct SceneTraps {
    static constexpr std::size_t record_size = 36;
    static constexpr std::size_t max_traps = 255;
    static constexpr int effect_count = 14;

    struct Trap {
        SceneObjectId object;
        // One bit per effect. The game picks one of the set bits; effect 0 does nothing.
        std::uint32_t effects = 0;
        // Not yet dealt with.
        bool armed = false;
        std::int16_t treasure = 0; // D6TREAS.DAT record, 0 for none
        std::int16_t state = 0;    // above 0: the state flag set once the trap is dealt with
        std::int8_t level = 0;
        // True: the trap counts as dealt with after going off more than twice its level.
        bool wears_out = false;
        std::int8_t harmless_chance = 0; // percent
        std::int8_t ambush_chance = 0;   // percent, rolled only when the trap is harmless
        std::int16_t ambush_monster = 0;
        std::uint8_t flags = 0;
    };

    std::vector<Trap> traps;
    static SceneTraps parse(std::span<const std::byte> data);
};

// D6TRIGnn.DAT: calls of event scripts.
struct SceneTriggers {
    static constexpr std::size_t record_size = 184;
    static constexpr std::size_t max_triggers = 511;
    static constexpr std::size_t max_arguments = 32;

    enum class Condition : std::uint8_t {
        Always = 0,
        // For a trigger run by an area: runs only when a party member enters. For a trigger that follows a state
        // flag: runs only when the flag is set.
        Rising = 1,
        // For a trigger that follows a state flag: runs only when the flag is cleared.
        Falling = 2,
    };

    struct Trigger {
        std::string event;
        // The trigger runs when this state flag changes.
        std::int16_t state = 0;
        bool active = false;
        SceneRepeat repeat = SceneRepeat::Always;
        // The game replaces this with the count the event declares.
        std::uint8_t argument_count = 0;
        Condition condition = Condition::Always;
        // The game uses the last two as scratch space of door events.
        std::array<std::int32_t, max_arguments> arguments{};
    };

    std::vector<Trigger> triggers;
    static SceneTriggers parse(std::span<const std::byte> data);
};

} // namespace odl::formats
