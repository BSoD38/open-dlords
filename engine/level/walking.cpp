#include "engine/level/walking.h"

#include "engine/level/creatures.h"
#include "engine/level/lighting.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <queue>
#include <utility>

namespace odl::level {

namespace {

using formats::Vec3;

// Bits of a waypoint's flags in the file. The game skips one with any of `not_picked` on a stroll.
constexpr std::uint16_t door_shut = 0x01;
constexpr std::uint16_t hazard = 0x02;
constexpr std::uint16_t not_picked = 0x31;

constexpr std::int32_t water_contents = -3;
constexpr std::int32_t lava_contents = -5;

constexpr float far_enough = 18432.0F;
// A creature is at a waypoint when that is nearer than this, or than its radius and half as much again.
constexpr float reach_of_a_waypoint = 384.0F;
constexpr float reach_beyond_the_radius = 512.0F;
// World units a second for each unit of a record's speed.
constexpr float speed_unit = 28.0F;
constexpr float running = 1.75F;
// It turns on the spot while it faces this far away from where it goes.
constexpr float turns_on_the_spot = 128.0F;
constexpr float between_footings = 128.0F;

float flat_distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

float distance(const Vec3& a, const Vec3& b) { return length(a - b); }

float heading_towards(const Vec3& from, const Vec3& to) {
    constexpr float units = heading_units_per_turn / (2.0F * std::numbers::pi_v<float>);
    return heading_units_per_turn / 4.0F - std::atan2(to.z - from.z, to.x - from.x) * units;
}

// Of the leaf where a point is, in level units.
std::int32_t contents_at(const formats::LevelBsp& bsp, const Vec3& point) {
    if (bsp.nodes.empty()) {
        return formats::LevelBsp::ClipNode::empty;
    }
    std::int32_t node = 0;
    while (node >= 0) {
        const auto& split = bsp.nodes[static_cast<std::size_t>(node)];
        const auto& plane = bsp.planes[static_cast<std::size_t>(split.plane)];
        node = split.children[dot(point, plane.normal) - plane.distance >= 0.0F ? 0 : 1];
    }
    return bsp.leaves[static_cast<std::size_t>(-(node + 1))].contents;
}

} // namespace

std::size_t random_below(std::minstd_rand& random, std::size_t count) {
    return count == 0 ? 0 : (random() >> 8) % count;
}

Paths::Paths(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation) : bsp_(&bsp) {
    waypoints_.reserve(navigation.nodes.size());
    for (const auto& node : navigation.nodes) {
        Waypoint waypoint;
        waypoint.position = node.position * world_units_per_level_unit;
        waypoint.id = node.id;
        waypoint.blocked = (node.flags & door_shut) != 0;
        waypoint.avoided = (node.flags & not_picked) != 0;
        const auto contents = contents_at(bsp, node.position);
        waypoint.in_water = contents == water_contents;
        waypoint.in_lava = contents == lava_contents || (node.flags & hazard) != 0;
        for (const auto link : node.links) {
            if (link == formats::LevelNavigation::none) {
                break;
            }
            waypoint.links.push_back(static_cast<std::size_t>(link));
        }
        waypoints_.push_back(std::move(waypoint));
    }
}

std::optional<std::size_t> Paths::with_id(std::uint16_t id) const {
    const auto found = std::ranges::find(waypoints_, id, &Waypoint::id);
    return found != waypoints_.end() ? std::optional(static_cast<std::size_t>(found - waypoints_.begin()))
                                     : std::nullopt;
}

std::optional<std::size_t> Paths::nearest(const Vec3& eyes, Medium medium) const {
    std::vector<std::pair<float, std::size_t>> candidates;
    for (std::size_t i = 0; i < waypoints_.size(); ++i) {
        const auto& at = waypoints_[i].position;
        if (suits(waypoints_[i], medium)) {
            candidates.emplace_back(std::abs(at.x - eyes.x) + std::abs(at.y - eyes.y) + std::abs(at.z - eyes.z), i);
        }
    }
    if (candidates.empty()) {
        return std::nullopt;
    }
    const auto looked_at =
        candidates.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(3, candidates.size()));
    std::ranges::partial_sort(candidates, looked_at);
    const auto found = std::find_if(candidates.begin(), looked_at,
                                    [&](const auto& near) { return clear(eyes, position(near.second)); });
    return found != looked_at ? found->second : candidates.front().second;
}

std::optional<std::size_t> Paths::stroll(std::size_t from, Medium medium, std::minstd_rand& random) const {
    if (waypoints_[from].blocked) {
        return std::nullopt;
    }
    const bool through_hazards = waypoints_[from].in_lava;
    std::vector<bool> passed(waypoints_.size());
    passed[from] = true;
    std::vector<std::size_t> choices;
    float covered = 0.0F;
    for (auto here = from;;) {
        choices.clear();
        for (const auto link : waypoints_[here].links) {
            const auto& next = waypoints_[link];
            if (!passed[link] && !next.avoided && suits(next, medium) && (!next.in_lava || through_hazards)) {
                passed[link] = true;
                choices.push_back(link);
            }
        }
        if (choices.empty()) {
            return here;
        }
        const auto next = choices[random_below(random, choices.size())];
        covered += distance(position(here), position(next));
        here = next;
        if (covered > far_enough) {
            return here;
        }
    }
}

std::optional<std::vector<std::size_t>> Paths::route(std::size_t from, std::size_t to, Medium medium) const {
    constexpr auto nowhere = std::numeric_limits<std::size_t>::max();
    const bool through_hazards = waypoints_[from].in_lava;
    std::vector<float> covered(waypoints_.size(), std::numeric_limits<float>::infinity());
    std::vector<std::size_t> before(waypoints_.size(), nowhere);
    using Entry = std::pair<float, std::size_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    covered[from] = 0.0F;
    open.emplace(distance(position(from), position(to)), from);
    while (!open.empty()) {
        const auto [estimate, here] = open.top();
        open.pop();
        if (here == to) {
            std::vector<std::size_t> way;
            for (auto step = to; step != from; step = before[step]) {
                way.push_back(step);
            }
            return way;
        }
        if (estimate > covered[here] + distance(position(here), position(to))) {
            continue;
        }
        for (const auto link : waypoints_[here].links) {
            const auto& next = waypoints_[link];
            const float along = covered[here] + distance(position(here), next.position);
            if (!next.blocked && suits(next, medium) && (!next.in_lava || through_hazards) && along < covered[link]) {
                covered[link] = along;
                before[link] = here;
                open.emplace(along + distance(next.position, position(to)), link);
            }
        }
    }
    return std::nullopt;
}

bool Paths::clear(const Vec3& from, const Vec3& to) const {
    constexpr float units = 1.0F / world_units_per_level_unit;
    return has_line_of_sight(*bsp_, from * units, to * units);
}

bool Paths::walkable(const Vec3& feet, const Vec3& place) const {
    if (floor_) {
        return true;
    }
    const float length = flat_distance(feet, place);
    if (!clear({feet.x, feet.y + Walk::eye_height, feet.z}, place)) {
        return false;
    }
    auto at = feet;
    for (float along = between_footings; along < length; along += between_footings) {
        const auto next = footing(
            {feet.x + (place.x - feet.x) * along / length, at.y, feet.z + (place.z - feet.z) * along / length});
        if (!next) {
            return false;
        }
        at = *next;
    }
    return true;
}

float Paths::standing_height(const Vec3& waypoint) const {
    const float feet = waypoint.y - Walk::eye_height;
    const auto floor = footing({waypoint.x, feet, waypoint.z});
    return floor ? floor->y : feet;
}

std::optional<Vec3> Paths::footing(const Vec3& feet) const {
    if (floor_) {
        return Vec3{feet.x, floor_(feet), feet.z};
    }
    const auto resting_position = resting_position_in(*bsp_);
    // From inside a step the shortest way out may be sideways, so it is looked for from above as well.
    for (const float lift : {0.0F, Walk::highest_step}) {
        const auto rest = resting_position({feet.x, feet.y + lift, feet.z});
        if (rest && rest->x == feet.x && rest->z == feet.z && std::abs(rest->y - feet.y) <= Walk::highest_step) {
            return rest;
        }
    }
    return std::nullopt;
}

bool Walk::go_to(const Vec3& place, const Paths& paths) {
    route_.clear();
    goal_.reset();
    if (!paths.walkable(position, place)) {
        const auto from = paths.nearest(eyes(), medium);
        const auto to = paths.nearest(place, medium);
        auto way = from && to ? paths.route(*from, *to, medium) : std::nullopt;
        if (!way) {
            return false;
        }
        route_ = std::move(*way);
        // The game goes to the first waypoint unless it can go straight to the next.
        if (route_.empty() || !paths.walkable(position, paths.position(route_.back()))) {
            route_.push_back(*from);
        }
    }
    goal_ = place;
    return true;
}

float Walk::distance_to(const Vec3& place) const { return flat_distance(position, place); }

float Walk::turn_to(float wanted, float seconds) {
    float left = std::remainder(wanted - heading, heading_units_per_turn);
    if (left == 0.0F) {
        turning_ = 0.0F;
        return left;
    }
    const float side = std::copysign(1.0F, left);
    turning_ = side * std::min(std::max(side * turning_, 0.0F) + seconds, 1.0F);
    const float step = std::min(turn_rate * seconds * std::abs(turning_), std::abs(left)) * side;
    heading = std::fmod(heading + step + heading_units_per_turn, heading_units_per_turn);
    return left - step;
}

void Walk::update(float seconds, const Paths& paths) {
    if (!goal_) {
        return;
    }
    const float reach = std::max(radius + reach_beyond_the_radius, reach_of_a_waypoint);
    while (!route_.empty() && distance_to(paths.position(route_.back())) <= reach) {
        route_.pop_back();
    }
    const auto next = route_.empty() ? *goal_ : paths.position(route_.back());
    const float distance = distance_to(next);
    if (distance <= arrival) {
        goal_.reset();
        return;
    }
    if (std::abs(turn_to(heading_towards(position, next), seconds)) >= turns_on_the_spot) {
        return;
    }
    const float part = std::min(speed * speed_unit * (runs ? running : 1.0F) * seconds / distance, 1.0F);
    const Vec3 ahead{position.x + (next.x - position.x) * part, position.y, position.z + (next.z - position.z) * part};
    if (const auto footing = paths.footing(ahead)) {
        position = *footing;
        return;
    }
    // Between waypoints there are bridges and stairs that are props, and corners that are cut.
    // shortcut: it goes straight over or through them, until creatures collide with props.
    position = {ahead.x, position.y + (paths.standing_height(next) - position.y) * part, ahead.z};
}

float turn_rate_of(std::size_t body) {
    switch (body) {
    case 36:
    case 51: return 512.0F;
    case 25:
    case 45: return 768.0F;
    case 16: return 1024.0F;
    default: return 1536.0F;
    }
}

} // namespace odl::level
