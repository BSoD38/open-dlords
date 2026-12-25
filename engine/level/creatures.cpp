#include "engine/level/creatures.h"

#include "engine/level/floor.h"
#include "engine/level/props.h"
#include "engine/model/world_transform.h"

namespace odl::level {

using formats::MonsterRecord;

std::optional<Creature> spawned(const Spawn& spawn, const formats::RecordTable& monsters,
                                const data::BodyTable& bodies, bool with_terrain,
                                const RestingPosition& resting_position,
                                const GearTables* gear) {
    if (spawn.monster == 0 || spawn.monster > monsters.count()) {
        return std::nullopt;
    }
    const auto kind = MonsterRecord::parse(monsters.record(spawn.monster));
    Creature creature;
    creature.kind = spawn.monster;
    creature.body = kind.body < 0 ? 0 : static_cast<std::size_t>(kind.body);
    creature.position = spawn.position;
    creature.heading = spawn.angles.y;
    if ((spawn.flags & KeepsPosition) == 0) {
        creature.position = resting_position(creature.position).value_or(creature.position);
    }
    creature.transform = model::world_transform(creature.position, {0.0F, creature.heading, 0.0F},
                                                bodies.body(creature.body).model.scale);
    creature.number = spawn.number;
    if (gear != nullptr) {
        creature.mirrored = mirrored(spawn.number, kind.body, gear->attachments);
        if (creature.mirrored) {
            creature.transform = model::mirrored(creature.transform);
        }
        const auto roll = seeded_roll(spawn.number * 0x10001U + spawn.monster);
        const auto worn = rolled_gear(kind, roll);
        creature.gear = attachments_of(kind, worn, *gear);
        creature.swaps = texture_swaps_of(kind, spawn.monster, worn, *gear);
    }
    const bool hides = (spawn.flags & Hides) != 0 && ((spawn.flags & HidesIndoors) != 0 || with_terrain) &&
                       (kind.flags & MonsterRecord::HidesInTheGround) != 0;
    creature.unseen = hides || (kind.flags & MonsterRecord::Hidden) != 0;
    creature.dead = (spawn.flags & Dead) != 0;
    return creature;
}

RestingPosition resting_position_in(const formats::LevelBsp& bsp) {
    return [&bsp](const formats::Vec3& place) -> std::optional<formats::Vec3> {
        constexpr float units = world_units_per_level_unit;
        const auto rest = resting_position(bsp, {place.x / units, place.y / units, place.z / units});
        return rest ? std::optional(formats::Vec3{rest->x * units, rest->y * units, rest->z * units}) : std::nullopt;
    };
}

PlacedCreatures placed_creatures(const formats::LevelObjects& objects, const formats::RecordTable& monsters,
                                 const data::BodyTable& bodies, const formats::LevelBsp& bsp, bool with_terrain,
                                 const GearTables* gear, std::uint32_t first_number) {
    const auto resting_position = resting_position_in(bsp);
    PlacedCreatures placed;
    std::uint32_t number = first_number;
    for (const auto& object : objects.objects) {
        if (object.kind != formats::LevelObjects::Kind::Monster) {
            continue;
        }
        const Spawn spawn{object.number, object.position, object.angles, object.options[0], number++};
        if (const auto creature = spawned(spawn, monsters, bodies, with_terrain, resting_position, gear)) {
            placed.creatures.push_back(*creature);
        } else {
            ++placed.refused;
        }
    }
    return placed;
}

} // namespace odl::level
