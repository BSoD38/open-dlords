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

// What the record that places a monster asks of the game as it makes the monster (1.5C
// `0049c220`): the first option of a level's record, the spawn flags of the overworld's.
enum SpawnFlag : std::uint32_t {
    // Stands where it is until something wakes it, as does one that hides.
    Dormant = 0x01,
    Dead = 0x02,
    // Stays where the record has it. Any other monster is set down on the ground.
    KeepsPosition = 0x08,
    // Waits unseen under the ground, if its kind can: where there is terrain, and elsewhere
    // with HidesIndoors as well.
    Hides = 0x10,
    // One that hides does not come out by itself when somebody is near.
    HidesUntilWoken = 0x20,
    HidesIndoors = 0x40,
};

// The numbers of the actions that the engine itself asks for.
namespace creature_action {
inline constexpr std::size_t stand = 0;
inline constexpr std::size_t walk = 1;
inline constexpr std::size_t run = 2;
inline constexpr std::size_t step_right = 3;
inline constexpr std::size_t step_left = 4;
inline constexpr std::size_t step_back = 5;
inline constexpr std::size_t jump = 6;
inline constexpr std::size_t land = 8;
inline constexpr std::size_t strike = 10;
inline constexpr std::size_t die = 12;
inline constexpr std::size_t flinch = 11;
// Holds its guard up where it stands, and behind it steps to the right, to the left and back, and goes on.
inline constexpr std::size_t guard = 13;
inline constexpr std::size_t guard_to_the_right = 42;
inline constexpr std::size_t guard_to_the_left = 43;
inline constexpr std::size_t guard_back = 44;
inline constexpr std::size_t guard_forward = 62;
// Advances on somebody whom it is about to fight, if its body has an animation for that.
inline constexpr std::size_t stalk = 63;
// Is thrown on its back by a blow, as a few bodies are.
inline constexpr std::size_t fall_down = 76;
// Gets up from the ground: a dormant character that does so is awake at the end of it.
inline constexpr std::size_t get_up = 78;
// The poses of statues.
inline constexpr std::size_t statue = 81;
inline constexpr std::size_t second_statue = 83;
inline constexpr std::size_t swim = 99;
inline constexpr std::size_t wade = 100;
// How a member takes a light blow, over what it does, and a hard one.
inline constexpr std::size_t wince = 138;
inline constexpr std::size_t stagger = 139;
inline constexpr std::size_t land_hard = 153;
inline constexpr std::size_t fall = 158;
} // namespace creature_action

// A monster as the game makes it.
struct Creature {
    // Its record of D6MONS.DAT and the body it is drawn as, a number of the table of bodies.
    std::uint16_t kind = 0;
    std::size_t body = 0;
    // In world units.
    formats::Vec3 position;
    // Its heading, in the game's units of angle: the one rotation the game takes from the record.
    float heading = 0;
    // The world transform (model-to-world matrix) of its body: see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The game makes it and does not draw it: it is of a kind that is never seen.
    bool unseen = false;
    // It waits under the ground, unseen until it wakes.
    bool hides = false;
    // One that hides wakes when somebody is near.
    bool comes_out_by_itself = false;
    bool dead = false;
    bool dormant = false;
    // Its number among the creatures.
    std::uint32_t number = first_placed_creature;
    // Its number among the objects of its level or of the overworld, by which events name it:
    // counted from 1, and 0 for a creature that is none of them.
    std::uint32_t object = 0;
    // Tells apart the characters of one script, and the poses of statues.
    std::uint32_t instance = 0;
    // The number of the action it starts with.
    std::size_t action = creature_action::stand;
    // Drawn mirrored, its left and its right swapped, which `transform` then includes.
    bool mirrored = false;
    // The item that it fights with, 0 for none, and how far that reaches, in world units.
    std::uint16_t weapon = 0;
    float reach = 0;
    // The rating of the shield that it holds, 0 for none, and the socket of its body for one.
    int shield = 0;
    std::optional<std::uint8_t> shield_socket;
    // The items that it wears and holds, and the attachments drawn for them.
    std::vector<std::uint16_t> worn;
    std::vector<Attachment> gear;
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
};

// The world transform of a creature's body.
model::Matrix transform_of(const Creature& creature, const data::BodyTable& bodies);

// The position at which an object that the game sets down at a point comes to rest, in world
// units. Nothing where the game leaves the object as it is.
using RestingPosition = std::function<std::optional<formats::Vec3>(const formats::Vec3& place)>;

// Nothing for a monster that the table does not have. With `gear` the creature is mirrored as
// the game has it and wears what its record gives it, by rolls of its own that are the same
// each time: the game rolls with the one generator it has for everything.
std::optional<Creature> spawned(const Spawn& spawn, const formats::RecordTable& monsters,
                                const data::BodyTable& bodies, bool with_terrain,
                                const RestingPosition& resting_position,
                                const GearTables* gear = nullptr);

struct PlacedCreatures {
    std::vector<Creature> creatures;
    // Monsters that the game's table does not have.
    std::size_t refused = 0;
};

// The monsters of a level's object file, in world units relative to the level's origin, set
// down on the floors of `bsp`. `with_terrain` says whether the level is of a segment that has
// terrain. The game numbers the monsters of a segment as it loads them, one level after
// another: `first_number` is that of the level's first.
PlacedCreatures placed_creatures(const formats::LevelObjects& objects, const formats::RecordTable& monsters,
                                 const data::BodyTable& bodies, const formats::LevelBsp& bsp, bool with_terrain,
                                 const GearTables* gear = nullptr,
                                 std::uint32_t first_number = first_placed_creature);

// For the objects of a level, on its floors: see `resting_position`. It reads `bsp` on every call.
RestingPosition resting_position_in(const formats::LevelBsp& bsp);
RestingPosition resting_position_in(formats::LevelBsp&&) = delete;

} // namespace odl::level
