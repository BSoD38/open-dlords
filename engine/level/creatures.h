#pragma once

#include "engine/data/body_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/vec3.h"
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
    Dead = 0x02,
    // Stays where the record has it. Any other monster is set down on the ground.
    KeepsItsPlace = 0x08,
    // Waits unseen under the ground, if its kind can: where there is terrain, and elsewhere
    // with HidesIndoors as well.
    Hides = 0x10,
    HidesIndoors = 0x40,
};

// A monster as the game makes it.
struct Creature {
    // Its record of D6MONS.DAT and the body it is drawn as, a number of the table of bodies.
    std::uint16_t kind = 0;
    std::size_t body = 0;
    // In world units.
    formats::Vec3 position;
    // The way it faces, in the game's units of angle: the one turn the game takes from the record.
    float heading = 0;
    // From the axes of the body's file to where it stands: see `model::placement`.
    model::Matrix placement = model::identity;
    // The game makes it and does not draw it: of a kind that is never seen, or one that hides.
    bool unseen = false;
    bool dead = false;

    bool operator==(const Creature&) const = default;
};

struct Spawn {
    std::uint16_t monster = 0;
    // In world units.
    formats::Vec3 position;
    formats::Vec3 angles;
    std::uint32_t flags = 0;
};

// Where a thing that the game sets down at a place comes to rest, in world units. Nothing where
// the game leaves the thing as it is.
using RestingPlace = std::function<std::optional<formats::Vec3>(const formats::Vec3& place)>;

// Nothing for a monster that the table does not have.
std::optional<Creature> spawned(const Spawn& spawn, const formats::RecordTable& monsters,
                                const data::BodyTable& bodies, bool with_terrain, const RestingPlace& resting_place);

struct PlacedCreatures {
    std::vector<Creature> creatures;
    // Monsters that the game's table does not have.
    std::size_t refused = 0;
};

// The monsters of a level's object file, in world units from the level's origin, set down on the
// floors of `bsp`. `with_terrain` says whether the level is of a segment that has terrain.
PlacedCreatures placed_creatures(const formats::LevelObjects& objects, const formats::RecordTable& monsters,
                                 const data::BodyTable& bodies, const formats::LevelBsp& bsp, bool with_terrain);

// For the things of a level, on its floors: see `resting_place`. It reads the level whenever it
// is asked.
RestingPlace resting_place_in(const formats::LevelBsp& bsp);
RestingPlace resting_place_in(formats::LevelBsp&&) = delete;

} // namespace odl::level
