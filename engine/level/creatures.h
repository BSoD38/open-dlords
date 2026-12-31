#pragma once

#include "engine/data/body_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/vec3.h"
#include "engine/level/gear.h"
#include "engine/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace odl::level {

// The spawn flags of a monster's placement record (1.5C `0049c220`): the first option of a level's record, or the
// spawn flags of an overworld record.
enum SpawnFlag : std::uint32_t {
    // Stays still until something wakes it. A hiding monster is dormant too.
    Dormant = 0x01,
    Dead = 0x02,
    // Stays at the record's position. Any other monster is put on the ground.
    KeepsPosition = 0x08,
    // Waits hidden under the ground, if its kind can. This applies where there is terrain. Elsewhere HidesIndoors is
    // needed as well.
    Hides = 0x10,
    // A hiding monster does not come out by itself when somebody is near.
    HidesUntilWoken = 0x20,
    HidesIndoors = 0x40,
};

// The ids of the actions that the engine itself requests.
namespace creature_action {
inline constexpr std::size_t stand = 0;
inline constexpr std::size_t walk = 1;
inline constexpr std::size_t run = 2;
inline constexpr std::size_t step_left = 3;
inline constexpr std::size_t step_right = 4;
inline constexpr std::size_t step_back = 5;
inline constexpr std::size_t jump = 6;
inline constexpr std::size_t land = 8;
inline constexpr std::size_t strike = 10;
inline constexpr std::size_t die = 12;
inline constexpr std::size_t stagger_medium = 11;
// Guarding: standing, then stepping left, right, back and forward with the guard up.
inline constexpr std::size_t guard = 13;
inline constexpr std::size_t guard_to_the_left = 42;
inline constexpr std::size_t guard_to_the_right = 43;
inline constexpr std::size_t guard_back = 44;
inline constexpr std::size_t guard_forward = 62;
// The walk near a target in combat, if the body type has an animation for that.
inline constexpr std::size_t combat_walk = 63;
// Is knocked onto its back by a hit, as only a few body types are.
inline constexpr std::size_t fall_down = 76;
// Gets up from the ground. A dormant character is awake when this action ends.
inline constexpr std::size_t get_up = 78;
inline constexpr std::size_t statue = 81;
inline constexpr std::size_t second_statue = 83;
// Drinks a potion or uses a crystal.
inline constexpr std::size_t use_item = 52;
// A player character bends over a prop and works at its lock or its trap.
inline constexpr std::size_t work_at_a_prop = 57;
// Goes through the air. Only the kinds that both walk and fly have it.
inline constexpr std::size_t fly = 88;
inline constexpr std::size_t swim = 99;
inline constexpr std::size_t wade = 100;
// A player character's stagger animations: `stagger_light` for a light hit, played over the current action, and
// `stagger_heavy` for a hard hit. `stagger_medium` is that of creatures too.
inline constexpr std::size_t stagger_light = 138;
inline constexpr std::size_t stagger_heavy = 139;
inline constexpr std::size_t land_hard = 153;
// Reaches for the gold of its target.
inline constexpr std::size_t steal = 166;
// A player character pulls itself up a ledge.
inline constexpr std::size_t climb = 29;
inline constexpr std::size_t climb_a_ladder = 80;
// A player character's moves of Athletics.
inline constexpr std::size_t hop_left = 128;
inline constexpr std::size_t hop_right = 129;
inline constexpr std::size_t roll_forward = 130;
inline constexpr std::size_t roll_left = 131;
inline constexpr std::size_t roll_right = 132;
inline constexpr std::size_t backflip = 133;
inline constexpr std::size_t fall = 158;
} // namespace creature_action

// A monster as the game makes it.
struct Creature {
    // `kind` is the record index in D6MONS.DAT, and `body_type` the index in the body table.
    std::uint16_t kind = 0;
    std::size_t body_type = 0;
    // In world units.
    formats::Vec3 position;
    // Heading in the game's units of angle. It is the only rotation the game takes from the record.
    float heading = 0;
    // How far it leans forward, in the same units. Only a player character under water does.
    float pitch = 0;
    // The world transform (model-to-world matrix) of its body: see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The game creates it but does not draw it: its kind is never visible.
    bool unseen = false;
    // It waits under the ground, unseen until it wakes.
    bool hides = false;
    // A hiding creature wakes when somebody is near.
    bool comes_out_by_itself = false;
    bool dead = false;
    bool dormant = false;
    // Its number among the creatures.
    std::uint32_t number = first_placed_creature;
    // Its object number in its level or the overworld, which events use to refer to it. Counted from 1, and 0 for a
    // creature that is not one of those objects.
    std::uint32_t object = 0;
    // Distinguishes characters that share one script, and selects the pose of a statue.
    std::uint32_t instance = 0;
    // The number of the action it starts with.
    std::size_t action = creature_action::stand;
    // Drawn mirrored, with left and right swapped. `transform` includes the mirroring.
    bool mirrored = false;
    // The id of the weapon item in its hand, 0 for none, and the weapon's reach in world units.
    std::uint16_t weapon = 0;
    float reach = 0;
    // The id of the bow or thrown weapon that it takes in its hand for a target out of reach, 0 for none.
    std::uint16_t ranged_weapon = 0;
    // The id of the melee weapon of its second hand, 0 for none.
    std::uint16_t second_weapon = 0;
    // The armour rating of its shield, 0 for none, and the socket of its body for a shield.
    int shield = 0;
    std::optional<std::uint8_t> shield_socket;
    // The items that it wears and holds, and the attachments drawn for them.
    std::vector<std::uint16_t> worn;
    std::vector<Attachment> gear;
    // The attachments that are not drawn: see `put_away_of`.
    std::vector<Attachment> put_away;
    // The texture swaps applied to its body: see `texture_swaps_of`.
    std::vector<data::TextureSwap> swaps;

    bool operator==(const Creature&) const = default;
};

struct Spawn {
    std::uint16_t monster = 0;
    // In world units.
    formats::Vec3 position;
    formats::Vec3 angles;
    std::uint32_t flags = 0;
    std::uint32_t number = first_placed_creature;
    // The second option of a level's record.
    std::uint32_t instance = 0;
    // See `Creature::object`.
    std::uint32_t object = 0;
};

// The world transform of a creature's body.
model::Matrix transform_of(const Creature& creature, const data::BodyTable& bodies);

// Returns where an object that the game puts at `place` comes to rest, in world units. Empty when the game leaves the
// object where it is.
using RestingPosition = std::function<std::optional<formats::Vec3>(const formats::Vec3& place)>;

// Empty when the monster is not in the table. With `gear`, the creature is mirrored as in the game and wears the gear
// of its record. The gear rolls are seeded per creature, so they are the same every time. The game rolls with its one
// global random generator.
std::optional<Creature> spawned(const Spawn& spawn, const formats::RecordTable& monsters,
                                const data::BodyTable& bodies, bool with_terrain,
                                const RestingPosition& resting_position,
                                const GearTables* gear = nullptr);

struct PlacedCreatures {
    std::vector<Creature> creatures;
    // The number of monsters skipped because the game's table does not have them.
    std::size_t refused = 0;
};

// The monsters of a level's object file, in world units relative to the level's origin, placed on the floors of
// `bsp`. `with_terrain` says whether the level's segment has terrain. The game numbers the monsters of a segment as
// it loads them, level by level: `first_number` is the number of this level's first monster.
PlacedCreatures placed_creatures(const formats::LevelObjects& objects, const formats::RecordTable& monsters,
                                 const data::BodyTable& bodies, const formats::LevelBsp& bsp, bool with_terrain,
                                 const GearTables* gear = nullptr,
                                 std::uint32_t first_number = first_placed_creature);

// A `RestingPosition` for the objects of a level, on its floors: see `resting_position`. It reads `bsp` on every
// call.
RestingPosition resting_position_in(const formats::LevelBsp& bsp);
RestingPosition resting_position_in(formats::LevelBsp&&) = delete;

} // namespace odl::level
