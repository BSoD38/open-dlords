#include "engine/scene/portrait.h"

#include "engine/model/world_transform.h"
#include "engine/simulation/creature_animation.h"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>

using namespace odl;

TEST_CASE("the shot of a portrait has the camera and the light in front of the creature, which is turned aside") {
    // Faces along z, with x to its right.
    const auto shot = scene::portrait_shot({1000.0F, 50.0F, 2000.0F}, 0.0F);
    CHECK(shot.camera.x == doctest::Approx(1000.0F - 132.0F));
    CHECK(shot.camera.y == doctest::Approx(50.0F + 1424.0F));
    CHECK(shot.camera.z == doctest::Approx(2000.0F + 3360.0F));
    CHECK(shot.light.x == doctest::Approx(1000.0F).epsilon(0.0001));
    CHECK(shot.light.y == doctest::Approx(50.0F + 2384.0F));
    CHECK(shot.light.z == doctest::Approx(2000.0F + 3360.0F));
    // 60 units to the left of the camera, which is itself a little to the left.
    const float to_the_camera = std::atan(132.0F / 3360.0F) * 1024.0F / (2.0F * std::numbers::pi_v<float>);
    CHECK(shot.heading == doctest::Approx(1024.0F - 60.0F - to_the_camera));

    SUBCASE("whatever way the creature faced, it is seen from the same side") {
        const auto turned = scene::portrait_shot({1000.0F, 50.0F, 2000.0F}, 256.0F);
        CHECK(turned.camera.x == doctest::Approx(1000.0F + 3360.0F));
        CHECK(turned.camera.z == doctest::Approx(2000.0F + 132.0F));
        CHECK(turned.heading == doctest::Approx(256.0F - 60.0F - to_the_camera));
    }
}

TEST_CASE("a portrait shows less of a creature the wider the screen is") {
    // A square of 128 pixels in the middle of a view whose focal length is the larger side over 1.3.
    CHECK(std::tan(scene::portrait_field_of_view(1280.0F, 1024.0F) / 2.0F) == doctest::Approx(64.0F * 1.3F / 1280.0F));
    CHECK(std::tan(scene::portrait_field_of_view(600.0F, 800.0F) / 2.0F) == doctest::Approx(64.0F * 1.3F / 800.0F));
    CHECK(scene::portrait_field_of_view(1920.0F, 1080.0F) < scene::portrait_field_of_view(1280.0F, 1024.0F));
}

namespace {

// A body of the body table's first entry with one bone, 1,800 over its feet and 100 in front of them.
struct Standing {
    data::BodyTable bodies;
    model::Drawable body;
    model::Pose pose;
    scene::PortraitSubject subject;

    explicit Standing(const char* bone) {
        bodies.body_types.emplace_back().model.scale = 1.0F;
        body.models.push_back({"body", {{bone, std::nullopt, {}, model::identity}}});
        pose = body.initial_pose();
        // In the axes of a model, which has z up and y to the back.
        pose.bones = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -100, 1800, 1}};
        subject.creature.position = {1000.0F, 50.0F, 2000.0F};
        subject.height = 2000.0F;
        subject.body = &body;
        subject.pose = &pose;
        subject.centre = {0.0F, 0.0F, 900.0F, 1.0F};
        subject.radius = 1000.0F;
        subject.factors = {1.33F, 0.5F, 0.65F};
    }
};

glm::vec3 on_the_picture(const scene::Portrait& portrait, const formats::Vec3& place, float units) {
    const auto clip = portrait.camera.view_projection *
                      glm::vec4(glm::vec3(place.x, place.y, place.z) * units - glm::vec3(portrait.camera.position), 1.0F);
    return glm::vec3(clip) / clip.w;
}

} // namespace

TEST_CASE("a portrait is taken of a creature that stands at ease and upright, whatever it does") {
    Standing standing("HelmBase");
    formats::Gr2Scene::Curve along_x{1, {0.0F, 1.0F}, {7.0F, 0.0F, 0.0F, 9.0F, 0.0F, 0.0F}};
    model::AnimationSet animations;
    animations.animations[simulation::creature_stance::fighting] = {1.0F, {{{"HelmBase", along_x, {}, {}}}}};
    CHECK(scene::portrait_pose(standing.body, animations).bones == standing.body.pose(nullptr, 0.0F).bones);

    animations.animations[simulation::creature_stance::at_ease] = {1.0F, {{{"HelmBase", along_x, {}, {}}}}};
    CHECK(scene::portrait_pose(standing.body, animations).bones.front()[12] == doctest::Approx(7.0F));

    standing.subject.creature.pitch = 100.0F;
    const auto portrait = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F);
    CHECK(portrait.turned.pitch == 0.0F);
    CHECK(portrait.turned.transform == model::world_transform({1000.0F, 50.0F, 2000.0F},
                                                              {0.0F, portrait.turned.heading, 0.0F}, 1.0F));
}

TEST_CASE("a portrait looks at the bone of the helm of the turned creature") {
    Standing standing("HelmBase");
    const auto portrait = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F);
    CHECK(portrait.turned.heading == doctest::Approx(scene::portrait_shot({1000.0F, 50.0F, 2000.0F}, 0.0F).heading));
    CHECK(portrait.turned.transform == model::world_transform({1000.0F, 50.0F, 2000.0F},
                                                              {0.0F, portrait.turned.heading, 0.0F}, 1.0F));
    CHECK(portrait.camera.position.x == doctest::Approx(868.0));
    CHECK(portrait.camera.position.y == doctest::Approx(1474.0));
    CHECK(portrait.camera.position.z == doctest::Approx(5360.0));

    const auto way = 2.0F * std::numbers::pi_v<float> * portrait.turned.heading / 1024.0F;
    const formats::Vec3 head{1000.0F + 100.0F * std::sin(way), 1850.0F, 2000.0F + 100.0F * std::cos(way)};
    const auto middle = on_the_picture(portrait, head, 1.0F);
    CHECK(middle.x == doctest::Approx(0.0F).epsilon(0.001));
    CHECK(middle.y == doctest::Approx(0.0F).epsilon(0.001));
    // Vulkan's y points down, and what is to the creature's left is on the right of the picture.
    CHECK(on_the_picture(portrait, head + formats::Vec3{0.0F, 100.0F, 0.0F}, 1.0F).y < 0.0F);
    CHECK(on_the_picture(portrait, head + formats::Vec3{-100.0F, 0.0F, 0.0F}, 1.0F).x > 0.0F);

    SUBCASE("a bone named ArrowHead comes before it, and a body without either is looked at near its top") {
        Standing with_arrow("ArrowHead");
        const auto aimed = scene::portrait_of(with_arrow.subject, with_arrow.bodies, 0.2F, 1.0F);
        CHECK(aimed.camera.view_projection == portrait.camera.view_projection);

        Standing bare("Spine");
        const auto topped = scene::portrait_of(bare.subject, bare.bodies, 0.2F, 1.0F);
        const auto top = on_the_picture(topped, {1000.0F, 50.0F + 0.925F * 2000.0F, 2000.0F}, 1.0F);
        CHECK(top.x == doctest::Approx(0.0F).epsilon(0.001));
        CHECK(top.y == doctest::Approx(0.0F).epsilon(0.001));
    }
    SUBCASE("in the units of a scene") {
        const auto small = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F / 16.0F);
        CHECK(small.camera.position.z == doctest::Approx(5360.0 / 16.0));
        CHECK(small.light.position.y == doctest::Approx(2434.0F / 16.0F));
        CHECK(small.light.range == doctest::Approx(32000.0F / 16.0F));
        const auto same = on_the_picture(small, head, 1.0F / 16.0F);
        CHECK(same.x == doctest::Approx(0.0F).epsilon(0.001));
        CHECK(same.y == doctest::Approx(0.0F).epsilon(0.001));
    }
}

TEST_CASE("one warm light from the front and above is all that lights a portrait") {
    Standing standing("HelmBase");
    const auto portrait = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F);
    CHECK(portrait.light.position.x == doctest::Approx(1000.0F).epsilon(0.0001));
    CHECK(portrait.light.position.y == doctest::Approx(2434.0F));
    CHECK(portrait.light.position.z == doctest::Approx(5360.0F));
    CHECK(portrait.light.range == doctest::Approx(32.0F * 1000.0F));
    CHECK(portrait.light.colour.r == doctest::Approx(1.33F));
    CHECK(portrait.light.colour.g == doctest::Approx(1.33F * 240.0F / 255.0F));
    CHECK(portrait.light.colour.b == doctest::Approx(1.33F * 224.0F / 255.0F));

    // The centre of the body is 950 over the ground, and the light 3,360 in front of the feet.
    const float left = 1.0F - std::hypot(3360.0F, 2434.0F - 950.0F) / 32000.0F;
    CHECK(portrait.ambient.r == doctest::Approx(left * 0.33F * 0.65F * 0.7F));
    CHECK(portrait.ambient.b == doctest::Approx(left * 0.33F * 0.65F * 0.7F * 224.0F / 255.0F));
    CHECK(portrait.specular.g == doctest::Approx(left * 0.5F * 240.0F / 255.0F));

    SUBCASE("the member that the player leads takes less of the light and more of its ambient light") {
        standing.subject.leads = true;
        const auto own = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F);
        CHECK(own.light.colour.r == doctest::Approx(1.33F * 0.7F));
        CHECK(own.ambient.r == doctest::Approx(left * 0.33F * 0.65F));
        CHECK(own.specular.g == doctest::Approx(portrait.specular.g));
    }
    SUBCASE("a body without a bounding sphere is left dark") {
        standing.subject.radius = 0.0F;
        const auto dark = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F);
        CHECK(dark.light.colour == glm::vec3(0.0F));
        CHECK(dark.ambient == glm::vec3(0.0F));
    }
}
