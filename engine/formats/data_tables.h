#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// A D6*.DAT table of fixed-size records numbered from 1. Record 0 only holds the count.
class RecordTable {
public:
    static RecordTable parse(std::span<const std::byte> data, std::size_t record_size);

    std::size_t count() const { return count_; }
    std::size_t record_size() const { return record_size_; }
    std::span<const std::byte> record(std::size_t number) const;

private:
    std::vector<std::byte> data_;
    std::size_t record_size_ = 0;
    std::size_t count_ = 0;
};

// Count, sides and base of a roll: base plus count rolls of 1..sides.
struct Dice {
    // When count, sides and base are all at most this, a roll is fast and its sum fits in 32 bits.
    static constexpr std::uint32_t max_value = 0x7FFF;

    std::uint32_t count = 0;
    std::uint32_t sides = 0;
    std::uint32_t base = 0;

    bool operator==(const Dice&) const = default;
};

// D6NPC.DAT. The record number is the NPC number scripts use.
struct NpcRecord {
    static constexpr std::size_t size = 36;

    std::string name;
    std::uint32_t gold = 0;
    // D6TREAS.DAT records that fill the shop, 0 for none.
    std::array<std::uint16_t, 2> stock_treasures{};
    std::int16_t stock_capacity = 0;

    static NpcRecord parse(std::span<const std::byte> record);
};

// D6TRLIST.DAT: a named pool of item numbers.
struct TreasureListRecord {
    static constexpr std::size_t size = 60;
    static constexpr std::size_t slot_count = 20;

    struct Range {
        std::uint16_t first = 0;
        std::uint16_t last = 0;
    };

    std::string name;
    std::array<std::uint16_t, slot_count> slots{};

    // How shops read the slots: item numbers up to the first empty slot.
    std::vector<std::uint16_t> stock() const;
    // How drops read the slots: in pairs, each a range of consecutive item numbers.
    std::vector<Range> ranges() const;

    static TreasureListRecord parse(std::span<const std::byte> record);
};

// D6TREAS.DAT: what a creature, container or shop yields.
struct TreasureRecord {
    static constexpr std::size_t size = 200;
    static constexpr std::size_t entry_count = 10;

    enum : std::uint16_t { Empty = 0, Gold = 1, Item = 2, List = 3, Experience = 4 };

    struct Entry {
        std::uint16_t kind = Empty;
        std::uint16_t chance = 0;
        // Gold and Item roll an item number, Experience an amount.
        Dice roll;
        // `List`: D6TRLIST.DAT record numbers. An empty entry repeats the previous one.
        std::array<std::uint32_t, 3> lists{};
        // List: percentages for the first two lists. The third takes the rest.
        std::array<std::uint16_t, 2> list_weights{};
    };

    std::array<Entry, entry_count> entries;

    static TreasureRecord parse(std::span<const std::byte> record);
};

// D6MONS.DAT. The fields of a record that the game reads, except three that are 0 for every creature in this game.
struct MonsterRecord {
    static constexpr std::size_t size = 340;
    static constexpr std::size_t damage_types = 6;
    static constexpr std::size_t magic_kinds = 6;

    struct Gear {
        std::uint8_t placement = 0;
        std::uint8_t chance = 0;
        std::uint16_t item = 0;
    };

    // A spell cast with a `chance` in percent at a target within `range` world units.
    struct NearSpell {
        std::uint16_t spell = 0;
        std::uint32_t range = 0;
        std::int8_t chance = 0;
    };

    // Chances in percent for the creature's next action in a fight.
    struct Chances {
        // 0 for a creature that never attacks.
        std::int8_t strike = 0;
        // Casts one of `spells`.
        std::int8_t cast = 0;
        std::int8_t leap = 0;
        std::int8_t steal = 0;
        std::int8_t raise_shield = 0;
        std::int8_t step_aside = 0;
        std::int8_t step_back = 0;
        // With `LandsAndFlies`: the chance to take off, and to stay airborne.
        std::int8_t fly = 0;
    };

    enum Flag : std::uint32_t {
        NeverRuns = 0x08,
        // Neither collides with anything nor can be collided with.
        Passable = 0x20,
        // Starts hidden: the game does not draw it until something shows it.
        Hidden = 0x40,
        StartsAirborne = 0x100,
        Mount = 0x200,
        // Stays in the water.
        Swims = 0x800,
        // Goes both in the water and out of it.
        Amphibious = 0x2000,
        PushesNobody = 0x4000,
        // Chases the player from any distance, without having seen it.
        Hunts = 0x8000,
        Raft = 0x10000,
        LandsAndFlies = 0x20000,
        // Keeps its flying height while it has a target.
        StaysHigh = 0x40000,
        // Can wait under the ground where a record that places it asks for that.
        HidesUnderground = 0x80000,
        // Not scaled with the difficulty setting.
        Unscaled = 0x100000,
        // Not despawned when the player is far away.
        Stays = 0x400000,
        // No creature targets it.
        Bystander = 0x800000,
    };

    std::string name;
    // 0 to 15, named by strings 1600 to 1615 of D6STRING.DAT.
    std::uint16_t type = 0;
    // Record in D6NPC.DAT and script number, 0 for none.
    std::uint16_t npc = 0;
    std::uint16_t gender = 0;
    std::uint16_t race = 0;
    // Each unit of weight, up to 200, reduces knockback by 0.08%.
    std::int16_t weight = 0;
    std::array<std::uint16_t, 6> attributes{};
    // Resistances in percent to magic, fire, petrification, poison, ice and gas, in the same order as an item's six.
    std::array<std::uint16_t, damage_types> resistances{};
    // The dice count is also the creature's level.
    Dice hit_points;
    // `attack` is its value in the roll for its own attack or shot. `defences` are its values against the two rolls
    // of an attack on it.
    std::int16_t attack = 0;
    std::array<std::int16_t, 2> defences{};
    // The blood effect shown when it is hit: values 0, 1 and 2 give effect kinds 107, 108 and 112, other values none.
    std::uint16_t blood = 0;
    // Height above the ground while flying, in world units. A value below 1 means 1536.
    std::int16_t flying_height = 0;
    std::array<NearSpell, 2> near_spells{};
    std::uint32_t experience = 0;
    // Above 0, it only targets a player character whose progress in this quest is 1.
    std::uint16_t quest = 0;
    // D6TREAS.DAT records, 0 for none.
    std::array<std::int16_t, 2> treasures{};
    // The collision cylinder, in world units. `radius` and `height` are used when the radius is not 0 and the height
    // is above 0: see `simulation::body_of`. A radius below 0 means no cylinder.
    std::int16_t height = 0;
    std::int32_t radius = 0;
    // 0 for a creature that does not move.
    std::uint32_t speed = 0;
    // An index in the body table, which the game builds in code.
    std::int16_t body_type = 0;
    std::vector<Gear> gear;
    // Its spell power per kind of magic: casting a spell subtracts the spell's level from its kind's value.
    std::array<std::uint16_t, magic_kinds> magic{};
    // Spell numbers.
    std::vector<std::uint8_t> spells;
    Chances chances;
    // Added to the wait after a strike, a shot or a spell, in milliseconds.
    std::uint32_t delay = 0;
    std::uint32_t flags = 0;
    // How many come at once.
    Dice group;
    // Chance in percent that one of `companions` comes along: records of this table, 0 for none.
    std::int16_t companion_chance = 0;
    std::array<std::int16_t, 2> companions{};
    // D6MONSND.DAT record.
    std::int16_t sound_set = 0;

    static MonsterRecord parse(std::span<const std::byte> record);
};

// D6MONSND.DAT: the sounds of one kind of monster, as numbers from MONSOUND.DAT.
struct MonsterSoundRecord {
    static constexpr std::size_t size = 184;
    static constexpr std::size_t group_count = 16;

    struct Group {
        // In seconds.
        std::uint8_t cooldown = 0;
        std::vector<std::uint16_t> sounds;
    };

    std::string name;
    std::array<Group, group_count> groups;

    static MonsterSoundRecord parse(std::span<const std::byte> record);
};

// D6PROP.DAT: one kind of prop.
struct PropRecord {
    static constexpr std::size_t size = 64;

    enum Flag : std::uint32_t {
        // A switch, a lock, a lever or a door: using it switches it.
        Worked = 0x01,
        // `radius` and `height` are the prop's; 512 each without it.
        Sized = 0x02,
        Usable = 0x04,
        // Its collision box reaches 1024 units further down.
        Deep = 0x08,
        // Opens to drop its treasure, once.
        Container = 0x10,
        // Set down on the ground when it is put in the open.
        Grounded = 0x20,
        NoShadow = 0x40,
        // The prop has its own path map, for creatures that walk on it.
        HasPathMap = 0x80,
        // Its collision box reaches 4096 units further down.
        Deeper = 0x100,
        // The blocked cells of its path map are widened.
        WidePathMap = 0x200,
        // Creatures collide with a cylinder round it, and with its triangles without it.
        Round = 0x800,
        Ladder = 0x1000,
        // Breaks when a player character strikes it: it turns on, as its second model.
        Breakable = 0x4000,
        Fountain = 0x8000,
        // Starts switched off: the game does not draw the prop until something switches it on.
        // An emitter that it has emits all the same.
        StartsOff = 0x40000,
        // Nothing collides with it.
        Passable = 0x80000,
        // Made without animations.
        Still = 0x200000,
        // Not in the way of a door that moves.
        ClearOfDoors = 0x400000,
        // Its state is kept when its part of the world is unloaded, and in a saved game.
        KeepsState = 0x800000,
        MoonBridge = 0x1000000,
        // Creatures may be spawned within its bounds.
        HoldsCreatures = 0x8000000,
    };

    std::string name;
    // Numbers of the model table. A second model above 0 takes the place of the first once the
    // prop is opened or broken.
    std::int16_t model = 0;
    std::int16_t second_model = 0;
    std::uint32_t flags = 0;
    // The collision cylinder, in world units. The cylinder is twice as tall as `height`.
    float radius = 0;
    float height = 0;
    // Above 0, how it breaks: 1 with effect 113 and a sound, 2 with the sound alone.
    std::int16_t breaking = 0;
    // A MONSOUND.DAT number, 0 for none: played when the prop opens or is switched. With a
    // `sound_range` above 0 it plays all the time and is heard that far, in world units.
    std::int16_t sound = 0;
    std::int32_t sound_range = 0;
    // Above 0, the prop's emitter: a number of the game's table of emitters.
    std::int16_t emitter = 0;

    // How far over its position its middle is, in world units.
    float middle() const { return (flags & Sized) != 0 ? height : 512.0F; }

    static PropRecord parse(std::span<const std::byte> record);
};

} // namespace odl::formats
