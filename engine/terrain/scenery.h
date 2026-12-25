#pragma once

#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"
#include "engine/level/gear.h"
#include "engine/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::terrain {

// A prop of the overworld as the game makes it: one of its scenery (1.5C `00531aa0`) or one
// placed by hand (`00530c70`).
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
    // What it takes of the light on it, where its kind does not take what a thing usually does.
    std::optional<data::LightFactors> factors;

    bool operator==(const SceneryProp&) const = default;
};

struct Scenery {
    std::vector<SceneryProp> props;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props with nothing to draw: of a kind without a model, or of a model that cannot be had.
    std::size_t without_model = 0;
    // Props the game makes and does not draw: of a kind that starts switched off.
    std::size_t switched_off = 0;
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
    // The kinds of prop that the game lights by the numbers of their models where there is
    // terrain, in rising order.
    std::span<const std::uint16_t> lit_by_their_models{};
};

// The props among the objects of block `block`, whose grid is `grid`.
Scenery scenery_of(std::span<const formats::TerrainObject> objects, std::size_t block,
                   const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at);

// The props among what is placed on the overworld by hand that stand in block `block`: the game
// makes those of a block when it loads the block, at the scale of their models alone.
Scenery placed_scenery_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                          const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at);

// A thing that a monster wears or holds, as it is drawn.
struct WornPiece {
    // Which of `Monsters::monsters` has it.
    std::size_t monster = 0;
    // The number of its model in the table of item models.
    std::size_t model = 0;
    // The bone of the body's first model that it is held at. Without one it has the body's
    // skeleton for its own and stands as the body does.
    std::optional<std::size_t> bone;
    // See `model::size_against_body`.
    float against_the_body = 1.0F;

    bool operator==(const WornPiece&) const = default;
};

// A monster that shows other pictures in place of textures of its body.
struct DressedMonster {
    // Which of `Monsters::monsters` it is.
    std::size_t monster = 0;
    std::vector<data::TextureSwap> swaps;

    bool operator==(const DressedMonster&) const = default;
};

// The monsters among what is placed on the overworld by hand that the game draws in a block, as
// it makes them when it loads the block: `kind` is a monster's record of D6MONS.DAT and `model`
// its body, a number of the table of bodies. See `level::spawned`.
struct Monsters {
    std::vector<SceneryProp> monsters;
    // What they wear and hold, in the order of the monsters.
    std::vector<WornPiece> pieces;
    // Those whose bodies show other pictures by what they wear, in the order of the monsters.
    std::vector<DressedMonster> dressed;
    // Monsters that the game's table does not have.
    std::size_t refused = 0;
    // Monsters whose bodies cannot be had.
    std::size_t without_model = 0;
    // Monsters the game makes and does not draw: see `level::Creature::unseen`.
    std::size_t unseen = 0;
    // Things worn that cannot be drawn: on a body without the bone, or of a model that cannot
    // be had.
    std::size_t pieces_left_out = 0;
};

struct MonsterTables {
    const formats::RecordTable& monsters;
    const data::BodyTable& bodies;
    // For a body the vertices it is measured by as a monster of it starts to stand, null when
    // the body cannot be had.
    std::function<const std::vector<formats::Vec3>*(std::size_t body)> measured;
    // What the monsters wear, and which of them are mirrored. Without it they are bare and as
    // their bodies are, and the two that follow are not called.
    const level::GearTables* gear = nullptr;
    // The number of a bone of a body's first model, nothing for a body without it.
    std::function<std::optional<std::size_t>(std::size_t body, std::string_view bone)> bone_of{};
    // Whether the model of an item can be had: as a thing held, or with `worn_by` as what a body
    // of that number wears on its own skeleton.
    std::function<bool(std::size_t item_model, std::optional<std::size_t> worn_by)> piece_can_be_had{};
    // Whether a body can be had with other pictures in place of its textures. Without it no
    // monster is dressed so.
    std::function<bool(std::size_t body, const std::vector<data::TextureSwap>& swaps)> dressed_can_be_had{};
};

// The game numbers the monsters of the overworld as it makes them, by what the party has met.
// Here the monsters among `placements` are numbered in their order, from the first the game
// gives a placed monster.
Monsters placed_monsters_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                            const formats::TerrainGrid& grid, const MonsterTables& tables, const ShadeAt& shade_at);

// Likewise the items: `kind` is an item's number and `model` that of its model in the table of
// item models. See `level::lying`.
struct Items {
    std::vector<SceneryProp> items;
    // Items that the game's table does not have.
    std::size_t refused = 0;
    // Items with nothing to draw: without a model, or of a model that cannot be had.
    std::size_t without_model = 0;
};

struct ItemTables {
    const data::ItemTable& items;
    const data::ItemModelTable& models;
    std::function<const std::vector<formats::Vec3>*(std::size_t model)> measured;
};

Items placed_items_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                      const formats::TerrainGrid& grid, const ItemTables& tables, const ShadeAt& shade_at);

// How far from the eye the game still draws a thing in a view that reaches `view_distance`: it
// lets the thing fade over the stretch before that (1.5C `0048df40`).
struct PropReach {
    float fades_from = 0;
    float gone_at = 0;
};
PropReach prop_reach(float view_distance);

} // namespace odl::terrain
