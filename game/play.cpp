#include "play.h"

#include "engine/camera/perspective.h"
#include "engine/platform/window.h"
#include "engine/render/model_renderer.h"
#include "engine/scene/view.h"
#include "engine/simulation/collision.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace odl;
using formats::Vec3;

namespace {

// shortcut: a human man of the game's table of bodies leads until characters can be made.
constexpr std::size_t leaders_body = 30;
constexpr float level_units_per_world_unit = 1.0F / level::world_units_per_level_unit;
constexpr float nearest = 32.0F;
constexpr float farthest_in_a_level = 960000.0F;
// Under a waypoint or an arrival.
constexpr float farthest_floor = 4096.0F;
constexpr std::size_t blocks_taken_a_frame = 4;
constexpr float reach = 2048.0F;
// The cosine of the angle to either side of where the leader faces.
constexpr float in_front = 0.5F;
constexpr float turn = 2.0F * std::numbers::pi_v<float>;

float radians(float units) { return units * turn / data::SegmentArrival::heading_units_per_turn; }

struct Spot {
    Vec3 feet;
    float heading = 0;
};

// Where the party arrives in the segment of a level, if that is on this level.
std::optional<Spot> arrival_on(const assets::Level& level, const data::SegmentTable& segments) {
    const auto arrival = level.place ? segments.segment(level.place->segment).arrival_by(0) : std::nullopt;
    if (!arrival || level.bsp.models.empty()) {
        return std::nullopt;
    }
    const Vec3 feet{static_cast<float>(arrival->x - level.x), static_cast<float>(arrival->y),
                    static_cast<float>(arrival->z - level.z)};
    const auto& [low, high] = std::pair(level.bsp.models.front().mins, level.bsp.models.front().maxs);
    const auto at = feet * level_units_per_world_unit;
    const bool inside = at.x >= low.x && at.x <= high.x && at.z >= low.z && at.z <= high.z;
    return inside ? std::optional(Spot{feet, static_cast<float>(arrival->heading)}) : std::nullopt;
}

// Some levels begin with waypoints that nothing leads to, outside their walls.
Spot first_linked_waypoint(const assets::Level& level) {
    for (const auto& waypoint : level.navigation.nodes) {
        const auto link = std::ranges::find_if(
            waypoint.links, [](std::int16_t to) { return to != formats::LevelNavigation::none; });
        if (link != waypoint.links.end()) {
            const auto way = level.navigation.nodes[static_cast<std::size_t>(*link)].position - waypoint.position;
            return {waypoint.position * level::world_units_per_level_unit,
                    std::atan2(way.x, way.z) / turn * data::SegmentArrival::heading_units_per_turn};
        }
    }
    throw std::runtime_error(level.name + " has nowhere to start");
}

Spot arrival_on_the_overworld(const terrain::Land& land, const data::SegmentTable& segments) {
    const auto arrival = segments.segment(scene::OverworldScene::segment).arrival_by(0);
    if (!arrival) {
        throw std::runtime_error("the party arrives nowhere on the overworld");
    }
    return {{static_cast<float>(arrival->x), static_cast<float>(land.height_at(arrival->x, arrival->z)),
             static_cast<float>(arrival->z)},
            static_cast<float>(arrival->heading)};
}

} // namespace

Play::Play(const render::Device& device, VkRenderPass render_pass, const Game& game, const Start& start)
    : steam_release_(game.install.is_steam_release()) {
    const auto& segments = game.tables.segments;
    if (start.level) {
        level_.emplace(device, render_pass, game.install, &game.tables, &game.models);
        level_->hour = start.hour;
        level_->load(game.levels.load(game.levels.find(*start.level)));
        const auto arrival = arrival_on(level_->level(), segments);
        auto [feet, heading] = arrival ? *arrival : first_linked_waypoint(level_->level());
        if (const auto floor = simulation::floor_near(simulation().paths(), feet, 0.0F, farthest_floor)) {
            feet.y = floor->height;
        }
        level_->lead(leaders_body, feet, heading);
    } else {
        overworld_.emplace(device, render_pass, game.install, game.tables, &game.models);
        if (overworld_->simulation() == nullptr) {
            throw std::runtime_error("the overworld needs the game's props and monsters");
        }
        overworld_->hour = start.hour;
        const auto [feet, heading] = arrival_on_the_overworld(overworld_->land(), segments);
        overworld_->lead(leaders_body, feet, heading);
        overworld_->load_whole_view({feet.x, feet.y, feet.z});
    }
    simulation().set_blocked_doors_try_again(start.blocked_doors_try_again);
    follow(0.0F, false);
}

float Play::scene_units() const { return level_ ? level_units_per_world_unit : 1.0F; }

glm::dvec3 Play::camera_position() const {
    const auto position = camera_.position() * scene_units();
    return {position.x, position.y, position.z};
}

void Play::follow(float seconds, bool holds_the_swing) {
    const auto& movement = leader().movement;
    using Motion = simulation::PartyMovement::Motion;
    const camera::Followed whom{movement.drawn_feet(),
                                movement.body().height,
                                movement.heading(),
                                movement.look(),
                                movement.motion() == Motion::Walks || movement.motion() == Motion::Runs,
                                movement.in_the_air()};
    camera_.update(seconds, whom, level_ ? level_->barriers() : overworld_->barriers(), holds_the_swing);
}

void Play::advance(float seconds, const Controls::Input& input) {
    simulation().steer(input.steering);
    if (level_) {
        level_->advance(seconds, camera_position(), std::nullopt);
    } else {
        overworld_->advance(seconds, camera_position(), std::nullopt);
        overworld_->stream(camera_position(), blocks_taken_a_frame);
    }
    camera_.zoom(input.zoom);
    camera_.swing(input.swing);
    follow(seconds, input.holds_the_swing);
}

std::optional<float> Play::in_reach(const Vec3& centre, float radius) const {
    const auto& movement = leader().movement;
    const auto way = centre - simulation::member_at(movement.feet()).middle();
    const float flat = std::hypot(way.x, way.z);
    const float away = length(way) - radius;
    const float heading = radians(movement.heading());
    const bool beside = away <= movement.body().radius;
    const bool ahead = way.x * std::sin(heading) + way.z * std::cos(heading) >= flat * in_front;
    return away <= reach && (beside || ahead) ? std::optional(std::max(away, 0.0F)) : std::nullopt;
}

void Play::use_what_is_ahead() {
    float nearest_so_far = std::numeric_limits<float>::infinity();
    const auto is_nearest = [&](const std::optional<float>& away) {
        const bool nearer = away && *away < nearest_so_far;
        nearest_so_far = nearer ? *away : nearest_so_far;
        return nearer;
    };
    std::optional<std::uint32_t> prop;
    if (level_) {
        for (const auto& usable : level_->usable_props()) {
            if (is_nearest(in_reach(usable.sphere->centre, usable.sphere->radius))) {
                prop = usable.object;
            }
        }
    }
    simulation::Actor* character = nullptr;
    for (auto& actor : simulation().actors()) {
        if (actor.is_seen() && !actor.life.dead() &&
            is_nearest(in_reach(actor.middle(), actor.life.body().height / 2.0F))) {
            character = &actor;
        }
    }
    if (character != nullptr) {
        character->life.speak();
    } else if (prop) {
        level_->use(*prop);
    }
}

void Play::move_doors() { simulation().open_doors(!simulation().doors().are_open()); }

void Play::draw(VkCommandBuffer commands, VkExtent2D extent) {
    const float aspect = platform::aspect(extent);
    const float farthest = level_ ? farthest_in_a_level : static_cast<float>(overworld_->view_distance);
    const auto ahead = camera_.ahead();
    const scene::Camera camera{
        render::ModelRenderer::perspective(
            camera::vertical_field_of_view(steam_release_ ? camera::steam_zoom : camera::collectors_zoom, aspect),
            aspect, nearest * scene_units(), farthest * scene_units()) *
            glm::lookAtLH(glm::vec3(0.0F), glm::vec3(ahead.x, ahead.y, ahead.z), glm::vec3(0.0F, 1.0F, 0.0F)),
        camera_position()};
    const auto& movement = leader().movement;
    const scene::LightBearer bearer{movement.drawn_feet() * scene_units(), radians(movement.heading())};
    if (level_) {
        level_->draw(commands, extent, camera, bearer);
    } else {
        overworld_->draw(commands, extent, camera, bearer);
    }
}

render::Colour Play::clear_colour() const {
    return scene::clear_colour(level_ ? level_->fog() : std::optional(overworld_->fog(camera_position())));
}
