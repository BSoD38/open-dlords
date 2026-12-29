#pragma once

#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"
#include "engine/level/creatures.h"
#include "engine/level/gear.h"
#include "engine/level/items.h"
#include "engine/level/lighting.h"
#include "engine/model/pose.h"
#include "engine/terrain/object_light.h"
#include "engine/terrain/rules.h"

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
    // Its world transform, from model space: see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The prop's bounding sphere as the game computes it, in world units, and what `shade_under`
    // gives at the sphere's centre.
    formats::Vec3 centre;
    float radius = 0;
    std::uint8_t shade = 0;
    // The height of the ground under the sphere's centre: of its block's nearest edge, for a
    // centre over another block.
    float ground = 0;
    // What it takes of the light on it, where its kind does not take what an object usually does.
    std::optional<data::LightFactors> factors;
    // Its kind has no specular highlight from a light that gives an object one.
    bool without_highlight = false;
    // Of a prop or an item placed by hand, the number that the scene logic knows it by.
    std::uint32_t object = 0;
    // In the game's units of angle, of a prop placed by hand.
    float heading = 0;
    // How many times its kind's radius it is wide to what walks into it.
    float widening = 1.0F;

    bool operator==(const SceneryProp&) const = default;
};

struct Scenery {
    std::vector<SceneryProp> props;
    // The lights that the game gives its props when it makes them, which light the objects near
    // them: those of a prop that starts switched off too.
    std::vector<ObjectLight> lights;
    // The particle emitters that the game gives them likewise.
    std::vector<level::CarriedEmitter> emitters;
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

// What an object whose centre is over a position has of the daylight, out of 255: the shade of
// the grid's point at the corner of the position's cell, weighted with those of the eight points
// round it (1.5C `00532dd0`). A point that cannot be had counts as the centre one. `x` and `z`
// are in world units from the overworld's corner.
std::uint8_t shade_under(const ShadeAt& shade_at, float x, float z);
// The same interpolated between the grid's points, so that it does not jump under what moves.
std::uint8_t smooth_shade_under(const ShadeAt& shade_at, float x, float z);

// What the scenery is made by: the game's kinds of prop and its models, and for a model of the
// table the vertices its bounds are computed from (`level::bounds_vertices`), null when the
// model cannot be had.
struct SceneryTables {
    const formats::RecordTable& kinds;
    const data::ModelTable& models;
    std::function<const std::vector<formats::Vec3>*(std::size_t model)> bounds_vertices;
    // The kinds of prop that the game lights by the numbers of their models where there is
    // terrain, in ascending order.
    std::span<const std::uint16_t> lit_by_their_models{};
    // Likewise the kinds that have no specular highlight there.
    std::span<const std::uint16_t> without_highlight{};
    // The lights that props carry, null for none, and for a model of the table the position of
    // one of its bones in model space, in the pose that its bounds are computed from: nothing
    // for a model that cannot be had or has no bone of that name.
    const data::PropLightTable* lights = nullptr;
    std::function<std::optional<formats::Vec3>(std::size_t model, std::string_view bone)> bone_position{};
};

// The props among the objects of block `block`, whose grid is `grid`.
Scenery scenery_of(std::span<const formats::TerrainObject> objects, std::size_t block,
                   const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at,
                   const Rules& rules = collectors_rules);

// The props among what is placed on the overworld by hand that lie in block `block`: the game
// makes those of a block when it loads the block, at the scale of their models alone.
Scenery placed_scenery_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                          const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at);

// An object that a monster wears or holds, as it is drawn.
struct WornPiece {
    // The index in `Monsters::monsters` of the monster that has it.
    std::size_t monster = 0;
    // The number of its model in the table of item models.
    std::size_t model = 0;
    // The bone of the body's first model that it is attached to. Without one it has the body's
    // skeleton as its own and shares the body's world transform.
    std::optional<std::size_t> bone;
    // See `model::size_against_body`.
    float scale_relative_to_body = 1.0F;

    bool operator==(const WornPiece&) const = default;
};

// A monster with texture swaps on its body.
struct DressedMonster {
    // Its index in `Monsters::monsters`.
    std::size_t monster = 0;
    std::vector<data::TextureSwap> swaps;

    bool operator==(const DressedMonster&) const = default;
};

// The monsters among what is placed on the overworld by hand that the game draws in a block, as
// it makes them when it loads the block: `kind` is a monster's record of D6MONS.DAT and `model`
// its body, a number of the table of bodies. See `level::spawned`.
struct Monsters {
    std::vector<SceneryProp> monsters;
    // The number of each: see `level::Creature::number`.
    std::vector<std::uint32_t> numbers;
    // What they wear and hold, in the order of the monsters.
    std::vector<WornPiece> pieces;
    // Those whose bodies get texture swaps from what they wear, in the order of the monsters.
    std::vector<DressedMonster> dressed;
    // Monsters that the game's table does not have.
    std::size_t refused = 0;
    // Monsters whose bodies cannot be had.
    std::size_t without_model = 0;
    // Monsters the game makes and does not draw: see `level::Creature::unseen`.
    std::size_t unseen = 0;
    // Worn objects that cannot be drawn: on a body without the bone, or of a model that cannot
    // be had.
    std::size_t pieces_skipped = 0;
};

struct MonsterTables {
    const formats::RecordTable& monsters;
    const data::BodyTable& bodies;
    // For a body the vertices its bounds are computed from as a monster of it starts to stand,
    // null when the body cannot be had.
    std::function<const std::vector<formats::Vec3>*(std::size_t body)> bounds_vertices;
    // What the monsters wear, and which of them are mirrored. Without it they are bare and as
    // their bodies are, and the two that follow are not called.
    const level::GearTables* gear = nullptr;
    // The index of a bone of a body's first model, nothing for a body without it.
    std::function<std::optional<std::size_t>(std::size_t body, std::string_view bone)> bone_of{};
    // Whether the model of an item can be had: as an object held, or with `worn_by` as what a body
    // of that number wears on its own skeleton.
    std::function<bool(std::size_t item_model, std::optional<std::size_t> worn_by)> piece_can_be_had{};
    // Whether a body can be had with texture swaps applied. Without it no monster gets them.
    std::function<bool(std::size_t body, const std::vector<data::TextureSwap>& swaps)> dressed_can_be_had{};
};

// The game numbers the monsters of the overworld as it makes them, by what the party has met.
// Here the monsters among `placements` are numbered in their order, from the first the game
// gives a placed monster.
Monsters placed_monsters_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                            const formats::TerrainGrid& grid, const MonsterTables& tables, const ShadeAt& shade_at);

// The height of the ground at a point, in world units from the overworld's corner.
using GroundAt = std::function<float(float x, float z)>;

// The same monsters as creatures, those of every block and those that are not drawn as well.
struct PlacedCreature {
    // The block that it is placed on, which it may leave.
    std::size_t block = 0;
    level::Creature creature;
};
std::vector<PlacedCreature> placed_creatures_of(std::span<const formats::TerrainPlacement> placements,
                                                const formats::RecordTable& monsters, const data::BodyTable& bodies,
                                                const level::GearTables* gear, const GroundAt& ground);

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
    std::function<const std::vector<formats::Vec3>*(std::size_t model)> bounds_vertices;
};

Items placed_items_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                      const formats::TerrainGrid& grid, const ItemTables& tables, const ShadeAt& shade_at);

// The same items as they lie there, those of every block and those that are not drawn as well.
std::vector<level::LyingItem> placed_items_of(std::span<const formats::TerrainPlacement> placements,
                                              const data::ItemTable& items, const data::ItemModelTable& models,
                                              const GroundAt& ground);

// How far from the camera the game still draws an object at a view distance of `view_distance`:
// it fades the object out over the range before that (1.5C `0048df40`).
struct PropDrawDistance {
    float fade_start = 0;
    float fade_end = 0;
};
PropDrawDistance prop_draw_distance(float view_distance);

} // namespace odl::terrain
