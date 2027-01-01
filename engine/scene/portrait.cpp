#include "engine/scene/portrait.h"

#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace odl::scene {

namespace {

using formats::Vec3;

// In world units, from the creature's feet: the camera and the light stand in front of it.
constexpr float in_front = 3360.0F;
constexpr float camera_to_its_left = 132.0F;
constexpr float camera_height = 1424.0F;
constexpr float light_height = 2384.0F;
// The creature faces this far to the left of the camera, in units of 1024 to the full turn.
constexpr float turned_from_the_camera = 60.0F;
constexpr level::Colour light_colour{1.0F, 240.0F / 255.0F, 224.0F / 255.0F};
constexpr float range_per_radius = 32.0F;
constexpr float near_plane = 64.0F;
constexpr float far_plane = 65536.0F;

// Of a new character.
constexpr Vec3 hero_light{-1024.0F, 1552.0F, 1440.0F};
constexpr float hero_light_range = 65536.0F;

// The larger of the head's width and height takes this much of the portrait's width: about what the game has for the
// head of a human on a screen 1,280 pixels wide.
constexpr float head_fills = 0.5F;
constexpr float rows_shown = 67.0F;

// In world units. Of a body without a head whose bounding sphere is larger, the game's camera sees a patch of skin.
constexpr float max_radius_of_the_games_shot = 1250.0F;

glm::vec3 as_glm(const Vec3& place) {
    return {place.x, place.y, place.z};
}

// In world units.
struct Head {
    Vec3 middle;
    // The larger of its width and its height.
    float size = 0;
};
// The head as it is seen from `camera`: the vertices that the bone `Bip01 Head`, or a bone under it, moves more than
// any other bone does. What the body wears is not counted. Nothing for a body without that bone or such vertices.
std::optional<Head> head_seen_from(const Vec3& camera, const model::Drawable& body, const model::Pose& pose,
                                   const model::Matrix& transform) {
    const auto head = body.bone_of("Bip01 Head");
    if (!head) {
        return std::nullopt;
    }
    const auto& bones = body.models.front().bones;
    std::vector<bool> of_the_head(bones.size(), false);
    for (std::size_t bone = *head; bone < bones.size(); ++bone) {
        of_the_head[bone] = bone == *head || (bones[bone].parent && of_the_head[*bones[bone].parent]);
    }
    std::vector<Vec3> vertices;
    for (std::size_t number = 0; number < body.meshes.size(); ++number) {
        const auto& mesh = body.meshes[number];
        if (mesh.model != 0 || mesh.bones.empty() || !(mesh.rigid || mesh.has_weights())) {
            continue;
        }
        std::vector<std::uint32_t> moved;
        for (std::uint32_t vertex = 0; vertex < mesh.vertices.size(); ++vertex) {
            std::size_t strongest = 0;
            if (!mesh.rigid) {
                const auto weights = std::span(mesh.bone_weights).subspan(vertex * mesh.weights_per_vertex,
                                                                           mesh.weights_per_vertex);
                const auto heaviest = std::ranges::max_element(weights) - weights.begin();
                strongest = mesh.bone_indices[vertex * mesh.weights_per_vertex + static_cast<std::size_t>(heaviest)];
            }
            const auto bone = strongest < mesh.bones.size() ? mesh.bones[strongest] : std::nullopt;
            if (bone && of_the_head[*bone]) {
                moved.push_back(vertex);
            }
        }
        for (const auto& position : body.skinned_positions(pose, number, moved)) {
            vertices.push_back(level::world_position(transform, position));
        }
    }
    if (vertices.empty()) {
        return std::nullopt;
    }
    Vec3 sum;
    for (const auto& vertex : vertices) {
        sum = sum + vertex;
    }
    const auto to_the_head = sum * (1.0F / static_cast<float>(vertices.size())) - camera;
    const auto ahead = to_the_head * (1.0F / length(to_the_head));
    auto right = cross({0.0F, 1.0F, 0.0F}, ahead);
    right = right * (1.0F / length(right));
    const auto up = cross(ahead, right);
    constexpr float max_float = std::numeric_limits<float>::max();
    Vec3 min_corner{max_float, max_float, max_float};
    Vec3 max_corner{-max_float, -max_float, -max_float};
    for (const auto& vertex : vertices) {
        const Vec3 seen{dot(vertex - camera, right), dot(vertex - camera, up), dot(vertex - camera, ahead)};
        min_corner = {std::min(min_corner.x, seen.x), std::min(min_corner.y, seen.y), std::min(min_corner.z, seen.z)};
        max_corner = {std::max(max_corner.x, seen.x), std::max(max_corner.y, seen.y), std::max(max_corner.z, seen.z)};
    }
    const auto middle = (min_corner + max_corner) * 0.5F;
    return Head{camera + right * middle.x + up * middle.y + ahead * middle.z,
                std::max(max_corner.x - min_corner.x, max_corner.y - min_corner.y)};
}

// Everything of the portrait but its camera.
Portrait lit_portrait(const PortraitSubject& subject, const data::BodyTable& bodies, const PortraitShot& shot,
                      float light_range, float units) {
    Portrait portrait;
    portrait.turned = subject.creature;
    portrait.turned.heading = shot.heading;
    portrait.turned.pitch = 0.0F;
    portrait.turned.transform = level::transform_of(portrait.turned, bodies);
    const auto& transform = portrait.turned.transform;
    const glm::vec3 centre(render::ModelRenderer::axis_conversion() * glm::make_mat4(transform.data()) *
                           subject.centre);
    const level::PointLight light{shot.light, light_range, light_colour, false, true};
    const level::InReach reaches{0, 1.0F};
    const auto lighting = level::lighting_by({&reaches, 1}, {&light, 1}, {centre.x, centre.y, centre.z}, subject.radius,
                                             subject.factors, subject.is_player);
    portrait.light = {as_glm(shot.light * units), 1.0F, glm::vec3(0.0F)};
    if (!lighting.lights.empty()) {
        portrait.light.range = lighting.lights.front().range * units;
        portrait.light.colour = glm::make_vec3(lighting.lights.front().colour.data());
    }
    portrait.ambient = glm::make_vec3(lighting.ambient.data());
    portrait.specular = glm::make_vec3(lighting.specular.data());
    return portrait;
}

} // namespace

PortraitShot portrait_shot(const Vec3& feet, float heading) {
    constexpr float turn = simulation::heading_units_per_turn;
    const auto front = feet + simulation::direction_of(heading) * in_front;
    const auto right = simulation::direction_of(heading + turn / 4.0F);
    PortraitShot shot{front - right * camera_to_its_left + Vec3{0.0F, camera_height, 0.0F},
                      front + Vec3{0.0F, light_height, 0.0F}};
    shot.heading = std::fmod(simulation::heading_towards(feet, shot.camera) - turned_from_the_camera + turn, turn);
    return shot;
}

float portrait_field_of_view(float screen_width, float screen_height) {
    const float focal_length = std::max(screen_width, screen_height) / camera::steam_zoom;
    return 2.0F * std::atan(static_cast<float>(portrait_size) / 2.0F / focal_length);
}

model::Pose portrait_pose(const model::Drawable& body, const model::AnimationSet& animations) {
    model::Playback standing;
    standing.play(animations, simulation::creature_stance::at_ease, 0.0);
    return model::pose_at(body, animations, standing, 0.0);
}

Portrait portrait_of(const PortraitSubject& subject, const data::BodyTable& bodies, float field_of_view, float units,
                     float first_row) {
    const auto& feet = subject.creature.position;
    const auto shot = portrait_shot(feet, subject.creature.heading);
    auto portrait = lit_portrait(subject, bodies, shot, range_per_radius * subject.radius, units);
    const auto& transform = portrait.turned.transform;

    auto camera = shot.camera;
    Vec3 looks_at;
    auto helm = level::bone_world_position(*subject.body, *subject.pose, transform, "ArrowHead");
    if (!helm) {
        helm = level::bone_world_position(*subject.body, *subject.pose, transform, "HelmBase");
    }
    auto head = head_seen_from(shot.camera, *subject.body, *subject.pose, transform);
    if (!head && (!helm || subject.radius > max_radius_of_the_games_shot)) {
        // With the radius for the size of the head, the whole body is as wide as the portrait.
        const auto& centre = subject.centre;
        head = Head{level::world_position(transform, {centre.x, centre.y, centre.z}), subject.radius};
    }
    if (head) {
        // From the side that the game sees it from, and from as far as fits it to what the frame shows.
        const float across_per_distance = 2.0F * std::tan(field_of_view / 2.0F);
        const float distance = head->size / (head_fills * across_per_distance);
        const auto to_the_camera = shot.camera - head->middle;
        camera = head->middle + to_the_camera * (distance / length(to_the_camera));
        constexpr auto rows = static_cast<float>(portrait_size);
        const float under_the_middle = (first_row + rows_shown / 2.0F) / rows - 0.5F;
        looks_at = head->middle + Vec3{0.0F, under_the_middle * across_per_distance * distance, 0.0F};
    } else {
        looks_at = *helm;
    }
    portrait.camera = {render::ModelRenderer::perspective(field_of_view, 1.0F, near_plane * units, far_plane * units) *
                           glm::lookAtLH(glm::vec3(0.0F), as_glm(looks_at - camera), glm::vec3(0.0F, 1.0F, 0.0F)),
                       glm::dvec3(as_glm(camera * units))};
    return portrait;
}

Portrait figure_of(const PortraitSubject& subject, const data::BodyTable& bodies, const FigureShot& figure,
                   const FigureArea& area, float units) {
    constexpr float turn = simulation::heading_units_per_turn;
    const auto& screen = figure.screen;
    const auto& feet = subject.creature.position;
    const auto ahead = simulation::direction_of(subject.creature.heading);
    const auto right = simulation::direction_of(subject.creature.heading + turn / 4.0F);
    const auto front = feet + ahead * figure.ahead;
    PortraitShot shot{front - right * figure.to_the_left + Vec3{0.0F, figure.eye_height, 0.0F},
                      front + Vec3{0.0F, figure.light_height, 0.0F}};
    shot.heading =
        std::fmod(simulation::heading_towards(feet, shot.camera) + figure.turned_past_the_camera + turn, turn);

    auto portrait = lit_portrait(subject, bodies, shot, range_per_radius * subject.radius, units);
    const float focal_length = screen.x / figure.zoom;
    const glm::vec2 size{area.width, area.height};
    const auto middle = (glm::vec2(area.x, area.y) + size / 2.0F) / screen * 2.0F - 1.0F;
    const auto larger = screen / size;
    const auto part = glm::scale(glm::translate(glm::mat4(1.0F), glm::vec3(-middle * larger, 0.0F)),
                                 glm::vec3(larger, 1.0F));
    portrait.camera = {part *
                           render::ModelRenderer::perspective(2.0F * std::atan(screen.y / 2.0F / focal_length),
                                                              screen.x / screen.y, near_plane * units,
                                                              far_plane * units) *
                           glm::lookAtLH(glm::vec3(0.0F), as_glm(ahead * -1.0F), glm::vec3(0.0F, 1.0F, 0.0F)),
                       glm::dvec3(as_glm(shot.camera * units))};
    return portrait;
}

HeroShot collectors_hero(std::size_t body_type, float screen_width, float screen_height) {
    const auto to_the_left = [&] {
        switch (body_type) {
        case 30: return 738.0F;
        case 32: return 746.0F;
        case 33:
        case 76: return 727.0F;
        case 64: return 747.0F;
        case 65: return 739.0F;
        default: return 748.0F;
        }
    }();
    return {30.0F, 512.0F, {-to_the_left, -946.0F, 3705.0F}, 800.0F / camera::collectors_zoom, {400.0F, 300.0F},
            {screen_width, screen_height}};
}

HeroShot steam_hero(float screen_width, float screen_height) {
    const float ahead = (0.8F - screen_height / screen_width) / 0.2F * 648.0F + 2810.0F;
    const glm::vec2 screen{screen_width, screen_height};
    return {13.0F, 567.0F, {675.0F, -1008.0F, ahead}, std::max(screen_width, screen_height) / camera::steam_zoom,
            screen / 2.0F, screen};
}

Portrait hero_of(const PortraitSubject& subject, const data::BodyTable& bodies, const HeroShot& hero, float units) {
    auto portrait = lit_portrait(subject, bodies, {{}, hero_light, hero.heading}, hero_light_range, units);
    const auto middle = hero.middle / hero.screen * 2.0F - 1.0F;
    const float pitch = hero.pitch / simulation::heading_units_per_turn * glm::two_pi<float>();
    portrait.camera.view_projection =
        glm::translate(glm::mat4(1.0F), glm::vec3(middle, 0.0F)) *
        render::ModelRenderer::perspective(2.0F * std::atan(hero.screen.y / 2.0F / hero.focal_length),
                                           hero.screen.x / hero.screen.y, near_plane * units, far_plane * units) *
        glm::lookAtLH(glm::vec3(0.0F), {0.0F, -std::sin(pitch), std::cos(pitch)}, glm::vec3(0.0F, 1.0F, 0.0F));
    portrait.camera.position = glm::dvec3(0.0);
    return portrait;
}

TakePortrait portrait_on(float screen_width, float screen_height, float first_row) {
    return [field_of_view = portrait_field_of_view(screen_width, screen_height), first_row](
               const PortraitSubject& subject, const data::BodyTable& bodies, float units) {
        return portrait_of(subject, bodies, field_of_view, units, first_row);
    };
}

TakePortrait figure_in(const FigureShot& figure, const FigureArea& area) {
    return [figure, area](const PortraitSubject& subject, const data::BodyTable& bodies, float units) {
        return figure_of(subject, bodies, figure, area, units);
    };
}

} // namespace odl::scene
