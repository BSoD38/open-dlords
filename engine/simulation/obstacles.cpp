#include "engine/simulation/obstacles.h"

#include "engine/level/props.h"
#include "engine/simulation/walking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>

namespace odl::simulation {

namespace {

using formats::MonsterRecord;
using formats::PropRecord;
using formats::Vec3;

// Two objects collide at this fraction of the sum of their radii (1.5C `004681c0`).
constexpr float touching = 0.7F;
// Very wide creatures can step over more, so that dragons get out of their nests.
constexpr float step_width_share = 0.5F;
constexpr float usual_radius = 512.0F;
// The default height of a creature.
constexpr float usual_height = 1648.0F;

float flat_distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// A triangle cut off at two heights has at most five corners.
struct Outline {
    std::array<Vec3, 5> corners;
    std::size_t count = 0;
};

// Clips an outline to the part above `height`, or below it when `side` is -1.
Outline cut(const Outline& outline, float height, float side) {
    Outline kept;
    for (std::size_t i = 0; i < outline.count; ++i) {
        const auto& a = outline.corners[i];
        const auto& b = outline.corners[(i + 1) % outline.count];
        const float height_a = (a.y - height) * side;
        const float height_b = (b.y - height) * side;
        if (height_a >= 0.0F) {
            kept.corners[kept.count++] = a;
        }
        if ((height_a > 0.0F && height_b < 0.0F) || (height_a < 0.0F && height_b > 0.0F)) {
            kept.corners[kept.count++] = a + (b - a) * (height_a / (height_a - height_b));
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

// The fraction of the line from `from` to `from + direction` at which it first meets an upright cylinder at `centre`.
// A cylinder that the line starts in counts only `from_inside`.
std::optional<float> meets(const Vec3& from, const Vec3& direction, const Body& body, const Vec3& centre,
                           bool from_inside = false) {
    float enters = 0.0F;
    float leaves = 1.0F;
    const auto keep = [&](float first, float last) {
        enters = std::max(enters, std::min(first, last));
        leaves = std::min(leaves, std::max(first, last));
    };
    const float x = from.x - centre.x;
    const float z = from.z - centre.z;
    const float outside = x * x + z * z - body.radius * body.radius;
    const float flat = direction.x * direction.x + direction.z * direction.z;
    if (flat > 0.0F) {
        const float half = x * direction.x + z * direction.z;
        const float root = half * half - flat * outside;
        if (root < 0.0F) {
            return std::nullopt;
        }
        keep((-half - std::sqrt(root)) / flat, (-half + std::sqrt(root)) / flat);
    } else if (outside > 0.0F) {
        return std::nullopt;
    }
    const float top = centre.y + body.height;
    if (direction.y != 0.0F) {
        keep((centre.y - from.y) / direction.y, (top - from.y) / direction.y);
    } else if (from.y < centre.y || from.y > top) {
        return std::nullopt;
    }
    return (enters > 0.0F || from_inside) && enters <= leaves ? std::optional(enters) : std::nullopt;
}

} // namespace

std::optional<float> triangle_hit_distance(const Vec3& from, const Vec3& direction, const Vec3& a, const Vec3& b,
                                           const Vec3& c) {
    const auto side = b - a;
    const auto other_side = c - a;
    const auto across = cross(direction, other_side);
    const float facing = dot(side, across);
    if (facing == 0.0F) {
        return std::nullopt;
    }
    const auto off = from - a;
    const float u = dot(off, across) / facing;
    const auto over = cross(off, side);
    const float v = dot(direction, over) / facing;
    const float share = dot(other_side, over) / facing;
    const bool within = u >= 0.0F && v >= 0.0F && u + v <= 1.0F && share >= 0.0F && share <= 1.0F;
    return within ? std::optional(share) : std::nullopt;
}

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

float radius_of(const MonsterRecord& kind) {
    return kind.radius > 0 ? static_cast<float>(kind.radius) : usual_radius;
}

Body body_of(const PropRecord& kind) {
    if ((kind.flags & PropRecord::Passable) != 0) {
        return {};
    }
    const bool sized = (kind.flags & PropRecord::Sized) != 0;
    return {(sized ? kind.radius : usual_radius) * touching, sized ? kind.height * 2.0F : 1024.0F};
}

std::optional<SolidProp> solid_prop(const PropRecord& kind, const Vec3& position, const model::Drawable& drawable,
                                    const model::Pose& pose, const model::Matrix& transform, float widening) {
    auto body = body_of(kind);
    if (body.radius <= 0.0F) {
        return std::nullopt;
    }
    SolidProp prop;
    prop.position = position;
    prop.full_body = {body.radius * widening / touching, body.height};
    if ((kind.flags & PropRecord::Round) != 0) {
        body.radius *= widening;
        // The game uses the full height, which for some props reaches through the floor above. Creatures go around a
        // low prop all the same.
        float top = position.y + usual_height;
        for (const auto& vertex : level::bounds_vertices(drawable, pose)) {
            top = std::max(top, level::world_position(transform, vertex).y);
        }
        prop.body = Body{body.radius, std::min(body.height, top - position.y)};
        prop.centre = position;
        prop.radius = body.radius;
        return prop;
    }
    prop.triangles = level::solid_triangles(drawable, pose, transform);
    if (prop.triangles.empty()) {
        return std::nullopt;
    }
    const auto [left, right] = std::ranges::minmax(prop.triangles, {}, &Vec3::x);
    const auto [near, far] = std::ranges::minmax(prop.triangles, {}, &Vec3::z);
    prop.centre = {(left.x + right.x) / 2.0F, position.y, (near.z + far.z) / 2.0F};
    prop.radius = std::hypot(right.x - left.x, far.z - near.z) / 2.0F;
    prop.has_path_map = (kind.flags & PropRecord::HasPathMap) != 0;
    prop.holds_creatures = (kind.flags & PropRecord::HoldsCreatures) != 0;
    return prop;
}

Vec3 Obstacle::nearest_to(const Vec3& place) const {
    const float x = to.x - from.x;
    const float z = to.z - from.z;
    const float squared = x * x + z * z;
    const float part =
        squared > 0.0F ? std::clamp(((place.x - from.x) * x + (place.z - from.z) * z) / squared, 0.0F, 1.0F) : 0.0F;
    return {from.x + part * x, from.y, from.z + part * z};
}

float Obstacle::distance_to(const Vec3& place) const { return flat_distance(place, nearest_to(place)); }

void Obstacles::set_props(std::uint32_t block, std::vector<SolidProp> props) {
    constexpr float max_float = std::numeric_limits<float>::max();
    Block made{std::move(props), {max_float, 0.0F, max_float}, {-max_float, 0.0F, -max_float}};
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
    } else {
        creatures_.erase(number);
    }
}

std::optional<float> Obstacles::surface_at(float x, float z, float max_height) const {
    std::optional<float> highest;
    for (const auto& [number, block] : blocks_) {
        if (x < block->low.x || x > block->high.x || z < block->low.z || z > block->high.z) {
            continue;
        }
        for (const auto& prop : block->props) {
            if (flat_distance(prop.centre, {x, 0.0F, z}) > prop.radius) {
                continue;
            }
            const auto surface = level::surface_at(prop.triangles, x, z, max_height);
            if (surface && (!highest || *surface > *highest)) {
                highest = surface;
            }
        }
    }
    return highest;
}

std::optional<Vec3> Obstacles::find_prop_hit(const Vec3& from, const Vec3& to) const {
    const auto direction = to - from;
    const Obstacle line{from, to};
    std::optional<float> first;
    const auto keep = [&](std::optional<float> share) {
        if (share && (!first || *share < *first)) {
            first = share;
        }
    };
    for (const auto& [number, block] : blocks_) {
        if (std::max(from.x, to.x) < block->low.x || std::min(from.x, to.x) > block->high.x ||
            std::max(from.z, to.z) < block->low.z || std::min(from.z, to.z) > block->high.z) {
            continue;
        }
        for (const auto& prop : block->props) {
            if (line.distance_to(prop.centre) > prop.radius) {
                continue;
            }
            if (prop.body) {
                keep(meets(from, direction, *prop.body, prop.centre));
            }
            for (std::size_t i = 0; i + 2 < prop.triangles.size(); i += 3) {
                keep(triangle_hit_distance(from, direction, prop.triangles[i], prop.triangles[i + 1],
                                           prop.triangles[i + 2]));
            }
        }
    }
    return first ? std::optional(from + direction * *first) : std::nullopt;
}

std::optional<Obstacles::MetCreature> Obstacles::find_creature_hit(const Vec3& from, const Vec3& to, float radius,
                                                                   const std::function<bool(std::uint32_t)>& ignores)
    const {
    std::optional<std::uint32_t> first;
    float nearest = 0.0F;
    for (const auto& [number, creature] : creatures_) {
        if (creature.body.radius <= 0.0F) {
            continue;
        }
        const Body widened{creature.body.radius + radius, creature.body.height + 2.0F * radius};
        const auto share = meets(from, to - from, widened, creature.position - Vec3{0.0F, radius, 0.0F}, true);
        if (share && (!first || *share < nearest) && !ignores(number)) {
            first = number;
            nearest = *share;
        }
    }
    return first ? std::optional(MetCreature{*first, from + (to - from) * nearest}) : std::nullopt;
}

std::optional<std::uint32_t> Obstacles::first_creature_on(const Vec3& from, const Vec3& to, float radius,
                                                          std::uint32_t but) const {
    const auto met = find_creature_hit(from, to, radius, [but](std::uint32_t number) { return number == but; });
    return met ? std::optional(met->number) : std::nullopt;
}

// 1.5C `00463bb0`, Steam `00479d80`.
bool Obstacles::has_room(const Vec3& feet, float radius) const {
    constexpr float feet_clearance = 2048.0F;
    constexpr float top_clearance = 32.0F;
    const auto overlaps_height = [&](float bottom, float top) {
        return bottom < feet.y + feet_clearance && feet.y < top + top_clearance;
    };
    const auto touches = [&](const Body& full_body, const Vec3& position) {
        return flat_distance(feet, position) < radius + full_body.radius &&
               overlaps_height(position.y, position.y + full_body.height);
    };
    const auto is_within_box = [&](const SolidProp& prop) {
        if (flat_distance(feet, prop.centre) >= std::numbers::sqrt2_v<float> * radius + prop.radius) {
            return false;
        }
        Vec3 low = prop.triangles.front();
        Vec3 high = low;
        for (const auto& corner : prop.triangles) {
            low = {std::min(low.x, corner.x), std::min(low.y, corner.y), std::min(low.z, corner.z)};
            high = {std::max(high.x, corner.x), std::max(high.y, corner.y), std::max(high.z, corner.z)};
        }
        return low.x - radius <= feet.x && feet.x <= high.x + radius && low.z - radius <= feet.z &&
               feet.z <= high.z + radius && overlaps_height(low.y, high.y);
    };
    const auto blocks_line = [&](const SolidProp& prop) {
        if (!prop.has_path_map) {
            return touches(prop.full_body, prop.position);
        }
        if (!is_within_box(prop)) {
            return false;
        }
        if (!prop.holds_creatures) {
            return true;
        }
        std::vector<Obstacle> sides;
        add_outlines(sides, prop.triangles, feet, feet.y + Walk::max_step_height, feet.y + feet_clearance, radius);
        return !sides.empty();
    };
    return std::ranges::none_of(creatures_, [&](const auto& creature) {
               const auto& [body, position] = creature.second;
               return body.radius > 0.0F && touches({body.radius / touching, body.height}, position);
           }) &&
           std::ranges::none_of(blocks_, [&](const auto& block) {
               return std::ranges::any_of(block.second->props, blocks_line);
           });
}

std::vector<Obstacle> Obstacles::around(std::uint32_t number, const Body& body, const Vec3& feet, float max_step_height,
                                        float reach) const {
    std::vector<Obstacle> obstacles;
    if (body.radius <= 0.0F) {
        return obstacles;
    }
    const float far = body.radius + reach;
    const auto add = [&](const Body& other, const Vec3& position, bool alive) {
        if (flat_distance(feet, position) <= far + other.radius && feet.y < position.y + other.height &&
            position.y < feet.y + body.height) {
            obstacles.push_back({position, position, other.radius, alive});
        }
    };
    for (const auto& [other, creature] : creatures_) {
        if (other != number) {
            add(creature.body, creature.position, true);
        }
    }
    const float low = feet.y + std::max(max_step_height, body.radius * step_width_share);
    const float high = std::max(feet.y + body.height, low + 1.0F);
    for (const auto& [name, block] : blocks_) {
        if (feet.x < block->low.x - far || feet.x > block->high.x + far || feet.z < block->low.z - far ||
            feet.z > block->high.z + far) {
            continue;
        }
        for (const auto& prop : block->props) {
            if (prop.body) {
                add(*prop.body, prop.centre, false);
            } else if (flat_distance(feet, prop.centre) <= far + prop.radius) {
                add_outlines(obstacles, prop.triangles, feet, low, high, far);
            }
        }
    }
    return obstacles;
}

} // namespace odl::simulation
