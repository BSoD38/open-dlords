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
// Another bit of the same byte: see `PlacedProp::used_unseen`.
inline constexpr std::uint8_t prop_is_used_unseen = 0x01;

// A prop of a level's object file, as the game creates it.
struct PlacedProp {
    // Its record index in D6PROP.DAT and the index of its model in the model table.
    std::uint16_t kind = 0;
    std::size_t model = 0;
    // Its final position in world units, and its rotation from the level's file in the game's units of angle.
    formats::Vec3 position;
    formats::Vec3 angles;
    // The world transform (model-to-world matrix), in world units relative to the level's
    // origin: see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The game creates the prop but does not draw it: its record hides it, or its kind starts switched off.
    bool hidden = false;
    // The model that takes the place of `model` once the prop is opened or broken (1.5C
    // `0053b310`), drawn by the same transform: a crate in pieces.
    std::optional<std::size_t> second_model = std::nullopt;
    // The game stops the emitter of a prop that its record hides (1.5C `005100c0`), until an
    // event shows the prop.
    bool emitter_stopped = false;
    // Its number among the objects of its level, by which the scene logic names it: counted from 1.
    std::uint32_t object = 0;
    // Nobody can use it until an event says otherwise.
    bool unusable = false;
    // The player can use it from its front only.
    bool used_from_the_front = false;
    // The player can use it without a clear line to it.
    bool used_unseen = false;

    bool operator==(const PlacedProp&) const = default;
};

// The model that a prop of this kind shows once it is opened or broken, where the model table has it.
std::optional<std::size_t> second_model_of(const formats::PropRecord& kind, const data::ModelTable& models);

// The sound that a prop of a kind with a `PropRecord::sound_range` plays all the time, drawn or not.
struct PropSound {
    // In MONSOUND.DAT.
    std::int32_t number = 0;
    // It plays while the player is less than this far from the prop.
    float range = 0;
    // That of the prop. The sound comes from `height` above it.
    formats::Vec3 position;
    float height = 0;
    // `PlacedProp::object`. Scenery of the overworld, which has none, has a number of its own above all of those.
    std::uint32_t object = 0;

    bool operator==(const PropSound&) const = default;
};

std::optional<PropSound> sound_of(const formats::PropRecord& kind, const formats::Vec3& position, std::uint32_t object);

struct PlacedProps {
    std::vector<PlacedProp> props;
    std::vector<PropSound> sounds;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props whose kind has no model, which the game makes with nothing to draw.
    std::size_t without_model = 0;
    // Props of `props` that the game set down on the floor under them.
    std::size_t set_down = 0;
};

// A prop of a kind that the game puts on the floor (`PropRecord::Grounded`), and that the file has in the open space
// of `bsp`, is moved to where it comes to rest there (1.5C `0050e7e0`): see `resting_position`. A prop with nothing
// under it stays where the file has it.
PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models, const formats::LevelBsp& bsp);

// The bounding sphere the game uses for an object when it tests what the object is near or
// whether it is visible, in level units.
struct BoundingSphere {
    formats::Vec3 centre;
    float radius = 0;

    bool operator==(const BoundingSphere&) const = default;
};

// Transforms a model-space position by the model's world transform into world space, in world units.
formats::Vec3 world_position(const model::Matrix& transform, const formats::Vec3& in_model_space);

// The skinned vertex positions in `pose`, in model space, from which the game computes a model's bounds. Meshes named
// NOCOLL_, and the meshes of models so named, are excluded.
std::vector<formats::Vec3> bounds_vertices(const model::Drawable& drawable, const model::Pose& pose);

// The triangles that creatures collide with, three vertices each, of a model in `pose` with world transform
// `transform`, in world units. They come from the same meshes as the bounds.
std::vector<formats::Vec3> solid_triangles(const model::Drawable& drawable, const model::Pose& pose,
                                           const model::Matrix& transform);
// The height of the highest of `triangles` at a point, among those no higher than `max_height` there.
std::optional<float> surface_at(std::span<const formats::Vec3> triangles, float x, float z, float max_height);

// The bounding sphere of a model with world transform `transform`, as the game computes it when it places the object
// (`004691e0`): around the world-space bounding box of the vertices from `bounds_vertices`. A model without such
// vertices has no sphere.
std::optional<BoundingSphere> bounding_sphere_of(std::span<const formats::Vec3> bounds_vertices,
                                                 const model::Matrix& transform);
std::optional<BoundingSphere> bounding_sphere_of(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform);

// The world-space position of a bone of a model in `pose` with world transform `transform`, in
// world units (`00473340`). Nothing when the file's first model has no bone of that name.
std::optional<formats::Vec3> bone_world_position(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform, std::string_view bone);

} // namespace odl::level
