#include "engine/level/floor.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>

namespace odl::level {

using formats::LevelBsp;
using formats::Vec3;

namespace {

constexpr std::size_t object_clip_hull = 1;
constexpr float fall_lift = 48.0F;
// A fall ends no lower than this far below the lowest point of a level.
constexpr float below_level_margin = 16.0F;
constexpr float first_escape_step = 0.1F;
// The game keeps doubling the step until it is out. No way out of a level is longer than this.
constexpr float last_escape_step = 65536.0F;

Vec3 between(const Vec3& from, const Vec3& to, float share) {
    return from + (to - from) * share;
}

const LevelBsp::Plane* plane_of(const LevelBsp& bsp, const LevelBsp::ClipNode& node) {
    return node.plane < 0 || static_cast<std::size_t>(node.plane) >= bsp.planes.size()
               ? nullptr
               : &bsp.planes[static_cast<std::size_t>(node.plane)];
}

// The contents of the hull rooted at `node` where a point is. `in_front` compares the point's
// distance from a plane with 0.
template <typename Compare>
std::optional<std::int32_t> contents_at(const LevelBsp& bsp, std::int32_t node, const Vec3& point, Compare in_front) {
    while (node >= 0) {
        if (static_cast<std::size_t>(node) >= bsp.clip_nodes.size()) {
            return std::nullopt;
        }
        const auto& split = bsp.clip_nodes[static_cast<std::size_t>(node)];
        const auto* plane = plane_of(bsp, split);
        if (plane == nullptr) {
            return std::nullopt;
        }
        node = split.children[in_front(dot(point, plane->normal) - plane->distance, 0.0F) ? 0 : 1];
    }
    return node;
}

using Placements = std::span<const ModelPlacement>;

// A point in the space of the hull of a model that `placements` may have moved.
Vec3 to_hull_space(const LevelBsp& bsp, std::size_t model, const Vec3& point, Placements placements) {
    return (model < placements.size() ? placements[model].to_model(point) : point) - bsp.models[model].origin;
}

bool is_in_solid(const LevelBsp& bsp, const Vec3& point, Placements placements) {
    for (std::size_t i = 0; i < bsp.models.size(); ++i) {
        if (contents_at(bsp, bsp.models[i].head_nodes[object_clip_hull], to_hull_space(bsp, i, point, placements),
                        std::greater_equal<>{}) == LevelBsp::ClipNode::solid) {
            return true;
        }
    }
    return false;
}

struct Crossed {
    const LevelBsp::Plane* plane = nullptr;
    bool is_from_front = false;
};

struct Met {
    // Empty when the trace starts in the solid.
    std::optional<Crossed> plane;
};

// Traces a line segment down the hull's tree, the start side first, and returns the last plane it crossed before it
// entered the solid.
std::optional<Met> first_solid(const LevelBsp& bsp, std::int32_t node, Vec3 from, const Vec3& to,
                               std::optional<Crossed> crossed) {
    while (node >= 0) {
        if (static_cast<std::size_t>(node) >= bsp.clip_nodes.size()) {
            return std::nullopt;
        }
        const auto& split = bsp.clip_nodes[static_cast<std::size_t>(node)];
        const auto* plane = plane_of(bsp, split);
        if (plane == nullptr) {
            return std::nullopt;
        }
        const float at_start = dot(from, plane->normal) - plane->distance;
        const float at_end = dot(to, plane->normal) - plane->distance;
        const bool is_from_front = at_start >= 0.0F;
        // Neither comparison holds for a NaN.
        if ((at_start >= 0.0F && at_end >= 0.0F) || (at_start < 0.0F && at_end < 0.0F)) {
            node = split.children[is_from_front ? 0 : 1];
            continue;
        }
        const Vec3 crossing = between(from, to, at_start / (at_start - at_end));
        if (const auto met = first_solid(bsp, split.children[is_from_front ? 0 : 1], from, crossing, crossed)) {
            return met;
        }
        node = split.children[is_from_front ? 1 : 0];
        from = crossing;
        crossed = Crossed{plane, is_from_front};
    }
    return node == LevelBsp::ClipNode::solid ? std::optional(Met{crossed}) : std::nullopt;
}

} // namespace

Sweep sweep(const LevelBsp& bsp, const Vec3& from, const Vec3& to, Placements placements) {
    Sweep result{to, 1.0F, std::nullopt};
    for (std::size_t i = 0; i < bsp.models.size(); ++i) {
        const Vec3 start = to_hull_space(bsp, i, from, placements);
        const Vec3 end = to_hull_space(bsp, i, to, placements);
        const auto met = first_solid(bsp, bsp.models[i].head_nodes[object_clip_hull], start, end, std::nullopt);
        if (!met || !met->plane) {
            continue;
        }
        const auto& plane = *met->plane->plane;
        const float at_start = dot(start, plane.normal) - plane.distance;
        const float at_end = dot(end, plane.normal) - plane.distance;
        const float side = met->plane->is_from_front ? 1.0F : -1.0F;
        const float share =
            std::clamp((side * plane_rest_distance - at_start) / (at_end - at_start), 0.0F, 1.0F);
        if (!result.normal || share < result.share) {
            const auto normal = plane.normal * side;
            result.share = share;
            result.normal = i < placements.size() ? placements[i].to_world(normal) - placements[i].translation : normal;
        }
    }
    result.end = between(from, to, result.share);
    return result;
}

bool passes_through(const LevelBsp& bsp, std::size_t model, const ModelPlacement& placement, const Vec3& from,
                    const Vec3& to) {
    const auto& origin = bsp.models[model].origin;
    return first_solid(bsp, bsp.models[model].head_nodes[object_clip_hull], placement.to_model(from) - origin,
                       placement.to_model(to) - origin, std::nullopt)
        .has_value();
}

std::optional<Vec3> nearest_free_position(const LevelBsp& bsp, const Vec3& position, Placements placements) {
    if (!is_in_solid(bsp, position, placements)) {
        return position;
    }
    for (float step = first_escape_step; step <= last_escape_step; step += step) {
        const std::array<Vec3, 6> tried{{{position.x + step, position.y, position.z},
                                         {position.x - step, position.y, position.z},
                                         {position.x, position.y, position.z + step},
                                         {position.x, position.y, position.z - step},
                                         {position.x, position.y + step, position.z},
                                         {position.x, position.y - step, position.z}}};
        const auto open = std::find_if(tried.begin(), tried.end(),
                                       [&](const Vec3& point) { return !is_in_solid(bsp, point, placements); });
        if (open != tried.end()) {
            return *open;
        }
    }
    return std::nullopt;
}

bool in_open_space(const LevelBsp& bsp, const Vec3& point) {
    return !bsp.models.empty() &&
           contents_at(bsp, bsp.models.front().head_nodes[object_clip_hull], point, std::greater<>{}) ==
               LevelBsp::ClipNode::empty;
}

std::optional<Vec3> resting_position(const LevelBsp& bsp, const Vec3& position,
                                     std::span<const ModelPlacement> placements) {
    const auto start = nearest_free_position(bsp, position, placements);
    if (!start) {
        return std::nullopt;
    }
    const Vec3 lifted = sweep(bsp, *start, {start->x, start->y + fall_lift, start->z}, placements).end;
    float lowest = std::numeric_limits<float>::max();
    for (const auto& model : bsp.models) {
        lowest = std::min(lowest, model.origin.y + model.mins.y);
    }
    const auto fall =
        sweep(bsp, lifted, {lifted.x, std::min(lowest, lifted.y) - below_level_margin, lifted.z}, placements);
    return fall.normal ? std::optional(fall.end) : std::nullopt;
}

} // namespace odl::level
