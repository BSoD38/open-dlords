#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/data_tables.h"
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

// A level's walls are measured in level units, what stands in it in the world's.
inline constexpr float world_units_per_level_unit = 16.0F;

// A prop of a level's object file as the game makes it.
struct PlacedProp {
    // Its record of D6PROP.DAT and the number of its model in the model table.
    std::uint16_t kind = 0;
    std::size_t model = 0;
    // Where the level's file stands it and how it turns it, in the world's units and the game's
    // units of angle.
    formats::Vec3 position;
    formats::Vec3 angles;
    // From the axes of the model's file to where the prop stands, in the world's units from the
    // level's origin: see `model::placement`.
    model::Matrix placement = model::identity;
    // The game makes such a prop and does not draw it: one that its record hides, or of a kind
    // that starts switched off.
    bool hidden = false;

    bool operator==(const PlacedProp&) const = default;
};

struct PlacedProps {
    std::vector<PlacedProp> props;
    // Props the game refuses: of a kind its table does not have, or of a model it does not have.
    std::size_t refused = 0;
    // Props whose kind has no model, which the game makes with nothing to draw.
    std::size_t without_model = 0;
};

PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models);

// The ball the game takes an object for when it asks what the object is near or whether it is in
// view, in level units.
struct Ball {
    formats::Vec3 centre;
    float radius = 0;

    bool operator==(const Ball&) const = default;
};

// Where the vertices that the game measures a model by are in `posture`, in the axes of the
// model's file. A mesh named NOCOLL_, or of a model so named, is left out.
std::vector<formats::Vec3> measured_vertices(const model::Drawable& drawable, const model::Posture& posture);

// The ball of a model that stands at `placement`, as the game measures it when it places the
// object (`004691e0`): around the box of its measured vertices in the world. A model with
// nothing to measure has no ball.
std::optional<Ball> ball_of(std::span<const formats::Vec3> measured, const model::Matrix& placement);
std::optional<Ball> ball_of(const model::Drawable& drawable, const model::Posture& posture,
                            const model::Matrix& placement);

// Where a bone of a model that stands at `placement` in `posture` is in the world, in the world's
// units (`00473340`). Nothing when the file's first model has no bone of that name.
std::optional<formats::Vec3> bone_in_the_world(const model::Drawable& drawable, const model::Posture& posture,
                                               const model::Matrix& placement, std::string_view bone);

} // namespace odl::level
