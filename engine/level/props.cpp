#include "engine/level/props.h"

#include "engine/level/floor.h"
#include "engine/model/world_transform.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace odl::level {

namespace {

constexpr std::string_view no_collision_prefix = "NOCOLL_";

bool collides(const model::Drawable& drawable, const model::Mesh& mesh) {
    const bool is_in_collisionless_model = mesh.model < drawable.models.size() &&
                                           drawable.models[mesh.model].name.starts_with(no_collision_prefix);
    return !mesh.name.starts_with(no_collision_prefix) && !is_in_collisionless_model;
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

std::optional<std::size_t> second_model_of(const formats::PropRecord& kind, const data::ModelTable& models) {
    const auto second = static_cast<std::size_t>(std::max<std::int16_t>(kind.second_model, 0));
    const bool has_second_model = second != 0 && second < models.models.size() && !models.models[second].file.empty();
    return has_second_model ? std::optional(second) : std::nullopt;
}

// 1.5C `00454300`, Steam `00468ed0`.
std::optional<PropSound> sound_of(const formats::PropRecord& kind, const formats::Vec3& position,
                                  std::uint32_t object) {
    if (kind.sound <= 0 || kind.sound_range <= 0) {
        return std::nullopt;
    }
    return PropSound{kind.sound, static_cast<float>(kind.sound_range), position, kind.middle(), object};
}

PlacedProps placed_props(const formats::LevelObjects& objects, const formats::RecordTable& kinds,
                         const data::ModelTable& models, const formats::LevelBsp& bsp) {
    PlacedProps placed;
    std::uint32_t object_number = 0;
    for (const auto& object : objects.objects) {
        ++object_number;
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
        if ((kind.flags & formats::PropRecord::Grounded) != 0 && (object.options[3] & prop_keeps_place) == 0) {
            if (const auto rest = set_down(bsp, position)) {
                position = *rest;
                ++placed.set_down;
            }
        }
        placed.props.push_back({object.number, number, position, object.angles,
                                model::world_transform(position, object.angles, models.models[number].scale),
                                object.options[0] != 0 || (kind.flags & formats::PropRecord::StartsOff) != 0,
                                second_model_of(kind, models), object.options[0] != 0,
                                object_number, object.options[2] != 0, object.options[1] != 0,
                                (object.options[3] & prop_is_used_unseen) != 0});
        if (const auto sound = sound_of(kind, position, object_number)) {
            placed.sounds.push_back(*sound);
        }
    }
    return placed;
}

std::vector<formats::Vec3> bounds_vertices(const model::Drawable& drawable, const model::Pose& pose) {
    std::vector<formats::Vec3> bounds_vertices;
    for (std::size_t i = 0; i < drawable.meshes.size(); ++i) {
        if (!collides(drawable, drawable.meshes[i])) {
            continue;
        }
        for (const auto& vertex : drawable.skinned_vertices(pose, i)) {
            bounds_vertices.push_back(vertex.position);
        }
    }
    return bounds_vertices;
}

std::vector<formats::Vec3> solid_triangles(const model::Drawable& drawable, const model::Pose& pose,
                                           const model::Matrix& transform) {
    std::vector<formats::Vec3> corners;
    for (std::size_t i = 0; i < drawable.meshes.size(); ++i) {
        const auto& mesh = drawable.meshes[i];
        if (!collides(drawable, mesh)) {
            continue;
        }
        const auto vertices = drawable.skinned_vertices(pose, i);
        for (const auto index : mesh.indices) {
            corners.push_back(world_position(transform, vertices[index].position));
        }
    }
    return corners;
}

std::optional<float> surface_at(std::span<const formats::Vec3> triangles, float x, float z, float max_height) {
    std::optional<float> highest;
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
        const auto& a = triangles[i];
        const auto& b = triangles[i + 1];
        const auto& c = triangles[i + 2];
        const float area = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
        const float weight_b = ((x - a.x) * (c.z - a.z) - (c.x - a.x) * (z - a.z)) / area;
        const float weight_c = ((b.x - a.x) * (z - a.z) - (x - a.x) * (b.z - a.z)) / area;
        // Upright triangles have no area seen from above, and fail these.
        if (!(weight_b >= 0.0F && weight_c >= 0.0F && weight_b + weight_c <= 1.0F)) {
            continue;
        }
        const float height = a.y + weight_b * (b.y - a.y) + weight_c * (c.y - a.y);
        if (height <= max_height && (!highest || height > *highest)) {
            highest = height;
        }
    }
    return highest;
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
    constexpr float max_float = std::numeric_limits<float>::max();
    formats::Vec3 min_corner{max_float, max_float, max_float};
    formats::Vec3 max_corner{-max_float, -max_float, -max_float};
    for (const auto& vertex : bounds_vertices) {
        const auto at = model::transform_point(transform, vertex);
        min_corner = {std::min(min_corner.x, at.x), std::min(min_corner.y, at.y), std::min(min_corner.z, at.z)};
        max_corner = {std::max(max_corner.x, at.x), std::max(max_corner.y, at.y), std::max(max_corner.z, at.z)};
    }
    const auto centre =
        formats::to_world_axes({(min_corner.x + max_corner.x) / 2.0F, (min_corner.y + max_corner.y) / 2.0F,
                                (min_corner.z + max_corner.z) / 2.0F});
    return BoundingSphere{{centre.x / world_units_per_level_unit, centre.y / world_units_per_level_unit,
                           centre.z / world_units_per_level_unit},
                          length(max_corner - min_corner) / 2.0F / world_units_per_level_unit};
}

std::optional<formats::Vec3> bone_world_position(const model::Drawable& drawable, const model::Pose& pose,
                                                 const model::Matrix& transform, std::string_view bone) {
    const auto stored_position = drawable.bone_position(pose, bone);
    return stored_position ? std::optional(world_position(transform, *stored_position)) : std::nullopt;
}

formats::Vec3 world_position(const model::Matrix& transform, const formats::Vec3& in_model_space) {
    return formats::to_world_axes(model::transform_point(transform, in_model_space));
}

} // namespace odl::level
