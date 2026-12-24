#include "engine/terrain/scenery.h"

#include "engine/level/props.h"
#include "engine/model/placement.h"
#include "engine/terrain/ground.h"

#include <algorithm>
#include <cmath>

namespace odl::terrain {

namespace {

using formats::Terrain;

constexpr std::int32_t last_point = static_cast<std::int32_t>(Terrain::blocks_per_side * Terrain::cells_per_block) - 1;
// The radius and the height of a kind that does not give its own.
constexpr float unsized = 512.0F;
// A large bush, whose ball the game makes of its kind's radius and height.
constexpr std::uint16_t wide_bush = 17;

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

struct Asked {
    std::int32_t number = 0;
    formats::Vec3 position;
    formats::Vec3 angles;
    float scale = 1;
};

// What the routine that makes a prop does with one of the overworld (1.5C `0050e7e0`).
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
    if ((kind.flags & formats::PropRecord::StartsOff) != 0) {
        ++scenery.switched_off;
        return;
    }
    const auto* measured = tables.measured(model);
    if (measured == nullptr) {
        ++scenery.without_model;
        return;
    }

    SceneryProp prop;
    prop.kind = number;
    prop.model = model;
    prop.position = asked.position;
    if (prop.position.y == 0.0F) {
        prop.position.y = height_at(grid, prop.position.x - corner.x, prop.position.z - corner.z);
    }
    prop.placement = model::placement(prop.position, asked.angles, tables.models.models[model].scale * asked.scale);
    const bool sized = (kind.flags & formats::PropRecord::Sized) != 0;
    if (const auto ball = level::ball_of(*measured, prop.placement)) {
        prop.centre = {ball->centre.x * level::world_units_per_level_unit,
                       ball->centre.y * level::world_units_per_level_unit,
                       ball->centre.z * level::world_units_per_level_unit};
        prop.radius = ball->radius * level::world_units_per_level_unit;
    } else {
        prop.centre = prop.position;
        prop.radius = sized ? kind.radius : unsized;
    }
    if (number == wide_bush) {
        prop.radius = 2.0F * (sized ? std::max(kind.radius, kind.height) : unsized);
    }
    prop.shade = shade_under(shade_at, prop.centre.x, prop.centre.z);
    if (std::binary_search(tables.lit_by_their_models.begin(), tables.lit_by_their_models.end(), number)) {
        prop.factors = tables.models.models[model].light;
    }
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

Scenery scenery_of(std::span<const formats::TerrainObject> objects, std::size_t block,
                   const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at) {
    const auto corner = corner_of(block);
    Scenery scenery;
    for (const auto& object : objects) {
        if (object.kind == formats::TerrainObject::Kind::Prop) {
            make(scenery, {object.number, object.position, object.angles, object.scale}, corner, grid, tables,
                 shade_at);
        }
    }
    return scenery;
}

Scenery placed_scenery_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                          const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at) {
    using formats::TerrainPlacement;
    const auto corner = corner_of(block);
    const auto inside = [](float along, float from) { return along >= from && along < from + Terrain::block_size; };
    Scenery scenery;
    for (const auto& placement : placements) {
        const bool made = (placement.flags & TerrainPlacement::Present) != 0 &&
                          (placement.flags & TerrainPlacement::Gone) == 0;
        if (placement.kind == TerrainPlacement::Kind::Prop && made && inside(placement.position.x, corner.x) &&
            inside(placement.position.z, corner.z)) {
            make(scenery, {placement.number, placement.position, placement.angles, 1.0F}, corner, grid, tables,
                 shade_at);
        }
    }
    return scenery;
}

PropReach prop_reach(float view_distance) {
    constexpr float fade_starts_short_by = 8192.0F;
    constexpr float fade_ends_short_by = 2048.0F;
    return {view_distance - fade_starts_short_by, view_distance - fade_ends_short_by};
}

} // namespace odl::terrain
