#include "engine/level/creatures.h"

#include "engine/level/floor.h"
#include "engine/level/props.h"
#include "engine/model/world_transform.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace odl::level {

using formats::MonsterRecord;

namespace {

// The body type of statues, and the instance values that select their poses.
constexpr std::int16_t statue_body_type = 35;
constexpr std::uint32_t statue_instance = 99;
constexpr std::uint32_t second_statue_instance = 98;

std::size_t first_action(const MonsterRecord& kind, std::uint32_t instance) {
    if (kind.body_type == statue_body_type && instance == statue_instance) {
        return creature_action::statue;
    }
    if (kind.body_type == statue_body_type && instance == second_statue_instance) {
        return creature_action::second_statue;
    }
    return creature_action::stand;
}

} // namespace

model::Matrix transform_of(const Creature& creature, const data::BodyTable& bodies) {
    const auto transform = model::world_transform(creature.position, {creature.pitch, creature.heading, 0.0F},
                                                  bodies.body_type(creature.body_type).model.scale);
    return creature.mirrored ? model::mirrored(transform) : transform;
}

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
    creature.body_type = kind.body_type < 0 ? 0 : static_cast<std::size_t>(kind.body_type);
    creature.position = spawn.position;
    creature.heading = spawn.angles.y;
    if ((spawn.flags & KeepsPosition) == 0) {
        creature.position = resting_position(creature.position).value_or(creature.position);
    }
    creature.number = spawn.number;
    creature.instance = spawn.instance;
    creature.object = spawn.object;
    creature.action = first_action(kind, spawn.instance);
    if (gear != nullptr) {
        creature.mirrored = mirrored(spawn.number, kind.body_type, gear->attachments);
        const auto roll = seeded_roll(spawn.number * 0x10001U + spawn.monster);
        creature.worn = rolled_gear(kind, roll);
        const auto& worn = creature.worn;
        creature.weapon = weapon_of(kind, worn, gear->items);
        creature.reach = weapon_reach(kind, worn, gear->items);
        creature.ranged_weapon = ranged_weapon_of(kind, worn, gear->items);
        creature.second_weapon = second_weapon_of(kind, worn, gear->items);
        creature.put_away = put_away_of(kind, creature.ranged_weapon, *gear);
        std::ranges::copy(script_attachments_of(kind, *gear), std::back_inserter(creature.put_away));
        creature.shield = shield_rating(worn, gear->items);
        creature.shield_socket = gear->attachments.rules(kind.body_type).shield;
        creature.gear = attachments_of(kind, worn, *gear);
        creature.swaps = texture_swaps_of(kind, spawn.monster, worn, *gear);
    }
    creature.transform = transform_of(creature, bodies);
    creature.hides = (spawn.flags & Hides) != 0 && ((spawn.flags & HidesIndoors) != 0 || with_terrain) &&
                     (kind.flags & MonsterRecord::HidesUnderground) != 0;
    creature.wakes_on_approach = creature.hides && (spawn.flags & HidesUntilWoken) == 0;
    creature.unseen = (kind.flags & MonsterRecord::Hidden) != 0;
    creature.dead = (spawn.flags & Dead) != 0;
    creature.dormant = creature.hides || (spawn.flags & Dormant) != 0;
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
    std::uint32_t object_number = 0;
    for (const auto& object : objects.objects) {
        ++object_number;
        if (object.kind != formats::LevelObjects::Kind::Monster) {
            continue;
        }
        const Spawn spawn{object.number, object.position,   object.angles, object.options[0],
                          number++,      object.options[1], object_number};
        if (auto creature = spawned(spawn, monsters, bodies, with_terrain, resting_position, gear)) {
            placed.creatures.push_back(std::move(*creature));
        } else {
            ++placed.refused;
        }
    }
    return placed;
}

} // namespace odl::level
