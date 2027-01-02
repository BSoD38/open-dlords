#include "engine/terrain/scenery.h"

#include "engine/level/items.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/model/world_transform.h"
#include "engine/terrain/ground.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace odl::terrain {

namespace {

using formats::Terrain;

constexpr std::int32_t last_point = static_cast<std::int32_t>(Terrain::blocks_per_side * Terrain::cells_per_block) - 1;
// The default radius and height, for a kind that does not give its own.
constexpr float unsized = 512.0F;
// A large bush. The game builds its bounding sphere from its kind's radius and height.
constexpr std::uint16_t wide_bush = 17;
// The kinds that `Rules::tree_widening` applies to, in ascending order.
constexpr std::array<std::int16_t, 13> widening_trees{16, 18, 21, 22, 23, 60, 65, 66, 67, 68, 70, 73, 74};

// The area that `Rules::has_halved_area` applies to.
bool halved(const formats::Vec3& position) {
    return position.x >= 836608.0F && position.x <= 844800.0F && position.z >= 1548288.0F &&
           position.z <= 1559552.0F;
}

std::int32_t point_at(float along) {
    return static_cast<std::int32_t>(
        std::clamp(std::trunc(along / Terrain::cell_size), 0.0F, static_cast<float>(last_point)));
}

struct Corner {
    float x = 0;
    float z = 0;
};

Corner corner_of(std::size_t block) {
    return {static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size,
            static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size};
}

bool inside(const formats::Vec3& position, const Corner& corner) {
    const auto along = [](float place, float from) { return place >= from && place < from + Terrain::block_size; };
    return along(position.x, corner.x) && along(position.z, corner.z);
}

// Empty for a position outside the overworld.
std::optional<std::size_t> block_at(const formats::Vec3& position) {
    for (std::size_t block = 0; block < Terrain::block_count; ++block) {
        if (inside(position, corner_of(block))) {
            return block;
        }
    }
    return std::nullopt;
}

bool made(const formats::TerrainPlacement& placement) {
    using formats::TerrainPlacement;
    return (placement.flags & TerrainPlacement::Present) != 0 && (placement.flags & TerrainPlacement::Gone) == 0;
}

// Sets the bounding sphere that the game gives an object, and its share of the daylight.
// `unmeasured` is the radius for an object without vertices.
void measure(SceneryProp& thing, const std::vector<formats::Vec3>& bounds_vertices, float unmeasured,
             const ShadeAt& shade_at, const formats::TerrainGrid& grid, const Corner& corner) {
    if (const auto sphere = level::bounding_sphere_of(bounds_vertices, thing.transform)) {
        thing.centre = {sphere->centre.x * level::world_units_per_level_unit,
                        sphere->centre.y * level::world_units_per_level_unit,
                        sphere->centre.z * level::world_units_per_level_unit};
        thing.radius = sphere->radius * level::world_units_per_level_unit;
    } else {
        thing.centre = thing.position;
        thing.radius = unmeasured;
    }
    thing.shade = shade_under(shade_at, thing.centre.x, thing.centre.z);
    thing.ground = height_at(grid, thing.centre.x - corner.x, thing.centre.z - corner.z);
}

struct Asked {
    std::int32_t number = 0;
    formats::Vec3 position;
    formats::Vec3 angles;
    float scale = 1;
    float widening = 1;
    // See `level::PropSound::object`.
    std::uint32_t object = 0;
};

// What the game's prop creation routine does with an overworld prop (1.5C `0050e7e0`).
void make(Scenery& scenery, const Asked& asked, const Corner& corner, const formats::TerrainGrid& grid,
          const SceneryTables& tables, const ShadeAt& shade_at) {
    if (asked.number <= 0 || static_cast<std::size_t>(asked.number) > tables.kinds.count()) {
        ++scenery.refused;
        return;
    }
    const auto number = static_cast<std::uint16_t>(asked.number);
    const auto kind = formats::PropRecord::parse(tables.kinds.record(number));
    if (kind.model <= 0) {
        ++scenery.without_model;
        return;
    }
    const auto model = static_cast<std::size_t>(kind.model);
    if (model >= tables.models.models.size() || tables.models.models[model].file.empty()) {
        ++scenery.refused;
        return;
    }
    SceneryProp prop;
    prop.kind = number;
    prop.model = model;
    prop.second_model = level::second_model_of(kind, tables.models);
    prop.position = asked.position;
    if (prop.position.y == 0.0F) {
        prop.position.y = height_at(grid, prop.position.x - corner.x, prop.position.z - corner.z);
    }
    prop.transform = model::world_transform(prop.position, asked.angles,
                                            tables.models.models[model].scale * asked.scale);
    if (tables.lights != nullptr) {
        const auto bone_position = [&](std::string_view bone) -> std::optional<formats::Vec3> {
            const auto model_position = tables.bone_position ? tables.bone_position(model, bone) : std::nullopt;
            return model_position ? std::optional(level::world_position(prop.transform, *model_position))
                                  : std::nullopt;
        };
        const level::PlacedProp placed{number, model, prop.position, asked.angles, prop.transform};
        for (const auto& light : level::carried_lights(*tables.lights, placed, kind, bone_position)) {
            scenery.lights.push_back({{light.position.x * level::world_units_per_level_unit,
                                       light.position.y * level::world_units_per_level_unit,
                                       light.position.z * level::world_units_per_level_unit},
                                      light.range * level::world_units_per_level_unit,
                                      light.colour});
        }
        if (const auto emitter = level::carried_emitter(*tables.lights, placed, kind, bone_position)) {
            scenery.emitters.push_back(*emitter);
        }
    }
    if (const auto sound = level::sound_of(kind, prop.position, asked.object)) {
        scenery.sounds.push_back(*sound);
    }
    if ((kind.flags & formats::PropRecord::StartsOff) != 0) {
        ++scenery.switched_off;
        return;
    }
    const auto* bounds_vertices = tables.bounds_vertices(model);
    if (bounds_vertices == nullptr) {
        ++scenery.without_model;
        return;
    }
    const bool sized = (kind.flags & formats::PropRecord::Sized) != 0;
    measure(prop, *bounds_vertices, sized ? kind.radius : unsized, shade_at, grid, corner);
    if (number == wide_bush) {
        prop.radius = 2.0F * (sized ? std::max(kind.radius, kind.height) : unsized);
    }
    if (std::binary_search(tables.model_lit_kinds.begin(), tables.model_lit_kinds.end(), number)) {
        prop.factors = tables.models.models[model].light;
    }
    prop.without_highlight =
        std::binary_search(tables.without_highlight.begin(), tables.without_highlight.end(), number);
    prop.widening = asked.widening;
    scenery.props.push_back(prop);
}

} // namespace

std::uint8_t shade_under(const ShadeAt& shade_at, float x, float z) {
    constexpr int own_weight = 8;
    constexpr int weights = 16;
    const std::int32_t point_x = point_at(x);
    const std::int32_t point_z = point_at(z);
    const int own = shade_at(point_x, point_z).value_or(0);
    int sum = own * own_weight;
    for (const std::int32_t aside_z : {-1, 0, 1}) {
        for (const std::int32_t aside_x : {-1, 0, 1}) {
            if (aside_x != 0 || aside_z != 0) {
                sum += shade_at(point_x + aside_x, point_z + aside_z).value_or(static_cast<std::uint8_t>(own));
            }
        }
    }
    return static_cast<std::uint8_t>(std::min(sum / weights, 255));
}

std::uint8_t smooth_shade_under(const ShadeAt& shade_at, float x, float z) {
    constexpr auto cell = static_cast<float>(Terrain::cell_size);
    const float low_x = std::floor(x / cell) * cell;
    const float low_z = std::floor(z / cell) * cell;
    const auto along_x = [&](float at_z) {
        return std::lerp(static_cast<float>(shade_under(shade_at, low_x, at_z)),
                         static_cast<float>(shade_under(shade_at, low_x + cell, at_z)), (x - low_x) / cell);
    };
    return static_cast<std::uint8_t>(
        std::lround(std::lerp(along_x(low_z), along_x(low_z + cell), (z - low_z) / cell)));
}

Scenery scenery_of(std::span<const formats::TerrainObject> objects, std::size_t block,
                   const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at,
                   const Rules& rules) {
    const auto corner = corner_of(block);
    Scenery scenery;
    std::uint32_t number = 0x80000000U | static_cast<std::uint32_t>(block) << 20;
    for (const auto& object : objects) {
        ++number;
        if (object.kind == formats::TerrainObject::Kind::Prop) {
            const float scale = rules.has_halved_area && halved(object.position) ? 0.5F : object.scale;
            const bool tree = std::ranges::binary_search(widening_trees, object.number);
            const float widening = tree ? std::max(1.0F, rules.tree_widening * scale) : 1.0F;
            make(scenery, {object.number, object.position, object.angles, scale, widening, number}, corner, grid,
                 tables, shade_at);
        }
    }
    return scenery;
}

Scenery placed_scenery_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                          const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at) {
    const auto corner = corner_of(block);
    Scenery scenery;
    for (const auto& placement : placements) {
        if (placement.kind == formats::TerrainPlacement::Kind::Prop && made(placement) &&
            inside(placement.position, corner)) {
            const auto earlier_count = scenery.props.size();
            const auto emitters_before = scenery.emitters.size();
            const auto object = static_cast<std::uint32_t>(std::max(placement.id, 0));
            make(scenery, {placement.number, placement.position, placement.angles, 1.0F, 1.0F, object}, corner, grid,
                 tables, shade_at);
            if (scenery.props.size() > earlier_count) {
                scenery.props.back().object = object;
                scenery.props.back().heading = placement.angles.y;
            }
            for (auto i = emitters_before; i < scenery.emitters.size(); ++i) {
                scenery.emitters[i].object = object;
            }
        }
    }
    return scenery;
}

namespace {

std::optional<level::Creature> creature_of(const formats::TerrainPlacement& placement, std::uint32_t number,
                                           const formats::RecordTable& monsters, const data::BodyTable& bodies,
                                           const level::GearTables* gear, const GroundAt& ground) {
    if (placement.number <= 0 || placement.number > 0xFFFF) {
        return std::nullopt;
    }
    auto creature = level::spawned({static_cast<std::uint16_t>(placement.number), placement.position,
                                    placement.angles, static_cast<std::uint32_t>(placement.spawn_flags), number,
                                    placement.spawn_option},
                                   monsters, bodies, true,
                                   [&](const formats::Vec3& place) {
                                       return std::optional(formats::Vec3{place.x, ground(place.x, place.z), place.z});
                                   },
                                   gear);
    if (creature) {
        creature->object = static_cast<std::uint32_t>(std::max(placement.id, 0));
    }
    return creature;
}

} // namespace

std::vector<PlacedCreature> placed_creatures_of(std::span<const formats::TerrainPlacement> placements,
                                                const formats::RecordTable& monsters, const data::BodyTable& bodies,
                                                const level::GearTables* gear, const GroundAt& ground) {
    std::vector<PlacedCreature> placed;
    std::uint32_t next_number = level::first_placed_creature;
    for (const auto& placement : placements) {
        if (placement.kind != formats::TerrainPlacement::Kind::Monster) {
            continue;
        }
        const std::uint32_t number = next_number++;
        const auto block = block_at(placement.position);
        if (!made(placement) || !block) {
            continue;
        }
        if (auto creature = creature_of(placement, number, monsters, bodies, gear, ground)) {
            placed.push_back({*block, std::move(*creature)});
        }
    }
    return placed;
}

bool add_monster(Monsters& monsters, const level::Creature& creature, const MonsterTables& tables) {
    const auto* bounds_vertices = tables.bounds_vertices(creature.body_type);
    if (bounds_vertices == nullptr) {
        return false;
    }
    SceneryProp monster;
    monster.kind = creature.kind;
    monster.model = creature.body_type;
    monster.position = creature.position;
    monster.transform = creature.transform;
    const auto kind = formats::MonsterRecord::parse(tables.monsters.record(creature.kind));
    if (const auto sphere = level::bounding_sphere_of(*bounds_vertices, monster.transform)) {
        monster.centre = sphere->centre * level::world_units_per_level_unit;
        monster.radius = sphere->radius * level::world_units_per_level_unit;
    } else {
        monster.centre = monster.position;
        monster.radius = static_cast<float>(std::max(kind.radius, 0));
    }
    monsters.monsters.push_back(monster);
    monsters.numbers.push_back(creature.number);
    if (!creature.swaps.empty() && tables.can_dress &&
        tables.can_dress(creature.body_type, creature.swaps)) {
        monsters.dressed.push_back({monsters.monsters.size() - 1, creature.swaps});
    }
    const auto add_piece = [&](const level::Attachment& attachment, bool put_away) {
        WornPiece piece{monsters.monsters.size() - 1, attachment.model, std::nullopt, 1.0F};
        if (attachment.socket) {
            piece.bone = tables.bone_of(creature.body_type, tables.gear->attachments.sockets[*attachment.socket]);
            // A piece that is put away is not drawn until the creature takes it in its hand.
            piece.scale_relative_to_body =
                put_away ? 0.0F
                         : model::size_against_body(tables.gear->models.find(attachment.model)->scale,
                                                    tables.bodies.body_type(creature.body_type).model.scale);
        }
        const bool is_worn_on_body = !attachment.socket;
        if ((is_worn_on_body || piece.bone) &&
            tables.can_attach_piece(attachment.model,
                                    is_worn_on_body ? std::optional(creature.body_type) : std::nullopt)) {
            monsters.pieces.push_back(piece);
        } else {
            ++monsters.skipped_pieces;
        }
    };
    for (const auto& attachment : creature.gear) {
        add_piece(attachment, false);
    }
    for (const auto& attachment : creature.put_away) {
        add_piece(attachment, true);
    }
    return true;
}

Monsters placed_monsters_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                            const formats::TerrainGrid& grid, const MonsterTables& tables, const ShadeAt& shade_at) {
    const auto corner = corner_of(block);
    const auto ground = [&](float x, float z) { return height_at(grid, x - corner.x, z - corner.z); };
    Monsters monsters;
    std::uint32_t next_number = level::first_placed_creature;
    for (const auto& placement : placements) {
        if (placement.kind != formats::TerrainPlacement::Kind::Monster) {
            continue;
        }
        const std::uint32_t number = next_number++;
        if (!made(placement) || !inside(placement.position, corner)) {
            continue;
        }
        const auto creature = creature_of(placement, number, tables.monsters, tables.bodies, tables.gear, ground);
        if (!creature) {
            ++monsters.refused;
            continue;
        }
        if (creature->unseen) {
            ++monsters.unseen;
            continue;
        }
        if (!add_monster(monsters, *creature, tables)) {
            ++monsters.without_model;
            continue;
        }
        auto& monster = monsters.monsters.back();
        monster.shade = shade_under(shade_at, monster.centre.x, monster.centre.z);
        monster.ground = height_at(grid, monster.centre.x - corner.x, monster.centre.z - corner.z);
    }
    return monsters;
}

namespace {

// Two placements that the game's code refers to specifically. It creates them without flags.
bool made_without_flags(const formats::TerrainPlacement& placement) {
    return (placement.id == 0x158 && placement.number == 0xD4) || (placement.id == 700 && placement.number == 0x395);
}

level::GroundItemResult ground_item_of(const formats::TerrainPlacement& placement, const data::ItemTable& items,
                                       const data::ItemModelTable& models, const GroundAt& ground) {
    auto position = placement.position;
    if (position.y == 0.0F && !made_without_flags(placement)) {
        position.y = ground(position.x, position.z) + level::item_ground_clearance;
    }
    auto made = level::ground_item(placement.number, position, placement.angles, items, models);
    if (made.item) {
        made.item->object = static_cast<std::uint32_t>(std::max(placement.id, 0));
    }
    return made;
}

} // namespace

std::vector<level::GroundItem> placed_items_of(std::span<const formats::TerrainPlacement> placements,
                                               const data::ItemTable& items, const data::ItemModelTable& models,
                                               const GroundAt& ground) {
    std::vector<level::GroundItem> placed;
    for (const auto& placement : placements) {
        if (placement.kind == formats::TerrainPlacement::Kind::Item && made(placement) &&
            block_at(placement.position)) {
            if (auto item = ground_item_of(placement, items, models, ground).item) {
                placed.push_back(std::move(*item));
            }
        }
    }
    return placed;
}

Items placed_items_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                      const formats::TerrainGrid& grid, const ItemTables& tables, const ShadeAt& shade_at) {
    constexpr float unmeasured = 128.0F;
    const auto corner = corner_of(block);
    Items items;
    for (const auto& placement : placements) {
        if (placement.kind != formats::TerrainPlacement::Kind::Item || !made(placement) ||
            !inside(placement.position, corner)) {
            continue;
        }
        const auto made_item = ground_item_of(placement, tables.items, tables.models, [&](float x, float z) {
            return height_at(grid, x - corner.x, z - corner.z);
        });
        const auto* bounds_vertices = made_item.item ? tables.bounds_vertices(made_item.item->model) : nullptr;
        if (bounds_vertices == nullptr) {
            ++(made_item.item || made_item.refused == level::GroundItemResult::Refused::NothingToDraw
                   ? items.without_model
                   : items.refused);
            continue;
        }
        SceneryProp item;
        item.kind = made_item.item->item;
        item.model = made_item.item->model;
        item.position = made_item.item->position;
        item.transform = made_item.item->transform;
        item.object = made_item.item->object;
        measure(item, *bounds_vertices, unmeasured, shade_at, grid, corner);
        items.items.push_back(item);
    }
    return items;
}

PropDrawDistance prop_draw_distance(float view_distance) {
    constexpr float fade_start_margin = 8192.0F;
    constexpr float fade_end_margin = 2048.0F;
    return {view_distance - fade_start_margin, view_distance - fade_end_margin};
}

} // namespace odl::terrain
