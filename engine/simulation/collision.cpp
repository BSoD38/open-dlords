#include "engine/simulation/collision.h"

#include "engine/formats/level_bsp.h"
#include "engine/formats/terrain.h"
#include "engine/level/floor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace odl::simulation {

namespace {

using formats::Vec3;
using formats::world_units_per_level_unit;

constexpr float units = 1.0F / world_units_per_level_unit;
// A surface whose normal has a y below this is too steep to be a floor (1.5C `00406e90`).
constexpr float min_floor_normal = 0.2F;
constexpr int max_planes = 6;
constexpr float negligible_distance = 0.01F;
// The player stays this far from the edge of the overworld.
constexpr float edge = 256.0F;
constexpr float overworld_size =
    formats::Terrain::block_size * static_cast<float>(formats::Terrain::blocks_per_side);
constexpr float lowest_height = -1.0e6F;
constexpr float max_floor_distance = 65536.0F;
constexpr float slope_sample_distance = 64.0F;
constexpr int max_pushes = 4;

Vec3 raised(const Vec3& place, float by) { return {place.x, place.y + by, place.z}; }

float flat_length(const Vec3& v) { return std::hypot(v.x, v.z); }

// A wall that leans, or a ceiling, stops the head and the feet as if it stood upright.
Vec3 upright(const Vec3& normal) {
    const float length = flat_length(normal);
    return length > negligible_distance ? Vec3{normal.x / length, 0.0F, normal.z / length} : normal;
}

// Clips the movement `offset` against all planes hit so far.
Vec3 along(const Vec3& offset, const std::array<Vec3, max_planes>& planes, std::size_t count) {
    const auto clear_of_all = [&](const Vec3& next) {
        return std::all_of(planes.begin(), planes.begin() + static_cast<std::ptrdiff_t>(count),
                           [&](const Vec3& plane) { return dot(next, plane) > -negligible_distance; });
    };
    for (std::size_t i = count; i-- > 0;) {
        const auto next = offset - planes[i] * dot(offset, planes[i]);
        if (clear_of_all(next)) {
            return next;
        }
    }
    if (count < 2) {
        return {};
    }
    auto crease = cross(planes[count - 1], planes[count - 2]);
    const float size = length(crease);
    if (size < negligible_distance) {
        return {};
    }
    crease = crease * (1.0F / size);
    const auto next = crease * dot(offset, crease);
    return clear_of_all(next) ? next : Vec3{};
}

// Sweeps the feet and the head together: whichever hits first stops both. For horizontal movement, leaning surfaces
// count as vertical. In level units.
Vec3 slide_through(const Paths& paths, Vec3 feet, const Vec3& from_feet_to_head, Vec3 offset) {
    const auto doors = paths.obstacles().doors();
    const auto wanted = offset;
    std::array<Vec3, max_planes> planes;
    for (std::size_t count = 0; count < planes.size() && length(offset) > negligible_distance * units;) {
        const auto below = level::sweep(*paths.level(), feet, feet + offset, doors);
        const auto head = feet + from_feet_to_head;
        const auto above = level::sweep(*paths.level(), head, head + offset, doors);
        const bool head_first = above.share < below.share;
        const auto& first = head_first ? above : below;
        feet = feet + offset * first.share;
        if (!first.normal) {
            break;
        }
        const bool leans = wanted.y == 0.0F && (head_first || first.normal->y < min_floor_normal);
        planes[count++] = leans ? upright(*first.normal) : *first.normal;
        offset = along(offset * (1.0F - first.share), planes, count);
        if (dot(offset, wanted) <= 0.0F) {
            break;
        }
    }
    return feet;
}

} // namespace

Vec3 slide(const Paths& paths, const Body& body, const Vec3& feet, const Vec3& by, float max_step_height) {
    if (paths.level() == nullptr) {
        const Vec3 to{std::clamp(feet.x + by.x, edge, overworld_size - edge), feet.y,
                      std::clamp(feet.z + by.z, edge, overworld_size - edge)};
        return {to.x, std::max(feet.y, paths.ground(to)), to.z};
    }
    const auto start = feet * units;
    const float height = body.height * units;
    for (const float step : {max_step_height * units, 0.0F}) {
        const float lift = headroom(paths, {body.radius, 0.0F}, feet, step * world_units_per_level_unit) * units;
        const auto moved = slide_through(paths, raised(start, lift), {0.0F, height - lift, 0.0F}, by * units);
        const auto down = level::sweep(*paths.level(), moved, raised(moved, -lift), paths.obstacles().doors());
        const float risen = down.end.y - start.y;
        const bool stands = risen < negligible_distance || (down.normal && down.normal->y >= min_floor_normal);
        const Vec3 there{down.end.x, start.y, down.end.z};
        if (stands && headroom(paths, body, there * world_units_per_level_unit, risen * world_units_per_level_unit) *
                              units >
                          risen - negligible_distance) {
            return down.end * world_units_per_level_unit;
        }
    }
    return feet;
}

std::optional<Vec3> ledge_ahead(const Paths& paths, std::uint32_t number, const Body& body, const Vec3& feet,
                                float heading, float step) {
    constexpr float headroom_reach = 256.0F;
    constexpr float ceiling_margin = 16.0F;
    constexpr float reach_ahead = 768.0F;
    constexpr float edge_margin = 16.0F;
    // The collision hull of a level is 512 off its walls, and the body stands 192 beyond the edge.
    constexpr float hull_margin = 512.0F + 192.0F;
    constexpr float min_height = 1280.0F;
    // Steeper ground does not hold a player.
    constexpr float min_ledge_normal = 0.7071F;
    if (paths.level() == nullptr) {
        return std::nullopt;
    }
    const auto sweep = [&](const Vec3& from, const Vec3& to) {
        return level::sweep(*paths.level(), from * units, to * units, paths.obstacles().doors());
    };
    const float room = headroom(paths, body, feet, headroom_reach);
    const auto top =
        raised(feet, body.height + (room < headroom_reach ? std::max(room - ceiling_margin, 0.0F) : room));
    const auto ahead = direction_of(heading) * (reach_ahead + step);
    if (sweep(top, top + ahead).normal) {
        return std::nullopt;
    }
    const auto edge = sweep(top + ahead, feet + ahead);
    if (!edge.normal) {
        return std::nullopt;
    }
    const Vec3 under{feet.x, edge.end.y * world_units_per_level_unit - edge_margin, feet.z};
    const auto wall = sweep(under, under + ahead);
    if (!wall.normal) {
        return std::nullopt;
    }
    const auto at = wall.end * world_units_per_level_unit + direction_of(heading) * hull_margin;
    const Vec3 over{at.x, top.y, at.z};
    const auto floor = floor_near(paths, over, 0.0F, top.y - feet.y);
    if (!floor || floor->normal.y < min_ledge_normal) {
        return std::nullopt;
    }
    const Vec3 stands{at.x, floor->height, at.z};
    const auto below = ground_below(paths, feet, 0.0F);
    const bool is_high = !below || stands.y - *below > min_height;
    const bool fits = headroom(paths, {body.radius, 0.0F}, stands, body.height) >= body.height - negligible_distance;
    if (!is_high || !fits) {
        return std::nullopt;
    }
    const auto beside = resolve_overlap(paths, number, body, stands, stands, Walk::max_step_height);
    return beside && flat_length(*beside - stands) < negligible_distance ? std::optional(stands) : std::nullopt;
}

float headroom(const Paths& paths, const Body& body, const Vec3& feet, float rise) {
    if (rise <= 0.0F) {
        return 0.0F;
    }
    if (paths.level() == nullptr) {
        // shortcut: under a prop, the head stops up to one `rise` short of it; sweep the triangles for the contact
        // point once that is noticeable.
        const float head = feet.y + body.height;
        const auto over = paths.obstacles().surface_at(feet.x, feet.z, head + rise);
        return over && *over > head ? 0.0F : rise;
    }
    const auto head = raised(feet, body.height) * units;
    return level::sweep(*paths.level(), head, raised(head, rise * units), paths.obstacles().doors()).share * rise;
}

std::optional<Floor> floor_near(const Paths& paths, const Vec3& feet, float above, float below) {
    std::optional<Floor> floor;
    if (paths.level() == nullptr) {
        const auto ground = [&](float x, float z) {
            return paths.ground({feet.x + x, lowest_height, feet.z + z});
        };
        const float height = paths.ground(feet);
        if (feet.y - height <= below) {
            constexpr float d = slope_sample_distance;
            const Vec3 up{ground(-d, 0.0F) - ground(d, 0.0F), 2.0F * d, ground(0.0F, -d) - ground(0.0F, d)};
            floor = Floor{height, up * (1.0F / length(up))};
        }
    } else {
        const auto down =
            level::sweep(*paths.level(), feet * units, raised(feet, -below) * units, paths.obstacles().doors());
        if (down.normal && down.normal->y >= min_floor_normal) {
            floor = Floor{down.end.y * world_units_per_level_unit, *down.normal};
        }
    }
    const auto surface = paths.obstacles().surface_at(feet.x, feet.z, feet.y + above);
    if (surface && feet.y - *surface <= below && (!floor || *surface > floor->height)) {
        floor = Floor{*surface};
    }
    return floor;
}

Vec3 fallen(const Paths& paths, const Vec3& feet, float drop) {
    if (paths.level() == nullptr) {
        return {feet.x, std::max(feet.y - drop, paths.ground(feet)), feet.z};
    }
    return slide_through(paths, feet * units, {}, {0.0F, -drop * units, 0.0F}) * world_units_per_level_unit;
}

std::optional<float> ground_below(const Paths& paths, const Vec3& feet, float above) {
    // The overworld gives a creature over it the creature's own height while the props there are not loaded.
    const auto from = paths.level() == nullptr ? Vec3{feet.x, lowest_height, feet.z} : feet;
    const auto ground = floor_near(paths, from, 0.0F, max_floor_distance);
    const auto prop = paths.obstacles().surface_at(feet.x, feet.z, feet.y + above);
    return prop && (!ground || *prop > ground->height) ? prop
           : ground                                    ? std::optional(ground->height)
                                                       : std::nullopt;
}

bool is_over_drop(const Paths& paths, const Vec3& feet) {
    constexpr float slack = 1.0F;
    const auto floor = floor_near(paths, feet, Walk::max_step_height, max_floor_distance);
    return floor && feet.y - floor->height > slack;
}

float depth_in(Liquid liquid, const Paths& paths, const Body& body, const Vec3& feet) {
    const auto is_in = [&](float height) { return paths.liquid_at(raised(feet, height)) == liquid; };
    if (!is_in(0.0F)) {
        return 0.0F;
    }
    float under = 0.0F;
    float over = body.height;
    if (is_in(over)) {
        return over;
    }
    constexpr int halvings = 12;
    for (int i = 0; i < halvings; ++i) {
        const float middle = (under + over) / 2.0F;
        (is_in(middle) ? under : over) = middle;
    }
    return under;
}

float drop_between(float drop, float from, float to) {
    return drop * 4.0F / 3.0F * (to * to * to - from * from * from);
}

Climbed climbed(const Paths& paths, const Body& body, const Vec3& feet, float climb, float max_step_height) {
    constexpr float slack = 1.0F;
    if (climb > 0.0F) {
        const float room = headroom(paths, body, feet, climb);
        return {.feet = raised(feet, room), .hits_head = room < climb - slack};
    }
    if (const auto floor = floor_near(paths, feet, max_step_height, std::max(-climb, slack))) {
        const float step = floor->height - feet.y;
        if (headroom(paths, body, feet, step) >= step - slack) {
            return {.feet = {feet.x, floor->height, feet.z}, .floor = floor};
        }
    }
    return {.feet = fallen(paths, feet, -climb)};
}

// Whether two lines cross each other, seen from above.
bool cross_each_other(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    const auto side = [](const Vec3& from, const Vec3& to, const Vec3& of) {
        return (to.x - from.x) * (of.z - from.z) - (to.z - from.z) * (of.x - from.x);
    };
    return side(a, b, c) * side(a, b, d) < 0.0F && side(c, d, a) * side(c, d, b) < 0.0F;
}

std::optional<Vec3> resolve_overlap(const Paths& paths, std::uint32_t number, const Body& body, const Vec3& from,
                                    const Vec3& to, float max_step_height) {
    const auto obstacles = paths.obstacles().around(number, body, to, max_step_height, body.radius);
    const auto depth_in = [&](const Obstacle& obstacle, const Vec3& place) {
        return body.radius + obstacle.radius - obstacle.distance_to(place);
    };
    auto place = to;
    for (int push = 0; push < max_pushes; ++push) {
        bool in_one = false;
        for (const auto& obstacle : obstacles) {
            const float depth = depth_in(obstacle, place);
            if (depth <= negligible_distance) {
                continue;
            }
            in_one = true;
            auto away = place - obstacle.nearest_to(place);
            if (flat_length(away) < negligible_distance) {
                away = from - to;
            }
            const float length = flat_length(away);
            if (length >= negligible_distance) {
                place = place + Vec3{away.x, 0.0F, away.z} * (depth / length);
            }
        }
        if (!in_one) {
            break;
        }
    }
    if (place == to) {
        return to;
    }
    place = slide(paths, body, to, place - to, max_step_height);
    const bool refused = std::ranges::any_of(obstacles, [&](const Obstacle& obstacle) {
        constexpr float slack = 1.0F;
        const float before = depth_in(obstacle, from);
        // A body may cross the line of an obstacle only when it is deep inside it, e.g. to get out of a gate that
        // came down on it.
        const bool is_through_prop =
            before < body.radius * 0.5F && cross_each_other(from, place, obstacle.from, obstacle.to);
        return is_through_prop || depth_in(obstacle, place) > std::max(before, 0.0F) + slack;
    });
    return refused ? std::nullopt : std::optional(place);
}

std::optional<Vec3> pushed(const Paths& paths, const Body& body, const Vec3& feet, const Vec3& by) {
    if (by.y > 0.0F) {
        return headroom(paths, body, feet, by.y) > by.y - negligible_distance ? std::optional(feet + by) : std::nullopt;
    }
    constexpr float slack = 1.0F;
    const auto to = by.y < 0.0F ? fallen(paths, feet, -by.y) : slide(paths, body, feet, by, Walk::max_step_height);
    const auto short_by = feet + by - to;
    return (by.y < 0.0F ? length(short_by) : flat_length(short_by)) <= slack ? std::optional(to) : std::nullopt;
}

} // namespace odl::simulation
