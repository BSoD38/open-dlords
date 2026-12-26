#include "engine/level/floor.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace odl::level {

using formats::LevelBsp;
using formats::Vec3;

namespace {

constexpr std::size_t object_clip_hull = 1;
constexpr float lift_before_a_fall = 48.0F;
// A fall ends at the latest this far under the lowest point of a level.
constexpr float under_the_level = 16.0F;
constexpr float first_step_out_of_the_solid = 0.1F;
// The game doubles the step for as long as it takes; a way out of a level is no longer than this.
constexpr float last_step_out_of_the_solid = 65536.0F;

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 between(const Vec3& from, const Vec3& to, float share) {
    return {from.x + (to.x - from.x) * share, from.y + (to.y - from.y) * share, from.z + (to.z - from.z) * share};
}

const LevelBsp::Plane* plane_of(const LevelBsp& bsp, const LevelBsp::ClipNode& node) {
    return node.plane < 0 || static_cast<std::size_t>(node.plane) >= bsp.planes.size()
               ? nullptr
               : &bsp.planes[static_cast<std::size_t>(node.plane)];
}

// Whether a point is in the solid of the hull rooted at `node`. A tree is no deeper than it has
// nodes, which stops a file whose nodes form a cycle.
bool in_the_solid(const LevelBsp& bsp, std::int32_t node, const Vec3& point) {
    for (std::size_t depth = 0; node >= 0 && depth <= bsp.clip_nodes.size(); ++depth) {
        if (static_cast<std::size_t>(node) >= bsp.clip_nodes.size()) {
            return false;
        }
        const auto& split = bsp.clip_nodes[static_cast<std::size_t>(node)];
        const auto* plane = plane_of(bsp, split);
        if (plane == nullptr) {
            return false;
        }
        node = split.children[dot(point, plane->normal) - plane->distance >= 0.0F ? 0 : 1];
    }
    return node == LevelBsp::ClipNode::solid;
}

bool in_the_solid(const LevelBsp& bsp, const Vec3& point) {
    return std::any_of(bsp.models.begin(), bsp.models.end(), [&](const LevelBsp::Model& model) {
        return in_the_solid(bsp, model.head_nodes[object_clip_hull],
                            {point.x - model.origin.x, point.y - model.origin.y, point.z - model.origin.z});
    });
}

struct Crossed {
    const LevelBsp::Plane* plane = nullptr;
    bool from_the_front = false;
};

struct Met {
    // Nothing when the trace starts in the solid.
    std::optional<Crossed> plane;
};

// Traces a line segment down the hull's tree, the part it starts with first, and gives the
// plane it crossed last before it entered the solid.
std::optional<Met> first_solid(const LevelBsp& bsp, std::int32_t node, const Vec3& from, const Vec3& to,
                               std::optional<Crossed> crossed, std::size_t depth) {
    if (node < 0) {
        return node == LevelBsp::ClipNode::solid ? std::optional(Met{crossed}) : std::nullopt;
    }
    if (static_cast<std::size_t>(node) >= bsp.clip_nodes.size() || depth > bsp.clip_nodes.size()) {
        return std::nullopt;
    }
    const auto& split = bsp.clip_nodes[static_cast<std::size_t>(node)];
    const auto* plane = plane_of(bsp, split);
    if (plane == nullptr) {
        return std::nullopt;
    }
    const float at_start = dot(from, plane->normal) - plane->distance;
    const float at_end = dot(to, plane->normal) - plane->distance;
    if (at_start >= 0.0F && at_end >= 0.0F) {
        return first_solid(bsp, split.children[0], from, to, crossed, depth + 1);
    }
    if (at_start < 0.0F && at_end < 0.0F) {
        return first_solid(bsp, split.children[1], from, to, crossed, depth + 1);
    }
    const Vec3 crossing = between(from, to, at_start / (at_start - at_end));
    const bool from_the_front = at_start >= 0.0F;
    if (const auto met = first_solid(bsp, split.children[from_the_front ? 0 : 1], from, crossing, crossed, depth + 1)) {
        return met;
    }
    return first_solid(bsp, split.children[from_the_front ? 1 : 0], crossing, to, Crossed{plane, from_the_front},
                       depth + 1);
}

// Where a trace through open space ends: where it hits the solid of a model, or at its end.
struct Way {
    Vec3 end;
    bool hit_solid = false;
};

Way trace_through(const LevelBsp& bsp, const Vec3& from, const Vec3& to) {
    float share = 1.0F;
    bool hit_solid = false;
    for (const auto& model : bsp.models) {
        const Vec3 start{from.x - model.origin.x, from.y - model.origin.y, from.z - model.origin.z};
        const Vec3 end{to.x - model.origin.x, to.y - model.origin.y, to.z - model.origin.z};
        const auto met = first_solid(bsp, model.head_nodes[object_clip_hull], start, end, std::nullopt, 0);
        if (!met || !met->plane) {
            continue;
        }
        const auto& plane = *met->plane->plane;
        const float at_start = dot(start, plane.normal) - plane.distance;
        const float at_end = dot(end, plane.normal) - plane.distance;
        const float rest = met->plane->from_the_front ? rest_before_a_plane : -rest_before_a_plane;
        share = std::min(share, std::clamp((rest - at_start) / (at_end - at_start), 0.0F, 1.0F));
        hit_solid = true;
    }
    return {between(from, to, share), hit_solid};
}

std::optional<Vec3> out_of_the_solid(const LevelBsp& bsp, const Vec3& position) {
    if (!in_the_solid(bsp, position)) {
        return position;
    }
    for (float step = first_step_out_of_the_solid; step <= last_step_out_of_the_solid; step += step) {
        const std::array<Vec3, 6> tried{{{position.x + step, position.y, position.z},
                                         {position.x - step, position.y, position.z},
                                         {position.x, position.y, position.z + step},
                                         {position.x, position.y, position.z - step},
                                         {position.x, position.y + step, position.z},
                                         {position.x, position.y - step, position.z}}};
        const auto open = std::find_if(tried.begin(), tried.end(),
                                       [&](const Vec3& point) { return !in_the_solid(bsp, point); });
        if (open != tried.end()) {
            return *open;
        }
    }
    return std::nullopt;
}

} // namespace

bool in_open_space(const LevelBsp& bsp, const Vec3& point) {
    if (bsp.models.empty()) {
        return false;
    }
    std::int32_t node = bsp.models.front().head_nodes[object_clip_hull];
    for (std::size_t depth = 0; node >= 0 && depth <= bsp.clip_nodes.size(); ++depth) {
        if (static_cast<std::size_t>(node) >= bsp.clip_nodes.size()) {
            return false;
        }
        const auto& split = bsp.clip_nodes[static_cast<std::size_t>(node)];
        const auto* plane = plane_of(bsp, split);
        if (plane == nullptr) {
            return false;
        }
        node = split.children[dot(point, plane->normal) - plane->distance > 0.0F ? 0 : 1];
    }
    return node == LevelBsp::ClipNode::empty;
}

std::optional<Vec3> resting_position(const LevelBsp& bsp, const Vec3& position) {
    const auto start = out_of_the_solid(bsp, position);
    if (!start) {
        return std::nullopt;
    }
    const Vec3 lifted = trace_through(bsp, *start, {start->x, start->y + lift_before_a_fall, start->z}).end;
    float lowest = std::numeric_limits<float>::max();
    for (const auto& model : bsp.models) {
        lowest = std::min(lowest, model.origin.y + model.mins.y);
    }
    const auto fall = trace_through(bsp, lifted, {lifted.x, std::min(lowest, lifted.y) - under_the_level, lifted.z});
    return fall.hit_solid ? std::optional(fall.end) : std::nullopt;
}

} // namespace odl::level
