#include "engine/scene/portrait.h"

#include "engine/camera/perspective.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>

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
constexpr float height_looked_at = 0.925F;
constexpr level::Colour light_colour{1.0F, 240.0F / 255.0F, 224.0F / 255.0F};
constexpr float range_per_radius = 32.0F;
constexpr float nearest = 64.0F;
constexpr float farthest = 65536.0F;

glm::vec3 as_glm(const Vec3& place) {
    return {place.x, place.y, place.z};
}

} // namespace

PortraitShot portrait_shot(const Vec3& feet, float heading) {
    constexpr float turn = simulation::heading_units_per_turn;
    const auto front = feet + simulation::way_of(heading) * in_front;
    const auto right = simulation::way_of(heading + turn / 4.0F);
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

Portrait portrait_of(const PortraitSubject& subject, const data::BodyTable& bodies, float field_of_view, float units) {
    const auto& feet = subject.creature.position;
    const auto shot = portrait_shot(feet, subject.creature.heading);
    Portrait portrait;
    portrait.turned = subject.creature;
    portrait.turned.heading = shot.heading;
    portrait.turned.pitch = 0.0F;
    portrait.turned.transform = level::transform_of(portrait.turned, bodies);
    const auto& transform = portrait.turned.transform;

    auto head = level::bone_world_position(*subject.body, *subject.pose, transform, "ArrowHead");
    if (!head) {
        head = level::bone_world_position(*subject.body, *subject.pose, transform, "HelmBase");
    }
    const auto looks_at = head.value_or(feet + Vec3{0.0F, subject.height * height_looked_at, 0.0F});
    portrait.camera = {render::ModelRenderer::perspective(field_of_view, 1.0F, nearest * units, farthest * units) *
                           glm::lookAtLH(glm::vec3(0.0F), as_glm(looks_at - shot.camera), glm::vec3(0.0F, 1.0F, 0.0F)),
                       glm::dvec3(as_glm(shot.camera * units))};

    const glm::vec3 centre(render::ModelRenderer::axis_conversion() * glm::make_mat4(transform.data()) *
                           subject.centre);
    const level::PointLight light{shot.light, range_per_radius * subject.radius, light_colour, false, true};
    const level::InReach reaches{0, 1.0F};
    const auto lighting = level::lighting_by({&reaches, 1}, {&light, 1}, {centre.x, centre.y, centre.z},
                                             subject.radius, subject.factors, subject.leads);
    portrait.light = {as_glm(shot.light * units), 1.0F, glm::vec3(0.0F)};
    if (!lighting.lights.empty()) {
        portrait.light.range = lighting.lights.front().range * units;
        portrait.light.colour = glm::make_vec3(lighting.lights.front().colour.data());
    }
    portrait.ambient = glm::make_vec3(lighting.ambient.data());
    portrait.specular = glm::make_vec3(lighting.specular.data());
    return portrait;
}

} // namespace odl::scene
