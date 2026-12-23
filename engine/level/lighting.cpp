#include "engine/level/lighting.h"

#include "engine/level/props.h"
#include "engine/model/placement.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>

namespace odl::level {

namespace {

using formats::LevelBsp;
using formats::Vec3;

// A light's range is its radius in the file times this, in world units.
constexpr float range_per_radius = 20.0F;
// One world unit: a light that reaches less far is summed as if it reached this far.
constexpr float least_range = 1.0F / world_units_per_level_unit;
constexpr float main_light_in_ambient = 0.33F;
constexpr float ambient_under_a_special_light = 0.7F;
// The height, in world units, of a prop whose kind has no size of its own.
constexpr float height_without_a_size = 512.0F;

// A model is tried when its box comes this near the box of the two points.
constexpr float box_slack = 8.0F;
// A point this near a plane is on neither side of it.
constexpr float plane_slack = 0.001F;

Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3 operator*(const Vec3& a, float scale) {
    return {a.x * scale, a.y * scale, a.z * scale};
}

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

struct Stretch {
    Vec3 from;
    Vec3 to;
};

bool boxes_meet(const LevelBsp::Model& model, const Stretch& stretch) {
    const auto apart = [](float a, float b, float lowest, float highest) {
        return std::min(a, b) - box_slack > highest || std::max(a, b) + box_slack < lowest;
    };
    return !apart(stretch.from.x, stretch.to.x, model.mins.x + model.origin.x, model.maxs.x + model.origin.x) &&
           !apart(stretch.from.y, stretch.to.y, model.mins.y + model.origin.y, model.maxs.y + model.origin.y) &&
           !apart(stretch.from.z, stretch.to.z, model.mins.z + model.origin.z, model.maxs.z + model.origin.z);
}

// Follows the stretch down the tree, cut in two wherever it crosses a node's plane, the part it
// starts with first. Gives how much of the whole stretch lies before the first solid leaf, with
// `starts` and `ends` saying where on the whole this piece lies. A tree is no deeper than it has
// nodes, which stops a file whose nodes lead back to themselves.
std::optional<float> first_solid(const LevelBsp& bsp, std::int32_t node, const Stretch& stretch, float starts,
                                 float ends, std::size_t depth) {
    if (node < 0) {
        const auto leaf = static_cast<std::size_t>(-(static_cast<std::int64_t>(node) + 1));
        const bool solid = leaf < bsp.leaves.size() && bsp.leaves[leaf].contents == LevelBsp::ClipNode::solid;
        return solid ? std::optional(starts) : std::nullopt;
    }
    const auto index = static_cast<std::size_t>(node);
    if (index >= bsp.nodes.size() || depth > bsp.nodes.size()) {
        return std::nullopt;
    }
    const auto& split = bsp.nodes[index];
    if (split.plane < 0 || static_cast<std::size_t>(split.plane) >= bsp.planes.size()) {
        return std::nullopt;
    }
    const auto& plane = bsp.planes[static_cast<std::size_t>(split.plane)];
    const float from = dot(stretch.from, plane.normal) - plane.distance;
    const float to = dot(stretch.to, plane.normal) - plane.distance;
    const int in_front = (from > plane_slack ? 1 : 0) + (to > plane_slack ? 1 : 0);
    const int behind = (from < -plane_slack ? 1 : 0) + (to < -plane_slack ? 1 : 0);
    if (behind == 0) {
        return first_solid(bsp, split.children[0], stretch, starts, ends, depth + 1);
    }
    if (in_front == 0) {
        return first_solid(bsp, split.children[1], stretch, starts, ends, depth + 1);
    }
    const float share = from / (from - to);
    const Vec3 crossing = stretch.from + (stretch.to - stretch.from) * share;
    const float crosses = starts + (ends - starts) * share;
    const bool starts_behind = from < -plane_slack;
    if (const auto found = first_solid(bsp, split.children[starts_behind ? 1 : 0], {stretch.from, crossing}, starts,
                                       crosses, depth + 1)) {
        return found;
    }
    return first_solid(bsp, split.children[starts_behind ? 0 : 1], {crossing, stretch.to}, crosses, ends, depth + 1);
}

// The same of every model of the level. A model that has moved is asked from where the two
// points are in the file (`0044df80`).
std::optional<float> first_solid(const LevelBsp& bsp, const Vec3& from, const Vec3& to,
                                 std::span<const ModelPlacement> placements) {
    std::optional<float> first;
    for (std::size_t i = 0; i < bsp.models.size(); ++i) {
        const auto& model = bsp.models[i];
        const Stretch stretch =
            i < placements.size() ? Stretch{placements[i].in_the_file(from), placements[i].in_the_file(to)}
                                  : Stretch{from, to};
        if (!boxes_meet(model, stretch)) {
            continue;
        }
        const auto found = first_solid(bsp, model.head_nodes[0],
                                       {stretch.from - model.origin, stretch.to - model.origin}, 0.0F, 1.0F, 0);
        if (found && (!first || *found < *first)) {
            first = found;
        }
    }
    return first;
}

// The lights of a prop's kind that fall on walls, or those that fall on things, each with its
// place in level units.
std::vector<std::pair<data::PropLight, Vec3>> lights_of(const data::PropLightTable& table, const PlacedProp& prop,
                                                        const formats::PropRecord& kind, const BonePlace& bone_place,
                                                        bool on_walls) {
    const float height = (kind.flags & formats::PropRecord::Sized) != 0 ? kind.height : height_without_a_size;
    const float angle = prop.angles.y / model::angle_units_per_turn * 2.0F * std::numbers::pi_v<float>;
    const Vec3 ahead{std::sin(angle), 0.0F, std::cos(angle)};
    const Vec3 aside{std::cos(angle), 0.0F, -std::sin(angle)};
    std::vector<std::pair<data::PropLight, Vec3>> found;
    for (const auto& light : table.of(prop.kind, kind.emitter > 0)) {
        if (light.on_walls != on_walls) {
            continue;
        }
        Vec3 bone;
        if (!light.bone.empty()) {
            const auto place = bone_place(light.bone);
            if (!place) {
                continue;
            }
            bone = *place;
        }
        const Vec3 place = bone * light.of_bone + prop.position * light.of_prop + light.offset +
                           Vec3{0.0F, light.rise_by_height * height, 0.0F} + ahead * light.ahead + aside * light.aside;
        found.emplace_back(light, place * (1.0F / world_units_per_level_unit));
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
                                       const formats::PropRecord& kind, const BonePlace& bone_place) {
    std::vector<PointLight> made;
    for (const auto& [light, place] : lights_of(table, prop, kind, bone_place, false)) {
        made.push_back({place,
                        light.range / world_units_per_level_unit,
                        {static_cast<float>(light.colour[0]) / 255.0F, static_cast<float>(light.colour[1]) / 255.0F,
                         static_cast<float>(light.colour[2]) / 255.0F},
                        false});
    }
    return made;
}

std::vector<WallLight> wall_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                   const formats::PropRecord& kind, const BonePlace& bone_place) {
    std::vector<WallLight> made;
    for (const auto& [light, place] : lights_of(table, prop, kind, bone_place, true)) {
        made.push_back({place, light.range / world_units_per_level_unit, light.colour});
    }
    return made;
}

bool sees(const formats::LevelBsp& bsp, const Vec3& from, const Vec3& to,
          std::span<const ModelPlacement> placements) {
    return !first_solid(bsp, from, to, placements);
}

Vec3 reached(const formats::LevelBsp& bsp, const Vec3& from, const Vec3& to,
             std::span<const ModelPlacement> placements) {
    const auto stopped = first_solid(bsp, from, to, placements);
    return stopped ? from + (to - from) * *stopped : to;
}

ObjectLighting lighting_of(std::span<const PointLight> lights, const formats::LevelBsp& bsp, const Vec3& centre,
                           float radius, const data::LightFactors& factors,
                           std::span<const ModelPlacement> placements) {
    struct Reaching {
        std::size_t source = 0;
        float range = 0;
        Colour at_centre{};
        float strength = 0;
    };
    std::vector<Reaching> reaching;
    for (std::size_t i = 0; i < lights.size(); ++i) {
        const auto& light = lights[i];
        const Vec3 away = light.position - centre;
        const float distance = std::sqrt(dot(away, away));
        const bool reaches = distance - radius < light.range;
        if (!reaches || (light.hidden_by_walls && !sees(bsp, light.position, centre, placements))) {
            continue;
        }
        Reaching found{i, std::max(light.range, least_range), {}, 0};
        const float left = std::max(found.range - distance, 0.0F);
        for (std::size_t channel = 0; channel < 3; ++channel) {
            found.at_centre[channel] = left * light.colour[channel] / found.range;
        }
        found.strength = std::sqrt(found.at_centre[0] * found.at_centre[0] + found.at_centre[1] * found.at_centre[1] +
                                   found.at_centre[2] * found.at_centre[2]);
        reaching.push_back(found);
    }
    std::stable_sort(reaching.begin(), reaching.end(),
                     [](const Reaching& a, const Reaching& b) { return a.strength > b.strength; });
    const auto special = std::find_if(reaching.begin(), reaching.end(),
                                      [&](const Reaching& found) { return lights[found.source].special; });
    const bool special_main = special != reaching.end();
    if (special_main) {
        std::rotate(reaching.begin(), special, special + 1);
    }
    reaching.resize(std::min(reaching.size(), lights_on_a_thing + (special_main ? 1 : 0)));

    ObjectLighting lighting;
    for (const auto& found : reaching) {
        const auto& colour = lights[found.source].colour;
        lighting.lights.push_back(
            {found.source, found.range, {colour[0] * factors.lit, colour[1] * factors.lit, colour[2] * factors.lit}});
    }
    // The strongest of the lights that are not special gives its share of ambient light, and a
    // special main light a smaller one besides.
    const float share = main_light_in_ambient * factors.ambient;
    const auto add_ambient = [&lighting](const Colour& at_centre, float of_it) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            lighting.ambient[channel] += at_centre[channel] * of_it;
        }
    };
    if (special_main) {
        const auto& main = reaching.front().at_centre;
        add_ambient(main, share * ambient_under_a_special_light);
        lighting.highlight = {main[0] * factors.highlight, main[1] * factors.highlight, main[2] * factors.highlight};
    }
    if (reaching.size() > (special_main ? 1U : 0U)) {
        add_ambient(reaching[special_main ? 1 : 0].at_centre, share);
    }
    return lighting;
}

} // namespace odl::level
