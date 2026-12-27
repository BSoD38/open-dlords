#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/vec3.h"
#include "engine/model/drawable.h"
#include "engine/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::level {

// A level's walls are in level units, the objects placed in it in world units.
inline constexpr float world_units_per_level_unit = 16.0F;

// Bit of the fourth option byte of a prop in a level's object file: the game leaves the prop
// where the file has it.
inline constexpr std::uint8_t prop_keeps_its_place = 0x02;

// A prop of a level's object file as the game makes it.
struct PlacedProp {
    // Its record of D6PROP.DAT and the number of its model in the model table.
    std::uint16_t kind = 0;
    std::size_t model = 0;
    // Where the game puts it, in world units, and its rotation as the level's file has it, in
    // the game's units of angle.
    formats::Vec3 position;
    formats::Vec3 angles;
    // The world transform (model-to-world matrix), in world units relative to the level's
    // origin: see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The game makes such a prop and does not draw it: one that its record hides, or of a kind
    // that starts switched off.
    bool hidden = false;
    // The model that takes the place of `model` once the prop is opened or broken (1.5C
    // `0053b310`), drawn by the same transform: a crate in pieces.
    std::optional<std::size_t> second_model = std::nullopt;
    // The game stops the emitter of a prop that its record hides (1.5C `005100c0`), until an
    // event shows the prop.
    bool emitter_stopped = false;
    // Its number among the objects of its level, by which the scene logic names it: counted from 1.
    std::uint32_t object = 0;

    bool operator==(const PlacedProp&) const = default;
};

struct PlacedProps {
    std::vector<PlacedProp> props;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props whose kind has no model, which the game makes with nothing to draw.
    std::size_t without_model = 0;
    // Props of `props` that the game set down on the floor under them.
    std::size_t set_down = 0;
};

// A prop of a kind that the game sets down (`PropRecord::Grounded`) and that the file has in
// the open space of `bsp` is where it comes to rest there (1.5C `0050e7e0`): see
// `resting_position`. One with nothing under it stays where the file has it.
PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models, const formats::LevelBsp& bsp);

// The bounding sphere the game uses for an object when it tests what the object is near or
// whether it is visible, in level units.
struct BoundingSphere {
    formats::Vec3 centre;
    float radius = 0;

    bool operator==(const BoundingSphere&) const = default;
};

// Where a position of a model's space is in the world, in world units, by the model's world
// transform.
formats::Vec3 world_position(const model::Matrix& transform, const formats::Vec3& in_model_space);

// The skinned positions in `pose` of the vertices that the game computes a model's bounds
// from, in model space. A mesh named NOCOLL_, or of a model so named, is excluded.
std::vector<formats::Vec3> bounds_vertices(const model::Drawable& drawable, const model::Pose& pose);

// The triangles that creatures collide with, three corners each, of a model in `pose` with world
// transform `transform`, in world units: those of the same meshes.
std::vector<formats::Vec3> solid_triangles(const model::Drawable& drawable, const model::Pose& pose,
                                           const model::Matrix& transform);
// The height of the highest of `triangles` at a point, among those that are no higher there than `most`.
std::optional<float> surface_at(std::span<const formats::Vec3> triangles, float x, float z, float most);

// The bounding sphere of a model with world transform `transform`, as the game computes it when
// it places the object (`004691e0`): around the bounding box of its measured vertices in world
// space. A model with no such vertices has no sphere.
std::optional<BoundingSphere> bounding_sphere_of(std::span<const formats::Vec3> bounds_vertices,
                                                 const model::Matrix& transform);
std::optional<BoundingSphere> bounding_sphere_of(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform);

// The world-space position of a bone of a model in `pose` with world transform `transform`, in
// world units (`00473340`). Nothing when the file's first model has no bone of that name.
std::optional<formats::Vec3> bone_world_position(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform, std::string_view bone);

} // namespace odl::level
