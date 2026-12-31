#include "engine/level/lighting.h"

#include "engine/level/props.h"
#include "engine/model/world_transform.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <ranges>
#include <utility>

namespace odl::level {

namespace {

using formats::LevelBsp;
using formats::Vec3;

// A light's range is its radius in the file times this, in world units.
constexpr float range_per_radius = 20.0F;
// One world unit: a light of a shorter range is summed as if it had this range.
constexpr float min_range = 1.0F / world_units_per_level_unit;
constexpr float main_light_in_ambient = 0.33F;
// Of a special main light: what an object takes of its ambient light, and the member that the player leads of the
// light itself.
constexpr float share_of_a_special_light = 0.7F;
// The height, in world units, of a prop whose kind has no size of its own.
constexpr float height_without_a_size = 512.0F;

// A model is tested when its bounding box comes this near the bounding box of the two points.
constexpr float box_margin = 8.0F;
// How far around a line `NearbyTrace` looks for the models to test the next lines with.
constexpr float nearby_reach = 256.0F;
// A point this near a plane is on neither side of it.
constexpr float plane_epsilon = 0.001F;

struct Stretch {
    Vec3 from;
    Vec3 to;
};

bool bounding_boxes_overlap(const LevelBsp::Model& model, const Stretch& stretch) {
    const auto apart = [](float a, float b, float lowest, float highest) {
        return std::min(a, b) - box_margin > highest || std::max(a, b) + box_margin < lowest;
    };
    return !apart(stretch.from.x, stretch.to.x, model.mins.x + model.origin.x, model.maxs.x + model.origin.x) &&
           !apart(stretch.from.y, stretch.to.y, model.mins.y + model.origin.y, model.maxs.y + model.origin.y) &&
           !apart(stretch.from.z, stretch.to.z, model.mins.z + model.origin.z, model.maxs.z + model.origin.z);
}

// Traces the line segment down the BSP tree, split at every node plane it crosses, the start side first. Returns the
// fraction of the whole segment that lies before the first solid leaf. `starts` and `ends` are the fractions of the
// whole at which this piece starts and ends.
std::optional<float> first_solid(const LevelBsp& bsp, std::int32_t node, const Stretch& stretch, float starts,
                                 float ends) {
    if (node < 0) {
        const auto leaf = static_cast<std::size_t>(-(static_cast<std::int64_t>(node) + 1));
        const bool solid = leaf < bsp.leaves.size() && bsp.leaves[leaf].contents == LevelBsp::ClipNode::solid;
        return solid ? std::optional(starts) : std::nullopt;
    }
    const auto index = static_cast<std::size_t>(node);
    if (index >= bsp.nodes.size()) {
        return std::nullopt;
    }
    const auto& split = bsp.nodes[index];
    if (split.plane < 0 || static_cast<std::size_t>(split.plane) >= bsp.planes.size()) {
        return std::nullopt;
    }
    const auto& plane = bsp.planes[static_cast<std::size_t>(split.plane)];
    const float from = dot(stretch.from, plane.normal) - plane.distance;
    const float to = dot(stretch.to, plane.normal) - plane.distance;
    const int in_front = (from > plane_epsilon ? 1 : 0) + (to > plane_epsilon ? 1 : 0);
    const int behind = (from < -plane_epsilon ? 1 : 0) + (to < -plane_epsilon ? 1 : 0);
    if (behind == 0) {
        return first_solid(bsp, split.children[0], stretch, starts, ends);
    }
    if (in_front == 0) {
        return first_solid(bsp, split.children[1], stretch, starts, ends);
    }
    const float share = from / (from - to);
    const Vec3 crossing = stretch.from + (stretch.to - stretch.from) * share;
    const float crosses = starts + (ends - starts) * share;
    const bool starts_behind = from < -plane_epsilon;
    if (const auto found = first_solid(bsp, split.children[starts_behind ? 1 : 0], {stretch.from, crossing}, starts,
                                       crosses)) {
        return found;
    }
    return first_solid(bsp, split.children[starts_behind ? 0 : 1], {crossing, stretch.to}, crosses, ends);
}

// The same for one model of the level. For a model that has moved, the two points are transformed into the space of
// its file (`0044df80`).
std::optional<float> first_solid_of(const LevelBsp& bsp, std::size_t number, const Vec3& from, const Vec3& to,
                                    std::span<const ModelPlacement> placements) {
    const auto& model = bsp.models[number];
    const Stretch stretch = number < placements.size()
                                ? Stretch{placements[number].to_model(from), placements[number].to_model(to)}
                                : Stretch{from, to};
    if (!bounding_boxes_overlap(model, stretch)) {
        return std::nullopt;
    }
    return first_solid(bsp, model.head_nodes[0], {stretch.from - model.origin, stretch.to - model.origin}, 0.0F,
                       1.0F);
}

std::optional<float> nearer(const std::optional<float>& a, const std::optional<float>& b) {
    return !a || (b && *b < *a) ? b : a;
}

std::optional<float> first_solid(const LevelBsp& bsp, const Vec3& from, const Vec3& to,
                                 std::span<const ModelPlacement> placements) {
    std::optional<float> first;
    for (std::size_t i = 0; i < bsp.models.size(); ++i) {
        first = nearer(first, first_solid_of(bsp, i, from, to, placements));
    }
    return first;
}

// Whether `bounding_boxes_overlap` can hold for a line within a box, where the model stands.
bool may_reach(const LevelBsp::Model& model, const ModelPlacement& placement, const Vec3& low, const Vec3& high) {
    const Vec3 centre = placement.to_model((low + high) * 0.5F);
    const Vec3 half = (high - low) * 0.5F;
    const auto along = [&](std::size_t axis) {
        const auto& rotation = placement.rotation;
        return std::abs(rotation[axis]) * half.x + std::abs(rotation[axis + 3]) * half.y +
               std::abs(rotation[axis + 6]) * half.z;
    };
    const Vec3 around{along(0), along(1), along(2)};
    return bounding_boxes_overlap(model, {centre - around, centre + around});
}

// The position of an anchor of a prop's kind, in world units. Empty when the anchor is a bone that the prop's model
// does not have.
std::optional<Vec3> position_of(const data::PropAnchor& anchor, const PlacedProp& prop,
                                const formats::PropRecord& kind, const BonePosition& bone_position) {
    const float height = (kind.flags & formats::PropRecord::Sized) != 0 ? kind.height : height_without_a_size;
    const float angle = prop.angles.y / model::angle_units_per_turn * 2.0F * std::numbers::pi_v<float>;
    const Vec3 ahead{std::sin(angle), 0.0F, std::cos(angle)};
    const Vec3 aside{std::cos(angle), 0.0F, -std::sin(angle)};
    Vec3 bone;
    if (!anchor.bone.empty()) {
        const auto place = bone_position(anchor.bone);
        if (!place) {
            return std::nullopt;
        }
        bone = *place;
    }
    return bone * anchor.of_bone + prop.position * anchor.of_prop + anchor.offset +
           Vec3{0.0F, anchor.rise_by_height * height, 0.0F} + ahead * anchor.ahead + aside * anchor.aside;
}

// Either the wall lights or the object lights of a prop's kind, each with its position in level units.
std::vector<std::pair<data::PropLight, Vec3>> lights_of(const data::PropLightTable& table, const PlacedProp& prop,
                                                        const formats::PropRecord& kind,
                                                        const BonePosition& bone_position,
                                                        bool on_walls) {
    std::vector<std::pair<data::PropLight, Vec3>> found;
    for (const auto& light : table.of(prop.kind, kind.emitter > 0)) {
        if (light.on_walls != on_walls) {
            continue;
        }
        if (const auto place = position_of(light, prop, kind, bone_position)) {
            found.emplace_back(light, *place * (1.0F / world_units_per_level_unit));
        }
    }
    return found;
}

} // namespace

std::vector<PointLight> point_lights(const formats::LevelLights& lights) {
    std::vector<PointLight> made;
    made.reserve(lights.lights.size());
    for (const auto& light : lights.lights) {
        made.push_back({light.position,
                        light.radius * range_per_radius / world_units_per_level_unit,
                        {static_cast<float>(light.colour[0]) / 255.0F, static_cast<float>(light.colour[1]) / 255.0F,
                         static_cast<float>(light.colour[2]) / 255.0F}});
    }
    return made;
}

std::vector<PointLight> carried_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                       const formats::PropRecord& kind, const BonePosition& bone_position) {
    std::vector<PointLight> made;
    for (const auto& [light, place] : lights_of(table, prop, kind, bone_position, false)) {
        made.push_back({place,
                        light.range / world_units_per_level_unit,
                        {static_cast<float>(light.colour[0]) / 255.0F, static_cast<float>(light.colour[1]) / 255.0F,
                         static_cast<float>(light.colour[2]) / 255.0F},
                        false});
    }
    return made;
}

std::vector<WallLight> wall_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                   const formats::PropRecord& kind, const BonePosition& bone_position) {
    std::vector<WallLight> made;
    for (const auto& [light, place] : lights_of(table, prop, kind, bone_position, true)) {
        made.push_back({place, light.range / world_units_per_level_unit, light.colour});
    }
    return made;
}

std::optional<CarriedEmitter> carried_emitter(const data::PropLightTable& table, const PlacedProp& prop,
                                              const formats::PropRecord& kind, const BonePosition& bone_position) {
    const auto setup = table.emitter_setup(kind.emitter);
    if (!setup) {
        return std::nullopt;
    }
    const auto position = position_of(table.emitter_anchor(prop.kind), prop, kind, bone_position);
    return position ? std::optional(CarriedEmitter{*position, *setup}) : std::nullopt;
}

bool has_line_of_sight(const formats::LevelBsp& bsp, const Vec3& from, const Vec3& to,
                       std::span<const ModelPlacement> placements) {
    return !first_solid(bsp, from, to, placements);
}

Vec3 trace(const formats::LevelBsp& bsp, const Vec3& from, const Vec3& to,
           std::span<const ModelPlacement> placements) {
    const auto stopped = first_solid(bsp, from, to, placements);
    return stopped ? from + (to - from) * *stopped : to;
}

Vec3 NearbyTrace::operator()(const Vec3& from, const Vec3& to) {
    const auto within = [&](const Vec3& point) {
        return point.x >= low_.x && point.y >= low_.y && point.z >= low_.z && point.x <= high_.x &&
               point.y <= high_.y && point.z <= high_.z;
    };
    if (!looked_ || !within(from) || !within(to)) {
        looked_ = true;
        const Vec3 around{nearby_reach, nearby_reach, nearby_reach};
        low_ = Vec3{std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z)} - around;
        high_ = Vec3{std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z)} + around;
        nearby_.clear();
        for (std::size_t i = 0; i < bsp_->models.size(); ++i) {
            if (may_reach(bsp_->models[i], i < placements_.size() ? placements_[i] : ModelPlacement{}, low_, high_)) {
                nearby_.push_back(i);
            }
        }
    }
    std::optional<float> stopped;
    for (const auto number : nearby_) {
        stopped = nearer(stopped, first_solid_of(*bsp_, number, from, to, placements_));
    }
    return stopped ? from + (to - from) * *stopped : to;
}

std::optional<LightAtCentre> light_at(const Vec3& position, float range, const Colour& colour, const Vec3& centre,
                                      float radius, float min_range) {
    const float distance = formats::length(position - centre);
    if (!(distance - radius < range)) {
        return std::nullopt;
    }
    LightAtCentre light{std::max(range, min_range), {}, 0.0F};
    const float left = std::max(light.range - distance, 0.0F);
    float squares = 0.0F;
    for (std::size_t channel = 0; channel < 3; ++channel) {
        light.colour[channel] = left * colour[channel] / light.range;
        squares += light.colour[channel] * light.colour[channel];
    }
    light.strength = std::sqrt(squares);
    return light;
}

std::vector<InReach> lights_in_reach(std::span<const PointLight> lights, const formats::LevelBsp& bsp,
                                     const Vec3& centre, float radius, std::span<const ModelPlacement> placements) {
    std::vector<InReach> in_reach;
    for (std::size_t i = 0; i < lights.size(); ++i) {
        const auto& light = lights[i];
        if (light_at(light.position, light.range, light.colour, centre, radius, min_range)) {
            const bool sees = !light.occluded_by_walls || has_line_of_sight(bsp, light.position, centre, placements);
            in_reach.push_back({i, sees ? 1.0F : 0.0F});
        }
    }
    return in_reach;
}

void fade(std::vector<InReach>& now, std::span<const InReach> before, float seconds) {
    const float step = seconds / seconds_to_fade;
    for (auto& light : now) {
        if (const auto was = std::ranges::find(before, light.source, &InReach::source); was != before.end()) {
            light.share = std::clamp(light.share, was->share - step, was->share + step);
        }
    }
}

ObjectLighting lighting_by(std::span<const InReach> in_reach, std::span<const PointLight> lights, const Vec3& centre,
                           float radius, const data::LightFactors& factors, bool leads) {
    struct Reaching {
        std::size_t source = 0;
        Colour colour{};
        LightAtCentre at_centre;
        bool special = false;
    };
    std::vector<Reaching> reaching;
    for (const auto& [source, share] : in_reach) {
        const auto& light = lights[source];
        const Colour colour{light.colour[0] * share, light.colour[1] * share, light.colour[2] * share};
        const auto found = light_at(light.position, light.range, colour, centre, radius, min_range);
        if (found && share > 0.0F) {
            reaching.push_back({source, colour, *found, light.special});
        }
    }
    ObjectLighting lighting;
    if (reaching.empty()) {
        return lighting;
    }
    std::ranges::stable_sort(reaching, std::ranges::greater{},
                             [](const Reaching& light) { return light.at_centre.strength; });
    if (const auto special = std::ranges::find(reaching, true, &Reaching::special); special != reaching.end()) {
        std::rotate(reaching.begin(), special, special + 1);
    }
    for (const auto& [source, colour, at_centre, special] : reaching) {
        lighting.lights.push_back(
            {source, at_centre.range,
             {colour[0] * factors.diffuse, colour[1] * factors.diffuse, colour[2] * factors.diffuse}});
    }
    // A special main light adds a smaller share of ambient light, on top of that of the other lights. For the other
    // lights, each channel takes the maximum over them, not the value of the strongest light, so that nothing jumps
    // when another light becomes the strongest.
    const auto& first = reaching.front();
    if (first.special && leads) {
        for (auto& channel : lighting.lights.front().colour) {
            channel *= share_of_a_special_light;
        }
    }
    Colour most{};
    for (const auto& light : reaching | std::views::drop(first.special ? 1 : 0)) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            most[channel] = std::max(most[channel], light.at_centre.colour[channel]);
        }
    }
    const float share = main_light_in_ambient * factors.ambient;
    for (std::size_t channel = 0; channel < 3; ++channel) {
        lighting.ambient[channel] = most[channel] * share;
        if (first.special) {
            lighting.ambient[channel] +=
                first.at_centre.colour[channel] * share * (leads ? 1.0F : share_of_a_special_light);
            lighting.specular[channel] = first.at_centre.colour[channel] * factors.specular;
        }
    }
    return lighting;
}

ObjectLighting lighting_of(std::span<const PointLight> lights, const formats::LevelBsp& bsp, const Vec3& centre,
                           float radius, const data::LightFactors& factors,
                           std::span<const ModelPlacement> placements) {
    return lighting_by(lights_in_reach(lights, bsp, centre, radius, placements), lights, centre, radius, factors);
}

} // namespace odl::level
