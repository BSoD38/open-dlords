#include "engine/level/obstacles.h"

#include "engine/level/props.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace odl::level {

namespace {

using formats::MonsterRecord;
using formats::PropRecord;
using formats::Vec3;

// Two objects touch at this part of the sum of their radii (1.5C `004681c0`).
constexpr float touching = 0.7F;
// The widest creatures step over more than others: dragons out of the nests they lie in.
constexpr float step_for_its_width = 0.5F;
constexpr float usual_radius = 512.0F;
// Of a creature.
constexpr float usual_height = 1648.0F;

float flat_distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// A triangle cut off at two heights has at most five corners.
struct Outline {
    std::array<Vec3, 5> corners;
    std::size_t count = 0;
};

// Keeps of an outline what is over a height, or under it for a `side` of -1.
Outline cut(const Outline& outline, float height, float side) {
    Outline kept;
    for (std::size_t i = 0; i < outline.count; ++i) {
        const auto& a = outline.corners[i];
        const auto& b = outline.corners[(i + 1) % outline.count];
        const float over_a = (a.y - height) * side;
        const float over_b = (b.y - height) * side;
        if (over_a >= 0.0F) {
            kept.corners[kept.count++] = a;
        }
        if ((over_a > 0.0F && over_b < 0.0F) || (over_a < 0.0F && over_b > 0.0F)) {
            kept.corners[kept.count++] = a + (b - a) * (over_a / (over_a - over_b));
        }
    }
    return kept;
}

// Adds the outline of the part of `triangles` between two heights that is within `reach` of `centre`.
void add_outlines(std::vector<Obstacle>& obstacles, std::span<const Vec3> triangles, const Vec3& centre, float low,
                  float high, float reach) {
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
        const auto& a = triangles[i];
        const auto& b = triangles[i + 1];
        const auto& c = triangles[i + 2];
        if (std::max({a.y, b.y, c.y}) <= low || std::min({a.y, b.y, c.y}) >= high ||
            std::min({a.x, b.x, c.x}) > centre.x + reach || std::max({a.x, b.x, c.x}) < centre.x - reach ||
            std::min({a.z, b.z, c.z}) > centre.z + reach || std::max({a.z, b.z, c.z}) < centre.z - reach) {
            continue;
        }
        const auto outline = cut(cut({{a, b, c}, 3}, low, 1.0F), high, -1.0F);
        for (std::size_t j = 0; j < outline.count; ++j) {
            const Obstacle side{outline.corners[j], outline.corners[(j + 1) % outline.count]};
            if (side.distance_to(centre) <= reach) {
                obstacles.push_back(side);
            }
        }
    }
}

} // namespace

Body body_of(const MonsterRecord& kind) {
    if ((kind.flags & MonsterRecord::Passable) != 0 || kind.radius < 0) {
        return {};
    }
    if (kind.radius == 0) {
        return {usual_radius * touching, usual_height};
    }
    return {static_cast<float>(kind.radius) * touching, height_of(kind)};
}

float height_of(const MonsterRecord& kind) {
    return kind.radius != 0 && kind.height > 0 ? static_cast<float>(kind.height) : usual_height;
}

Body body_of(const PropRecord& kind) {
    if ((kind.flags & PropRecord::Passable) != 0) {
        return {};
    }
    const bool sized = (kind.flags & PropRecord::Sized) != 0;
    return {(sized ? kind.radius : usual_radius) * touching, sized ? kind.height * 2.0F : 1024.0F};
}

std::optional<SolidProp> solid_prop(const PropRecord& kind, const Vec3& position, const model::Drawable& drawable,
                                    const model::Pose& pose, const model::Matrix& transform) {
    const auto body = body_of(kind);
    if (body.radius <= 0.0F) {
        return std::nullopt;
    }
    SolidProp prop;
    if ((kind.flags & PropRecord::Round) != 0) {
        // The game has the whole height, which reaches through the floors over some. Creatures go
        // round a low one all the same.
        float top = position.y + usual_height;
        for (const auto& vertex : bounds_vertices(drawable, pose)) {
            top = std::max(top, world_position(transform, vertex).y);
        }
        prop.body = Body{body.radius, std::min(body.height, top - position.y)};
        prop.centre = position;
        prop.radius = body.radius;
        return prop;
    }
    prop.triangles = solid_triangles(drawable, pose, transform);
    if (prop.triangles.empty()) {
        return std::nullopt;
    }
    const auto [left, right] = std::ranges::minmax(prop.triangles, {}, &Vec3::x);
    const auto [near, far] = std::ranges::minmax(prop.triangles, {}, &Vec3::z);
    prop.centre = {(left.x + right.x) / 2.0F, position.y, (near.z + far.z) / 2.0F};
    prop.radius = std::hypot(right.x - left.x, far.z - near.z) / 2.0F;
    return prop;
}

float Obstacle::distance_to(const Vec3& place) const {
    const float x = to.x - from.x;
    const float z = to.z - from.z;
    const float squared = x * x + z * z;
    const float part =
        squared > 0.0F ? std::clamp(((place.x - from.x) * x + (place.z - from.z) * z) / squared, 0.0F, 1.0F) : 0.0F;
    return std::hypot(place.x - from.x - part * x, place.z - from.z - part * z);
}

void Obstacles::set_props(std::uint32_t block, std::vector<SolidProp> props) {
    constexpr float most = std::numeric_limits<float>::max();
    Block made{std::move(props), {most, 0.0F, most}, {-most, 0.0F, -most}};
    for (const auto& prop : made.props) {
        made.low = {std::min(made.low.x, prop.centre.x - prop.radius), 0.0F,
                    std::min(made.low.z, prop.centre.z - prop.radius)};
        made.high = {std::max(made.high.x, prop.centre.x + prop.radius), 0.0F,
                     std::max(made.high.z, prop.centre.z + prop.radius)};
    }
    blocks_.insert_or_assign(block, std::make_shared<const Block>(std::move(made)));
}

void Obstacles::set_creature(std::uint32_t number, const Body& body, const Vec3& position) {
    if (body.radius > 0.0F) {
        creatures_.insert_or_assign(number, Creature{body, position});
    }
}

std::optional<float> Obstacles::surface_at(float x, float z, float most) const {
    std::optional<float> highest;
    for (const auto& [number, block] : blocks_) {
        if (x < block->low.x || x > block->high.x || z < block->low.z || z > block->high.z) {
            continue;
        }
        for (const auto& prop : block->props) {
            if (flat_distance(prop.centre, {x, 0.0F, z}) > prop.radius) {
                continue;
            }
            const auto surface = level::surface_at(prop.triangles, x, z, most);
            if (surface && (!highest || *surface > *highest)) {
                highest = surface;
            }
        }
    }
    return highest;
}

std::vector<Obstacle> Obstacles::around(std::uint32_t number, const Body& body, const Vec3& feet, float highest_step,
                                        float reach) const {
    std::vector<Obstacle> obstacles;
    if (body.radius <= 0.0F) {
        return obstacles;
    }
    const float far = body.radius + reach;
    const auto add = [&](const Body& other, const Vec3& position) {
        if (flat_distance(feet, position) <= far + other.radius && feet.y < position.y + other.height &&
            position.y < feet.y + body.height) {
            obstacles.push_back({position, position, other.radius});
        }
    };
    for (const auto& [other, creature] : creatures_) {
        if (other != number) {
            add(creature.body, creature.position);
        }
    }
    const float low = feet.y + std::max(highest_step, body.radius * step_for_its_width);
    const float high = std::max(feet.y + body.height, low + 1.0F);
    for (const auto& [name, block] : blocks_) {
        if (feet.x < block->low.x - far || feet.x > block->high.x + far || feet.z < block->low.z - far ||
            feet.z > block->high.z + far) {
            continue;
        }
        for (const auto& prop : block->props) {
            if (prop.body) {
                add(*prop.body, prop.centre);
            } else if (flat_distance(feet, prop.centre) <= far + prop.radius) {
                add_outlines(obstacles, prop.triangles, feet, low, high, far);
            }
        }
    }
    return obstacles;
}

} // namespace odl::level
