#include "engine/simulation/walking.h"

#include "engine/level/creatures.h"
#include "engine/level/floor.h"
#include "engine/level/lighting.h"
#include "engine/simulation/collision.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <future>
#include <limits>
#include <numbers>
#include <queue>
#include <utility>

namespace odl::simulation {

namespace {

using formats::Vec3;

// Bits of the flags of a waypoint in the file. A wandering creature never picks a waypoint with any bit of
// `not_picked`.
constexpr std::uint16_t door_shut = 0x01;
constexpr std::uint16_t hazard = 0x02;
// A creature must reach a waypoint with either flag before it may leave its route. `kept_to_when_dry` has no effect
// on a waypoint in water.
constexpr std::uint16_t kept_to_when_dry = 0x08;
constexpr std::uint16_t kept_to_always = 0x10;
constexpr std::uint16_t not_picked = 0x31;

constexpr std::int32_t water_contents = -3;
constexpr std::int32_t lava_contents = -5;

constexpr float far_enough = 18432.0F;
// A creature has reached a waypoint when it is nearer than this, or than its radius plus `reach_beyond_the_radius`.
constexpr float reach_of_a_waypoint = 384.0F;
constexpr float reach_beyond_the_radius = 512.0F;
// It turns on the spot while it faces this far away from where it goes.
constexpr float turns_on_the_spot = 128.0F;
constexpr float between_footings = 128.0F;
constexpr float between_looks_at_the_ground = 512.0F;

constexpr float time_between_looks = 0.25F;
// It gives up after it has been blocked for this long (1.5C `00496700`).
constexpr float patience = 0.5F;
// How far ahead it checks for obstacles, and the clearance that it keeps from them.
constexpr float looks_ahead = 3072.0F;
constexpr float margin = 48.0F;
// How much closer a step may bring it to an obstacle that it overlaps. This allows for rounding.
constexpr float slack_of_a_step = 1.0F;
constexpr float next_to_nothing = 0.01F;
// The search grid for a path around obstacles, centred on the creature.
constexpr float cell_size = 256.0F;
constexpr int cells_to_the_edge = 24;
constexpr int cells_across = 2 * cells_to_the_edge + 1;
constexpr float to_the_edge = cell_size * static_cast<float>(cells_to_the_edge);
// The number of routes that may fail, at a wall, at a gap in the floor or at water, before the search gives up.
constexpr int max_paths_tried = 12;
// When a route fails, the obstacles within this distance of the failure point are added to the grid.
constexpr float looked_at_again = 1024.0F;
// The time from the start of a search to the use of its result.
constexpr float time_to_search = 0.1F;
// The extra cost of each cell on one side of the straight line, so that two creatures that meet do not keep stepping
// to the same side.
constexpr float cost_of_the_dearer_side = 0.25F * cell_size;

float flat_distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

float distance(const Vec3& a, const Vec3& b) { return length(a - b); }

// The point `distance` away from `from` towards `to`, or `to` if that is nearer.
Vec3 towards(const Vec3& from, const Vec3& to, float distance) {
    const float part = std::min(distance / std::max(flat_distance(from, to), distance), 1.0F);
    return {from.x + (to.x - from.x) * part, from.y, from.z + (to.z - from.z) * part};
}

// The position of a cell of the grid centred on `centre`.
Vec3 place_of(const Vec3& centre, int column, int row) {
    return {centre.x + cell_size * static_cast<float>(column - cells_to_the_edge), centre.y,
            centre.z + cell_size * static_cast<float>(row - cells_to_the_edge)};
}

// Inflates the obstacles by the creature's own size, so that it may be anywhere outside of them. A prop that it
// overlaps is ignored, so that it can get out in any direction. Any other obstacle that it overlaps only stops it
// from going further in, by more than `slack`.
std::vector<Obstacle> as_wide_as_the_path(std::vector<Obstacle> obstacles, const Vec3& position, float half_width,
                                          float slack) {
    for (auto& obstacle : obstacles) {
        const float away = obstacle.distance_to(position);
        obstacle.radius =
            !obstacle.alive && away < obstacle.radius ? 0.0F : std::min(obstacle.radius + half_width, away - slack);
    }
    return obstacles;
}

bool touches(const std::vector<Obstacle>& obstacles, const Vec3& place) {
    return std::ranges::any_of(
        obstacles, [&](const Obstacle& obstacle) { return obstacle.distance_to(place) < obstacle.radius; });
}

bool cross(const Obstacle& obstacle, const Obstacle& path) {
    const auto side = [](const Obstacle& line, const Vec3& place) {
        return (line.to.x - line.from.x) * (place.z - line.from.z) -
               (line.to.z - line.from.z) * (place.x - line.from.x);
    };
    return side(obstacle, path.from) * side(obstacle, path.to) < 0.0F &&
           side(path, obstacle.from) * side(path, obstacle.to) < 0.0F;
}

bool clear_of(const std::vector<Obstacle>& obstacles, const Vec3& from, const Vec3& to) {
    const Obstacle path{from, to};
    return std::ranges::none_of(obstacles, [&](const Obstacle& obstacle) {
        const float radius = obstacle.radius;
        return obstacle.distance_to(from) < radius || obstacle.distance_to(to) < radius ||
               path.distance_to(obstacle.from) < radius || path.distance_to(obstacle.to) < radius ||
               cross(obstacle, path);
    });
}

// Whether a step brings a creature nearer to an obstacle than it was, and closer than `clearance`.
bool bumps(const Obstacles& obstacles, std::uint32_t number, const Body& body, const Vec3& from, const Vec3& to,
           float max_step_height, float clearance) {
    const float slack = clearance > 0.0F ? 0.0F : slack_of_a_step;
    return touches(as_wide_as_the_path(obstacles.around(number, body, to, max_step_height, clearance), from,
                                       body.radius + clearance, slack),
                   to);
}

enum class Cell : std::uint8_t { Unknown, Open, Taken };

// Marks as taken the cells of the grid round `centre` whose centres are inside obstacles.
void take(std::vector<Cell>& cells, const std::vector<Obstacle>& obstacles, const Vec3& centre) {
    const auto cells_from = [](float low, float high, float at) {
        const auto cell = [&](float place) {
            return (std::clamp(place - at, -to_the_edge, to_the_edge) + to_the_edge) / cell_size;
        };
        return std::pair(static_cast<int>(std::ceil(cell(low))), static_cast<int>(std::floor(cell(high))));
    };
    for (const auto& obstacle : obstacles) {
        const auto& from = obstacle.from;
        const auto& to = obstacle.to;
        const float radius = obstacle.radius;
        const auto [left, right] =
            cells_from(std::min(from.x, to.x) - radius, std::max(from.x, to.x) + radius, centre.x);
        const auto [near, far] =
            cells_from(std::min(from.z, to.z) - radius, std::max(from.z, to.z) + radius, centre.z);
        for (int row = near; row <= far; ++row) {
            for (int column = left; column <= right; ++column) {
                auto& cell = cells[static_cast<std::size_t>(row * cells_across + column)];
                if (cell != Cell::Taken && obstacle.distance_to(place_of(centre, column, row)) < radius) {
                    cell = Cell::Taken;
                }
            }
        }
    }
}

// The input of a search for a path around, which runs on its own thread.
struct Search {
    std::uint32_t number = 0;
    Body body;
    Medium medium = Medium::Land;
    float depth = 0;
    bool floats = false;
    float max_step_height = Walk::max_step_height;
    Vec3 from;
    Vec3 to;
    const Paths& paths;
    Obstacles obstacles;
};

// The cells of the shortest path to the destination, or to the edge of the grid when the destination is outside it, or
// else to the nearest reachable cell. Last cell first, without the centre cell. Checks the cells that it visits for
// walls and water.
std::vector<int> shortest_path(std::vector<Cell>& cells, const Search& search) {
    const auto& centre = search.from;
    const auto& to = search.to;
    constexpr int start = cells_to_the_edge * cells_across + cells_to_the_edge;
    struct Reached {
        float covered = std::numeric_limits<float>::infinity();
        int before = start;
        bool passed = false;
    };
    std::vector<Reached> reached(cells.size());
    const auto place = [&](int cell) { return place_of(centre, cell % cells_across, cell / cells_across); };
    const bool leaves_the_grid = std::max(std::abs(to.x - centre.x), std::abs(to.z - centre.z)) > to_the_edge;
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    reached[static_cast<std::size_t>(start)].covered = 0.0F;
    open.emplace(0.0F, start);
    int nearest = start;
    float left = flat_distance(centre, to);
    while (!open.empty()) {
        const int here = open.top().second;
        open.pop();
        if (std::exchange(reached[static_cast<std::size_t>(here)].passed, true)) {
            continue;
        }
        const auto at = place(here);
        const int column = here % cells_across;
        const int row = here / cells_across;
        const bool on_the_edge = column == 0 || row == 0 || column == cells_across - 1 || row == cells_across - 1;
        const float away = flat_distance(at, to);
        if (away < left || (on_the_edge && leaves_the_grid)) {
            nearest = here;
            left = away;
        }
        if (left < cell_size || (on_the_edge && leaves_the_grid)) {
            break;
        }
        if (on_the_edge) {
            continue;
        }
        for (const int step : {-cells_across - 1, -cells_across, -cells_across + 1, -1, 1, cells_across - 1,
                               cells_across, cells_across + 1}) {
            const auto there = place(here + step);
            auto& cell = cells[static_cast<std::size_t>(here + step)];
            if (cell == Cell::Unknown) {
                const bool open_there =
                    search.paths.is_open_space(there, search.depth, search.medium, search.obstacles);
                cell = open_there ? Cell::Open : Cell::Taken;
            }
            const bool on_the_dearer_side =
                (to.x - centre.x) * (there.z - centre.z) > (to.z - centre.z) * (there.x - centre.x);
            const float covered = reached[static_cast<std::size_t>(here)].covered + flat_distance(at, there) +
                                  (on_the_dearer_side ? cost_of_the_dearer_side : 0.0F);
            auto& next = reached[static_cast<std::size_t>(here + step)];
            if (cell == Cell::Open && covered < next.covered) {
                next.covered = covered;
                next.before = here;
                open.emplace(covered + flat_distance(there, to), here + step);
            }
        }
    }
    std::vector<int> path;
    for (int cell = nearest; cell != start; cell = reached[static_cast<std::size_t>(cell)].before) {
        path.push_back(cell);
    }
    return path;
}

// Walks straight from `feet` to `place`, following the height of the floor. False when a wall, water, a gap or an
// obstacle is in the way; `feet` is then where it got to.
bool walk(const Search& search, Vec3& feet, const Vec3& place) {
    const auto start = feet;
    const float length = flat_distance(start, place);
    for (float along = 0.0F; along < length;) {
        along = std::min(along + between_footings, length);
        auto next = towards(start, place, along);
        next.y = feet.y;
        const auto stands = search.floats ? search.paths.floated(feet, next, search.body.height, search.max_step_height,
                                                                 search.obstacles)
                                          : search.paths.footing(next, search.obstacles);
        if (!stands || !search.paths.allows(*stands, search.depth, search.medium) ||
            bumps(search.obstacles, search.number, search.body, feet, *stands, search.max_step_height, margin)) {
            return false;
        }
        feet = *stands;
    }
    return true;
}

// The detour is the end of the first straight part of the shortest path around the obstacle, or of the path to the
// closest reachable cell. When the creature is already at that cell, the result is `barred`.
PathResult search_path(const Search& search) {
    const auto& from = search.from;
    auto feet = from;
    if (walk(search, feet, towards(from, search.to, looks_ahead))) {
        return {};
    }
    std::vector<Cell> cells(static_cast<std::size_t>(cells_across * cells_across));
    const auto take_round = [&](const Vec3& place, float reach) {
        take(cells,
             as_wide_as_the_path(
                 search.obstacles.around(search.number, search.body, place, search.max_step_height, reach), place,
                 search.body.radius + margin, 0.0F),
             from);
    };
    take_round(from, to_the_edge);
    const auto place = [&](int cell) { return place_of(from, cell % cells_across, cell / cells_across); };
    for (int tried = 0; tried < max_paths_tried; ++tried) {
        auto path = shortest_path(cells, search);
        std::ranges::reverse(path);
        feet = from;
        const auto in_the_way = std::ranges::find_if(path, [&](int cell) { return !walk(search, feet, place(cell)); });
        if (in_the_way != path.end()) {
            take_round(feet, looked_at_again);
            cells[static_cast<std::size_t>(*in_the_way)] = Cell::Taken;
            continue;
        }
        if (path.empty()) {
            break;
        }
        // It can walk straight to the first cell. Find the farthest cell that it can walk straight to.
        auto straight = path.begin();
        for (auto left = path.end() - straight; left > 1;) {
            const auto half = left / 2;
            feet = from;
            if (walk(search, feet, place(straight[half]))) {
                straight += half;
                left -= half;
            } else {
                left = half;
            }
        }
        return {place(*straight)};
    }
    return {.detour = std::nullopt, .barred = true};
}

// The contents of the BSP leaf that contains `point`, in level units.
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

float heading_towards(const Vec3& from, const Vec3& to) {
    constexpr float units = heading_units_per_turn / (2.0F * std::numbers::pi_v<float>);
    return heading_units_per_turn / 4.0F - std::atan2(to.z - from.z, to.x - from.x) * units;
}

Vec3 direction_of(float heading) {
    const float angle = heading * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    return {std::sin(angle), 0.0F, std::cos(angle)};
}

std::size_t random_below(std::minstd_rand& random, std::size_t count) {
    return count == 0 ? 0 : (random() >> 8) % count;
}

const Obstacles Paths::no_obstacles;

Paths::Paths(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation, const Obstacles& obstacles)
    : bsp_(&bsp), obstacles_(&obstacles) {
    waypoints_.reserve(navigation.nodes.size());
    for (const auto& node : navigation.nodes) {
        Waypoint waypoint;
        waypoint.position = node.position * level::world_units_per_level_unit;
        waypoint.id = node.id;
        waypoint.at_a_door = (node.flags & door_shut) != 0;
        waypoint.shut = waypoint.at_a_door;
        waypoint.avoided = (node.flags & not_picked & ~door_shut) != 0;
        const auto contents = contents_at(bsp, node.position);
        waypoint.in_water = contents == water_contents;
        waypoint.in_lava = contents == lava_contents || (node.flags & hazard) != 0;
        // shortcut: the game lets water clear this flag only in level 2 of segment 47, the one level with such a
        // waypoint in water; tell the levels apart if another ever has one.
        waypoint.kept_to =
            (node.flags & kept_to_always) != 0 || ((node.flags & kept_to_when_dry) != 0 && !waypoint.in_water);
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

void Paths::open_doors(bool open) {
    for (auto& waypoint : waypoints_) {
        waypoint.shut = waypoint.at_a_door && !open;
    }
}

void Paths::shut_door_at(std::uint16_t id, bool shut) {
    if (const auto waypoint = with_id(id)) {
        waypoints_[*waypoint].shut = shut;
    }
}

std::vector<data::LevelState::Waypoint> Paths::changed_waypoints() const {
    std::vector<data::LevelState::Waypoint> changed;
    for (const auto& waypoint : waypoints_) {
        if (waypoint.shut != waypoint.at_a_door) {
            changed.push_back({waypoint.id, waypoint.shut});
        }
    }
    return changed;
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

std::optional<std::size_t> Paths::wander_destination(std::size_t from, Medium medium, std::minstd_rand& random) const {
    if (closed(waypoints_[from])) {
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
            if (!passed[link] && !next.avoided && !closed(next) && suits(next, medium) &&
                (!next.in_lava || through_hazards)) {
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
            std::vector<std::size_t> path;
            for (auto step = to; step != from; step = before[step]) {
                path.push_back(step);
            }
            return path;
        }
        if (estimate > covered[here] + distance(position(here), position(to))) {
            continue;
        }
        for (const auto link : waypoints_[here].links) {
            const auto& next = waypoints_[link];
            const float along = covered[here] + distance(position(here), next.position);
            if (!closed(next) && suits(next, medium) && (!next.in_lava || through_hazards) &&
                along < covered[link]) {
                covered[link] = along;
                before[link] = here;
                open.emplace(along + distance(next.position, position(to)), link);
            }
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> Paths::place_for_an_encounter(std::size_t from,
                                                         const std::function<bool(const Vec3&)>& is_good,
                                                         std::minstd_rand& random) const {
    constexpr std::size_t max_found = 10;
    std::vector<std::optional<bool>> known(waypoints_.size());
    const auto good = [&](std::size_t waypoint) {
        auto& answer = known[waypoint];
        if (!answer) {
            answer = is_good(position(waypoint));
        }
        return *answer;
    };
    std::vector<float> covered(waypoints_.size(), std::numeric_limits<float>::infinity());
    using Entry = std::pair<float, std::size_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    covered[from] = 0.0F;
    open.emplace(0.0F, from);
    // A waypoint is there once for each good waypoint that links to it, as in the game.
    std::vector<std::size_t> found;
    while (!open.empty()) {
        const auto [so_far, here] = open.top();
        open.pop();
        if (so_far > covered[here]) {
            continue;
        }
        const bool from_a_good_one = good(here);
        for (const auto link : waypoints_[here].links) {
            const auto& next = waypoints_[link];
            if (closed(next) || next.in_lava || next.avoided) {
                continue;
            }
            if (from_a_good_one && good(link)) {
                found.push_back(link);
                if (found.size() == max_found) {
                    return found[random_below(random, max_found)];
                }
            }
            const float along = so_far + distance(position(here), next.position);
            if (along < covered[link]) {
                covered[link] = along;
                open.emplace(along, link);
            }
        }
    }
    return found.empty() ? std::nullopt : std::optional(found[random_below(random, found.size())]);
}

Liquid Paths::liquid_at(const Vec3& place) const {
    if (bsp_ == nullptr) {
        return under_water_ && under_water_(place) ? Liquid::Water : Liquid::None;
    }
    const auto contents = contents_at(*bsp_, place * (1.0F / level::world_units_per_level_unit));
    return contents == water_contents ? Liquid::Water : contents == lava_contents ? Liquid::Lava : Liquid::None;
}

bool Paths::clear(const Vec3& from, const Vec3& to) const {
    constexpr float units = 1.0F / level::world_units_per_level_unit;
    return level::has_line_of_sight(*bsp_, from * units, to * units, obstacles_->doors());
}

bool Paths::sees(const Vec3& feet, float height, const Vec3& others_feet, float others_height, float top) const {
    const auto between = [&](float share) {
        return std::pair(Vec3{feet.x, feet.y + height * share, feet.z},
                         Vec3{others_feet.x, others_feet.y + others_height * share, others_feet.z});
    };
    const auto [from, to] = between(0.5F);
    if (bsp_ != nullptr) {
        const auto [over_it, over_the_other] = between(top);
        return clear(from, to) || clear(over_it, over_the_other);
    }
    const auto steps = std::ceil(distance(from, to) / between_looks_at_the_ground);
    for (float step = 1.0F; step < steps; ++step) {
        const auto at = from + (to - from) * (step / steps);
        if (ground_(at, *obstacles_) > at.y) {
            return false;
        }
    }
    return true;
}

std::optional<Vec3> Paths::meets_the_level(const Vec3& from, const Vec3& to) const {
    std::optional<Vec3> met;
    if (bsp_ != nullptr) {
        constexpr float units = level::world_units_per_level_unit;
        if (!clear(from, to)) {
            met = level::trace(*bsp_, from * (1.0F / units), to * (1.0F / units), obstacles_->doors()) * units;
        }
    } else {
        const auto steps = std::ceil(distance(from, to) / between_looks_at_the_ground);
        for (float step = 1.0F; step <= steps && !met; ++step) {
            const auto at = from + (to - from) * (step / steps);
            if (ground_(at, *obstacles_) > at.y) {
                met = at;
            }
        }
    }
    return met;
}

std::optional<Vec3> Paths::meets(const Vec3& from, const Vec3& to) const {
    const auto met = meets_the_level(from, to);
    const auto prop = obstacles_->meets_a_prop(from, met.value_or(to));
    return prop ? prop : met;
}

bool Paths::walkable(const Vec3& feet, const Vec3& place, bool floats) const {
    if (ground_) {
        return true;
    }
    const float length = flat_distance(feet, place);
    if (!clear({feet.x, feet.y + Walk::eye_height, feet.z}, place)) {
        return false;
    }
    if (floats) {
        return true;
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

std::optional<Vec3> Paths::footing(const Vec3& feet, const Obstacles& obstacles) const {
    const auto surface = obstacles.surface_at(feet.x, feet.z, feet.y + Walk::max_step_height);
    if (ground_) {
        const float ground = ground_(feet, obstacles);
        return Vec3{feet.x, std::max(ground, surface.value_or(ground)), feet.z};
    }
    constexpr float units = 1.0F / level::world_units_per_level_unit;
    // From inside a step the shortest way out may be sideways, so search from above too.
    for (const float lift : {0.0F, Walk::max_step_height}) {
        const Vec3 from = Vec3{feet.x, feet.y + lift, feet.z} * units;
        const auto rest = level::resting_position(*bsp_, from, obstacles.doors());
        if (!rest || rest->x != from.x || rest->z != from.z) {
            continue;
        }
        const float floor = rest->y * level::world_units_per_level_unit;
        if (std::abs(floor - feet.y) <= Walk::max_step_height) {
            return Vec3{feet.x, std::max(floor, surface.value_or(floor)), feet.z};
        }
    }
    return surface && feet.y - *surface <= Walk::max_step_height ? std::optional(Vec3{feet.x, *surface, feet.z})
                                                                 : std::nullopt;
}

std::optional<Vec3> Paths::floated(const Vec3& from, const Vec3& to, float height, float max_step_height,
                                   const Obstacles& obstacles) const {
    if (ground_) {
        return Vec3{to.x, std::max(to.y, ground_(to, obstacles)), to.z};
    }
    constexpr float units = 1.0F / level::world_units_per_level_unit;
    for (const float lift : {std::min(max_step_height, height / 2.0F), height}) {
        const Vec3 up{0.0F, lift, 0.0F};
        if (level::sweep(*bsp_, (from + up) * units, (to + up) * units, obstacles.doors()).normal) {
            return std::nullopt;
        }
    }
    return to;
}

bool Paths::allows(const Vec3& feet, float depth, Medium medium) const {
    const bool goes_anywhere = medium == Medium::Both || (ground_ ? !under_water_ : medium == Medium::Land);
    return goes_anywhere ||
           (liquid_at({feet.x, feet.y + depth, feet.z}) == Liquid::Water) == (medium == Medium::Water);
}

bool Paths::is_open_space(const Vec3& feet, float depth, Medium medium, const Obstacles& obstacles) const {
    constexpr float units = 1.0F / level::world_units_per_level_unit;
    if (bsp_ != nullptr) {
        return level::in_open_space(*bsp_, Vec3{feet.x, feet.y + Walk::max_step_height, feet.z} * units);
    }
    return !under_water_ || medium == Medium::Both || allows(*footing(feet, obstacles), depth, medium);
}

bool Walk::go_to(const Vec3& place, const Paths& paths) {
    std::vector<std::size_t> route;
    const bool keeps_on = goal_ && !route_.empty() && paths.kept_to(route_.back());
    if (keeps_on || !paths.walkable(position, place, floats.has_value())) {
        const auto from = keeps_on ? std::optional(route_.back()) : paths.nearest(eyes(), medium);
        const auto to = paths.nearest(place, medium);
        auto found = from && to ? paths.route(*from, *to, medium) : std::nullopt;
        if (!found) {
            goal_.reset();
            return false;
        }
        route = std::move(*found);
        // The first waypoint is skipped only when the creature can walk straight to the next one, as in the game.
        if (route.empty() || paths.kept_to(*from) ||
            !paths.walkable(position, paths.position(route.back()), floats.has_value())) {
            route.push_back(*from);
        }
    }
    const auto next = [](const std::vector<std::size_t>& path) {
        return path.empty() ? std::nullopt : std::optional(path.back());
    };
    // Keep the detour and search state while the next point of the route stays the same.
    if (!goal_ || next(route) != next(route_)) {
        path_result_ = {};
        next_path_result_ = {};
        until_look_ = 0.0F;
        held_ = 0.0F;
    }
    route_ = std::move(route);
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

float Walk::steps_over() const {
    return floats ? floats->max_step_height : leaps ? max_step_height_in_the_air : max_step_height;
}

float Walk::reach_in(float seconds) const {
    return speed * speed_unit * (leaps ? leap_pace : runs ? run_pace : 1.0F) * seconds;
}

Vec3 Walk::through_the_air(const Vec3& aim, const Vec3& next, float step, const Paths& paths) const {
    // The middle of the body goes to the point.
    const float climb =
        floats ? std::clamp(next.y - body.height / 2.0F, floats->min_y, floats->max_y) - position.y : 0.0F;
    const float share = std::min(step / std::hypot(distance_to(next), climb), 1.0F);
    const auto ahead = towards(position, aim, distance_to(next) * share);
    const auto beside = slide(paths, body, position, ahead - position, steps_over());
    return climb != 0.0F ? climbed(paths, body, beside, climb * share, steps_over()).feet : beside;
}

void Walk::look_ahead(const Vec3& next, const Paths& paths) {
    until_look_ = time_between_looks;
    auto obstacles = paths.obstacles();
    if (goes_after) {
        obstacles.drop_creature(*goes_after);
    }
    const auto in_the_way = as_wide_as_the_path(obstacles.around(number, body, position, steps_over(), looks_ahead),
                                                position, body.radius + margin, 0.0F);
    // This check uses only the props and creatures at the creature's current height. What blocks it, or what it goes
    // around, may be higher or lower, or be water.
    if (!held() && !path_result_.detour && clear_of(in_the_way, position, towards(position, next, looks_ahead))) {
        path_result_ = {};
        return;
    }
    // Search from where the creature will be when it takes the result.
    auto from = position;
    if (const auto later = towards(position, path_result_.detour.value_or(next), reach_in(time_to_search));
        !path_result_.barred && clear_of(in_the_way, position, later)) {
        from = later;
    }
    until_path_result_ = time_to_search;
    next_path_result_ =
        std::async([search = Search{.number = number,
                                    .body = body,
                                    .medium = medium,
                                    .depth = depth(),
                                    .floats = floats.has_value(),
                                    .max_step_height = steps_over(),
                                    .from = from,
                                    .to = next,
                                    .paths = paths,
                                    .obstacles = std::move(obstacles)}] { return search_path(search); });
}

bool Walk::update(float seconds, const Paths& paths) {
    if (!goal_) {
        return true;
    }
    const float reach = std::max(radius + reach_beyond_the_radius, reach_of_a_waypoint);
    while (!route_.empty() && distance_to(paths.position(route_.back())) <= reach) {
        route_.pop_back();
        until_look_ = 0.0F;
    }
    const auto next = route_.empty() ? *goal_ : paths.position(route_.back());
    const float distance = distance_to(next);
    if (distance <= arrival) {
        goal_.reset();
        return true;
    }
    const auto at_the_detour = [&] { return path_result_.detour && distance_to(*path_result_.detour) <= arrival; };
    until_look_ -= seconds;
    until_path_result_ -= seconds;
    if (next_path_result_.valid()) {
        if (until_path_result_ <= 0.0F) {
            path_result_ = next_path_result_.get();
        }
    } else if (!leaps && (at_the_detour() || until_look_ <= 0.0F)) {
        look_ahead(next, paths);
    }
    if (at_the_detour()) {
        path_result_.detour.reset();
    }
    const auto aim = path_result_.detour.value_or(next);
    if (std::abs(turn_to(heading_towards(position, aim), seconds)) >= turns_on_the_spot) {
        return true;
    }
    if (!path_result_.barred) {
        const float step = reach_in(seconds);
        const auto ahead = towards(position, aim, step);
        auto stands = floats || leaps ? through_the_air(aim, next, step, paths) : paths.footing(ahead);
        if (!stands) {
            // shortcut: where a level has no floor in reach, at a cut corner or a gap, it walks straight on; find a
            // way around these too if that becomes noticeable.
            const float climb = (paths.standing_height(next) - position.y) * std::min(step / distance, 1.0F);
            stands = Vec3{ahead.x, position.y + climb, ahead.z};
        }
        // A leap ends on the ground, so the water there counts.
        const auto comes_down =
            leaps && paths.level() == nullptr ? Vec3{stands->x, paths.ground(*stands), stands->z} : *stands;
        const bool stopped_by_a_wall =
            floats && distance_to(*stands) + std::abs(stands->y - position.y) < next_to_nothing;
        if (!stopped_by_a_wall && !bumps(paths.obstacles(), number, body, position, *stands, steps_over(), 0.0F) &&
            paths.allows(position, comes_down, depth(), medium)) {
            position = *stands;
            held_ = 0.0F;
            return true;
        }
        until_look_ = 0.0F;
    }
    held_ += seconds;
    if (held_ >= patience) {
        goal_.reset();
        return false;
    }
    return true;
}

float turn_rate_of(std::size_t body_type) {
    switch (body_type) {
    case 36:
    case 51: return 512.0F;
    case 25:
    case 45: return 768.0F;
    case 16: return 1024.0F;
    default: return 1536.0F;
    }
}

} // namespace odl::simulation
