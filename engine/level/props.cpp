#include "engine/level/props.h"

#include "engine/level/floor.h"
#include "engine/model/world_transform.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace odl::level {

namespace {

constexpr std::string_view excluded_from_bounds = "NOCOLL_";

// The file's Z is the world's up axis (Y) and its Y the world's -Z.
formats::Vec3 to_world_axes(const formats::Vec3& in_the_file) {
    return {in_the_file.x, in_the_file.z, -in_the_file.y};
}

std::optional<formats::Vec3> set_down(const formats::LevelBsp& bsp, const formats::Vec3& position) {
    constexpr float units = world_units_per_level_unit;
    const formats::Vec3 in_level_units{position.x / units, position.y / units, position.z / units};
    if (!in_open_space(bsp, in_level_units)) {
        return std::nullopt;
    }
    const auto rest = resting_position(bsp, in_level_units);
    return rest ? std::optional(formats::Vec3{rest->x * units, rest->y * units, rest->z * units}) : std::nullopt;
}

} // namespace

PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models, const formats::LevelBsp& bsp) {
    PlacedProps placed;
    for (const auto& object : objects.objects) {
        if (object.kind != formats::LevelObjects::Kind::Prop) {
            continue;
        }
        if (object.number == 0 || object.number > kinds.count()) {
            ++placed.refused;
            continue;
        }
        const auto kind = formats::PropRecord::parse(kinds.record(object.number));
        if (kind.model <= 0) {
            ++placed.without_model;
            continue;
        }
        const auto number = static_cast<std::size_t>(kind.model);
        if (number >= models.models.size() || models.models[number].file.empty()) {
            ++placed.refused;
            continue;
        }
        auto position = object.position;
        if ((kind.flags & formats::PropRecord::Grounded) != 0 && (object.options[3] & prop_keeps_its_place) == 0) {
            if (const auto rest = set_down(bsp, position)) {
                position = *rest;
                ++placed.set_down;
            }
        }
        const auto second = static_cast<std::size_t>(std::max<std::int16_t>(kind.second_model, 0));
        const bool has_second = second != 0 && second < models.models.size() && !models.models[second].file.empty();
        placed.props.push_back({object.number, number, position, object.angles,
                                model::world_transform(position, object.angles, models.models[number].scale),
                                object.options[0] != 0 || (kind.flags & formats::PropRecord::StartsOff) != 0,
                                has_second ? std::optional(second) : std::nullopt, object.options[0] != 0});
    }
    return placed;
}

std::vector<formats::Vec3> bounds_vertices(const model::Drawable& drawable, const model::Pose& pose) {
    std::vector<formats::Vec3> bounds_vertices;
    for (std::size_t i = 0; i < drawable.meshes.size(); ++i) {
        const auto& mesh = drawable.meshes[i];
        const bool of_a_model_left_out = mesh.model < drawable.models.size() &&
                                         drawable.models[mesh.model].name.starts_with(excluded_from_bounds);
        if (mesh.name.starts_with(excluded_from_bounds) || of_a_model_left_out) {
            continue;
        }
        for (const auto& vertex : drawable.skinned_vertices(pose, i)) {
            bounds_vertices.push_back(vertex.position);
        }
    }
    return bounds_vertices;
}

std::optional<BoundingSphere> bounding_sphere_of(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform) {
    return bounding_sphere_of(bounds_vertices(drawable, pose), transform);
}

std::optional<BoundingSphere> bounding_sphere_of(std::span<const formats::Vec3> bounds_vertices,
                                                 const model::Matrix& transform) {
    if (bounds_vertices.empty()) {
        return std::nullopt;
    }
    constexpr float most = std::numeric_limits<float>::max();
    formats::Vec3 least{most, most, most};
    formats::Vec3 greatest{-most, -most, -most};
    for (const auto& vertex : bounds_vertices) {
        const auto at = model::transform_point(transform, vertex);
        least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
        greatest = {std::max(greatest.x, at.x), std::max(greatest.y, at.y), std::max(greatest.z, at.z)};
    }
    const formats::Vec3 across{greatest.x - least.x, greatest.y - least.y, greatest.z - least.z};
    const auto centre = to_world_axes(
        {(least.x + greatest.x) / 2.0F, (least.y + greatest.y) / 2.0F, (least.z + greatest.z) / 2.0F});
    return BoundingSphere{{centre.x / world_units_per_level_unit, centre.y / world_units_per_level_unit,
                           centre.z / world_units_per_level_unit},
                          std::sqrt(across.x * across.x + across.y * across.y + across.z * across.z) / 2.0F /
                              world_units_per_level_unit};
}

std::optional<formats::Vec3> bone_world_position(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform, std::string_view bone) {
    const auto in_the_file = drawable.bone_position(pose, bone);
    return in_the_file ? std::optional(world_position(transform, *in_the_file)) : std::nullopt;
}

formats::Vec3 world_position(const model::Matrix& transform, const formats::Vec3& in_model_space) {
    return to_world_axes(model::transform_point(transform, in_model_space));
}

} // namespace odl::level
