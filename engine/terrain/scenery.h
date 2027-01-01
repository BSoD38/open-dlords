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
#include "engine/level/props.h"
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

// A prop of the overworld as the game creates it: part of its scenery (1.5C `00531aa0`) or placed
// by hand (`00530c70`).
struct SceneryProp {
    // The prop's record in D6PROP.DAT and the index of its model in the model table.
    std::uint16_t kind = 0;
    std::size_t model = 0;
    // In world units from the overworld's corner. The prop is on the ground when the file leaves
    // the height to the game.
    formats::Vec3 position;
    // The world transform (model-to-world matrix): see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The prop's bounding sphere as the game computes it, in world units. `shade` is the value of
    // `shade_under` at its centre.
    formats::Vec3 centre;
    float radius = 0;
    std::uint8_t shade = 0;
    // The ground height under the sphere's centre. If the centre is over another block, the height
    // at the nearest edge of the prop's block.
    float ground = 0;
    // The share of light the prop receives, set only when its kind differs from the usual object.
    std::optional<data::LightFactors> factors;
    // Its kind has no specular highlight from a light that gives an object one.
    bool without_highlight = false;
    // Props and items placed by hand only: the id that the scene logic uses for it.
    std::uint32_t object = 0;
    // The heading, set for props placed by hand only. 1024 units are a full turn.
    float heading = 0;
    // The collision radius as a multiple of the kind's radius.
    float widening = 1.0F;
    // See `level::PlacedProp::second_model`.
    std::optional<std::size_t> second_model;
    // It is the player character: see `level::share_of_special_light`.
    bool is_player = false;

    bool operator==(const SceneryProp&) const = default;
};

struct Scenery {
    std::vector<SceneryProp> props;
    // The lights that the game gives its props when it creates them, which light nearby objects.
    // This includes the lights of props that start switched off.
    std::vector<ObjectLight> lights;
    // The particle emitters that the game gives its props in the same way.
    std::vector<level::CarriedEmitter> emitters;
    std::vector<level::PropSound> sounds;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props with nothing to draw: their kind has no model, or the model cannot be loaded.
    std::size_t without_model = 0;
    // Props that the game creates and does not draw: their kind starts switched off.
    std::size_t switched_off = 0;
};

// Returns the shade of a point of the overworld's grid, given in cells from the overworld's corner.
// Empty when the point cannot be read.
using ShadeAt = std::function<std::optional<std::uint8_t>(std::int32_t x, std::int32_t z)>;

// The daylight that an object receives when its centre is over a position, out of 255: a weighted
// average of the shade at the corner of the position's grid cell and at the eight points around it
// (1.5C `00532dd0`). A point that cannot be read counts as the corner point. `x` and `z` are in
// world units from the overworld's corner.
std::uint8_t shade_under(const ShadeAt& shade_at, float x, float z);
// The same, interpolated between grid points so that it does not jump under moving objects.
std::uint8_t smooth_shade_under(const ShadeAt& shade_at, float x, float z);

// What the scenery is created from: the game's prop kinds and models. `bounds_vertices` returns the
// vertices that the bounds of a model are computed from (`level::bounds_vertices`), or null when
// the model cannot be loaded.
struct SceneryTables {
    const formats::RecordTable& kinds;
    const data::ModelTable& models;
    std::function<const std::vector<formats::Vec3>*(std::size_t model)> bounds_vertices;
    // The prop kinds that the game lights by model number on terrain, in ascending order.
    std::span<const std::uint16_t> lit_by_their_models{};
    // Likewise the kinds that get no specular highlight there.
    std::span<const std::uint16_t> without_highlight{};
    // `lights` are the lights that props carry, null for none. `bone_position` returns the
    // model-space position of a bone in the pose that the model's bounds are computed from, or
    // nothing when the model cannot be loaded or has no such bone.
    const data::PropLightTable* lights = nullptr;
    std::function<std::optional<formats::Vec3>(std::size_t model, std::string_view bone)> bone_position{};
};

// The props among the objects of block `block`, whose grid is `grid`.
Scenery scenery_of(std::span<const formats::TerrainObject> objects, std::size_t block,
                   const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at,
                   const Rules& rules = collectors_rules);

// The props placed by hand in block `block`. The game creates them when it loads the block, scaled
// only by the scale of their models.
Scenery placed_scenery_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                          const formats::TerrainGrid& grid, const SceneryTables& tables, const ShadeAt& shade_at);

// An object that a monster wears or holds, as it is drawn.
struct WornPiece {
    // The index in `Monsters::monsters` of the monster that has it.
    std::size_t monster = 0;
    // The index of its model in the item model table.
    std::size_t model = 0;
    // The bone of the body's first model that the object is attached to. Empty when the object uses
    // the body's skeleton and shares the body's world transform.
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

// The monsters placed by hand that the game draws in a block, as it creates them when it loads the
// block. `kind` is the monster's record in D6MONS.DAT and `model` its index in the body table. See
// `level::spawned`.
struct Monsters {
    std::vector<SceneryProp> monsters;
    // The number of each monster: see `level::Creature::number`.
    std::vector<std::uint32_t> numbers;
    // What they wear and hold, in the order of the monsters.
    std::vector<WornPiece> pieces;
    // Those whose bodies get texture swaps from what they wear, in the order of the monsters.
    std::vector<DressedMonster> dressed;
    // Monsters that are not in the game's table.
    std::size_t refused = 0;
    // Monsters whose bodies cannot be loaded.
    std::size_t without_model = 0;
    // Monsters that the game creates and does not draw: see `level::Creature::unseen`.
    std::size_t unseen = 0;
    // Worn or held objects that cannot be drawn: the body lacks the bone, or the model cannot be
    // loaded.
    std::size_t pieces_skipped = 0;
};

struct MonsterTables {
    const formats::RecordTable& monsters;
    const data::BodyTable& bodies;
    // Returns the vertices that the bounds of a body type are computed from when a monster of it
    // starts to stand, or null when the body type cannot be loaded.
    std::function<const std::vector<formats::Vec3>*(std::size_t body_type)> bounds_vertices;
    // What the monsters wear, and which of them are mirrored. Without it they wear nothing and are
    // not mirrored, and `bone_of` and `piece_can_be_had` are not called.
    const level::GearTables* gear = nullptr;
    // Returns the index of a bone of a body type's first model, or nothing for a body type without that bone.
    std::function<std::optional<std::size_t>(std::size_t body_type, std::string_view bone)> bone_of{};
    // Whether the model of an item can be loaded: as a held object, or with `worn_by` as something
    // that this body type wears with a skeleton of its own.
    std::function<bool(std::size_t item_model, std::optional<std::size_t> worn_by)> piece_can_be_had{};
    // Whether a body type can be loaded with texture swaps applied. Without it no monster gets them.
    std::function<bool(std::size_t body_type, const std::vector<data::TextureSwap>& swaps)> dressed_can_be_had{};
};

// Adds a creature to `monsters` as it is drawn, with what it wears and holds, and without the shade and the height of
// the ground under it. False when its body cannot be loaded.
bool add_monster(Monsters& monsters, const level::Creature& creature, const MonsterTables& tables);

// The game numbers overworld monsters as it creates them, so the numbers depend on what the player has met. Here the
// monsters among `placements` are numbered in their order, starting from the first number that the game gives a placed
// monster.
Monsters placed_monsters_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                            const formats::TerrainGrid& grid, const MonsterTables& tables, const ShadeAt& shade_at);

// The height of the ground at a point, in world units from the overworld's corner.
using GroundAt = std::function<float(float x, float z)>;

// The same monsters as creatures, from every block, including those that are not drawn.
struct PlacedCreature {
    // The block that the creature is placed on. It may leave that block.
    std::size_t block = 0;
    level::Creature creature;
};
std::vector<PlacedCreature> placed_creatures_of(std::span<const formats::TerrainPlacement> placements,
                                                const formats::RecordTable& monsters, const data::BodyTable& bodies,
                                                const level::GearTables* gear, const GroundAt& ground);

// Likewise for items: `kind` is the item's number and `model` the index of its model in the item
// model table. See `level::ground_item`.
struct Items {
    std::vector<SceneryProp> items;
    // Items that are not in the game's table.
    std::size_t refused = 0;
    // Items with nothing to draw: they have no model, or it cannot be loaded.
    std::size_t without_model = 0;
};

struct ItemTables {
    const data::ItemTable& items;
    const data::ItemModelTable& models;
    std::function<const std::vector<formats::Vec3>*(std::size_t model)> bounds_vertices;
};

Items placed_items_of(std::span<const formats::TerrainPlacement> placements, std::size_t block,
                      const formats::TerrainGrid& grid, const ItemTables& tables, const ShadeAt& shade_at);

// The same items as ground items, from every block, including those that are not drawn.
std::vector<level::GroundItem> placed_items_of(std::span<const formats::TerrainPlacement> placements,
                                               const data::ItemTable& items, const data::ItemModelTable& models,
                                               const GroundAt& ground);

// How far from the camera the game draws objects for a view distance of `view_distance`. It fades
// them out from `fade_start` to `fade_end` (1.5C `0048df40`).
struct PropDrawDistance {
    float fade_start = 0;
    float fade_end = 0;
};
PropDrawDistance prop_draw_distance(float view_distance);

} // namespace odl::terrain
