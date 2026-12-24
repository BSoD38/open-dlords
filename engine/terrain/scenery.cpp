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
    const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
    const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
    Scenery scenery;
    for (const auto& object : objects) {
        if (object.kind != formats::TerrainObject::Kind::Prop) {
            continue;
        }
        if (object.number <= 0 || static_cast<std::size_t>(object.number) > tables.kinds.count()) {
            ++scenery.refused;
            continue;
        }
        const auto number = static_cast<std::uint16_t>(object.number);
        const auto kind = formats::PropRecord::parse(tables.kinds.record(number));
        if (kind.model <= 0) {
            ++scenery.without_model;
            continue;
        }
        const auto model = static_cast<std::size_t>(kind.model);
        if (model >= tables.models.models.size() || tables.models.models[model].file.empty()) {
            ++scenery.refused;
            continue;
        }
        const auto* measured = tables.measured(model);
        if (measured == nullptr) {
            ++scenery.without_model;
            continue;
        }

        SceneryProp prop;
        prop.kind = number;
        prop.model = model;
        prop.position = object.position;
        if (prop.position.y == 0.0F) {
            prop.position.y = height_at(grid, prop.position.x - corner_x, prop.position.z - corner_z);
        }
        prop.placement =
            model::placement(prop.position, object.angles, tables.models.models[model].scale * object.scale);
        if (const auto ball = level::ball_of(*measured, prop.placement)) {
            prop.centre = {ball->centre.x * level::world_units_per_level_unit,
                           ball->centre.y * level::world_units_per_level_unit,
                           ball->centre.z * level::world_units_per_level_unit};
            prop.radius = ball->radius * level::world_units_per_level_unit;
        } else {
            const bool sized = (kind.flags & formats::PropRecord::Sized) != 0;
            prop.centre = prop.position;
            prop.radius = sized ? kind.radius : unsized;
        }
        if (number == wide_bush) {
            const bool sized = (kind.flags & formats::PropRecord::Sized) != 0;
            prop.radius = 2.0F * (sized ? std::max(kind.radius, kind.height) : unsized);
        }
        prop.shade = shade_under(shade_at, prop.centre.x, prop.centre.z);
        scenery.props.push_back(prop);
    }
    return scenery;
}

PropReach prop_reach(float view_distance) {
    constexpr float fade_starts_short_by = 8192.0F;
    constexpr float fade_ends_short_by = 2048.0F;
    return {view_distance - fade_starts_short_by, view_distance - fade_ends_short_by};
}

} // namespace odl::terrain
