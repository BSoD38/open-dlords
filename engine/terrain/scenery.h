#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"
#include "engine/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace odl::terrain {

// A prop of the overworld's scenery as the game makes it (1.5C `00531aa0`).
struct SceneryProp {
    // Its record of D6PROP.DAT and the number of its model in the model table.
    std::uint16_t kind = 0;
    std::size_t model = 0;
    // In world units from the overworld's corner: on the ground where the file leaves the height
    // to the game.
    formats::Vec3 position;
    // From the axes of the model's file to where the prop stands: see `model::placement`.
    model::Matrix placement = model::identity;
    // The ball the game takes the prop for, in world units, and what `shade_under` gives at the
    // ball's centre.
    formats::Vec3 centre;
    float radius = 0;
    std::uint8_t shade = 0;

    bool operator==(const SceneryProp&) const = default;
};

struct Scenery {
    std::vector<SceneryProp> props;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props with nothing to draw: of a kind without a model, or of a model that cannot be had.
    std::size_t without_model = 0;
};

// The shade of a point of the overworld's grid, counted in cells from the overworld's corner.
// Nothing for a point that cannot be had.
using ShadeAt = std::function<std::optional<std::uint8_t>(std::int32_t x, std::int32_t z)>;

// What a thing whose middle is over a place has of the day's light, of 255: the shade of the
// grid's point at the corner of the place's cell, weighed with those of the eight points round
// it (1.5C `00532dd0`). A point that cannot be had counts as the one in the middle. `x` and `z`
// are in world units from the overworld's corner.
std::uint8_t shade_under(const ShadeAt& shade_at, float x, float z);

// What the scenery is made by: the game's kinds of prop and its models, and for a model of the
// table the vertices it is measured by (`level::measured_vertices`), null when the model cannot
// be had.
struct SceneryTables {
    const formats::RecordTable& kinds;
    const data::ModelTable& models;
    std::function<const std::vector<formats::Vec3>*(std::size_t model)> measured;
};

// The props among the objects of block `block`, whose grid is `grid`.
Scenery scenery_of(std::span<const formats::TerrainObject> objects, std::size_t block,
                   const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at);

// How far from the eye the game still draws a prop in a view that reaches `view_distance`: it
// lets the prop fade over the stretch before that (1.5C `0048df40`).
struct PropReach {
    float fades_from = 0;
    float gone_at = 0;
};
PropReach prop_reach(float view_distance);

} // namespace odl::terrain
