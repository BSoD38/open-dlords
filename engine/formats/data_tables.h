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
    // With none of the three above this, a roll is quick to make and its sum fits 32 bits.
    static constexpr std::uint32_t most = 0x7FFF;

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

    // The reading used for shop stock: item numbers up to the first empty slot.
    std::vector<std::uint16_t> stock() const;
    // The reading used for drops: slot pairs, each a run of consecutive item numbers.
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
        // List: D6TRLIST.DAT records. An empty one repeats the one before it.
        std::array<std::uint32_t, 3> lists{};
        // List: percentages for the first two lists. The third takes the rest.
        std::array<std::uint16_t, 2> list_weights{};
    };

    std::array<Entry, entry_count> entries;

    static TreasureRecord parse(std::span<const std::byte> record);
};

// D6MONS.DAT. Fields whose meaning is not established are left out.
struct MonsterRecord {
    static constexpr std::size_t size = 340;

    struct Gear {
        std::uint8_t placement = 0;
        std::uint8_t chance = 0;
        std::uint16_t item = 0;
    };

    enum Flag : std::uint32_t {
        NeverRuns = 0x08,
        // Collides with nothing, and nothing with it.
        Passable = 0x20,
        // Starts hidden: the game does not draw it until something shows it.
        Hidden = 0x40,
        // Stays in the water.
        Swims = 0x800,
        // Goes both in the water and out of it.
        Amphibious = 0x2000,
        // Goes after the party from anywhere, without having seen it.
        Hunts = 0x8000,
        // Can wait under the ground where a record that places it asks for that.
        HidesInTheGround = 0x80000,
    };

    std::string name;
    std::uint16_t type = 0;
    // Record in D6NPC.DAT and script number, 0 for none.
    std::uint16_t npc = 0;
    std::uint16_t gender = 0;
    std::uint16_t race = 0;
    std::array<std::uint16_t, 6> attributes{};
    Dice hit_points;
    std::uint32_t experience = 0;
    // D6TREAS.DAT records, 0 for none.
    std::array<std::int16_t, 2> treasures{};
    // The cylinder that it collides by, in world units, where the radius is not 0 and the height
    // is above 0: see `level::body_of`. A radius below 0 stands for none.
    std::int16_t height = 0;
    std::int32_t radius = 0;
    // 0 for one that stays where it is.
    std::uint32_t speed = 0;
    // What it is drawn as: a number in the table of bodies that the game builds in code.
    std::int16_t body = 0;
    std::vector<Gear> gear;
    std::uint32_t flags = 0;
    // D6MONSND.DAT record.
    std::int16_t sound_set = 0;

    static MonsterRecord parse(std::span<const std::byte> record);
};

// D6MONSND.DAT: the sounds of one kind of monster, as numbers from MONSOUND.DAT.
struct MonsterSoundRecord {
    static constexpr std::size_t size = 184;
    static constexpr std::size_t group_count = 16;

    struct Group {
        std::uint8_t parameter = 0;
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
        // `radius` and `height` are the prop's; 512 each without it.
        Sized = 0x02,
        // Opens to drop its treasure, once.
        Container = 0x10,
        // Set down on the ground when it is put in the open.
        Grounded = 0x20,
        // Creatures collide with a cylinder round it, and with its triangles without it.
        Round = 0x800,
        // Breaks when a member of the party strikes it: it turns on, as its second model.
        Breakable = 0x4000,
        // Starts switched off: the game does not draw the prop until something switches it on.
        // An emitter that it has emits all the same.
        StartsOff = 0x40000,
        // Nothing collides with it.
        Passable = 0x80000,
    };

    std::string name;
    // Numbers of the model table. A second model above 0 takes the place of the first once the
    // prop is opened or broken.
    std::int16_t model = 0;
    std::int16_t second_model = 0;
    std::uint32_t flags = 0;
    // The cylinder that it collides by, in world units, which is twice as high as `height`.
    float radius = 0;
    float height = 0;
    // Above 0, the prop's emitter: a number of the game's table of emitters.
    std::int16_t emitter = 0;

    static PropRecord parse(std::span<const std::byte> record);
};

} // namespace odl::formats
