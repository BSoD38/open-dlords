#include "engine/scene/portrait.h"

#include "engine/level/props.h"
#include "engine/model/world_transform.h"
#include "engine/simulation/creature_animation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <utility>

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

TEST_CASE("the view of a portrait is narrower the wider the screen is") {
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
        subject.body = &body;
        subject.pose = &pose;
        subject.centre = {0.0F, 0.0F, 900.0F, 1.0F};
        subject.radius = 1000.0F;
        subject.factors = {1.33F, 0.5F, 0.65F};
    }
};

glm::vec3 on_the_portrait(const scene::Portrait& portrait, const formats::Vec3& place, float units) {
    const auto clip = portrait.camera.view_projection *
                      glm::vec4(glm::vec3(place.x, place.y, place.z) * units - glm::vec3(portrait.camera.position), 1.0F);
    return glm::vec3(clip) / clip.w;
}

// In the axes of a model.
struct Box {
    formats::Vec3 min_corner;
    formats::Vec3 max_corner;
};

model::Mesh box_on(std::size_t bone, const Box& box) {
    model::Mesh mesh;
    for (const float x : {box.min_corner.x, box.max_corner.x}) {
        for (const float y : {box.min_corner.y, box.max_corner.y}) {
            for (const float z : {box.min_corner.z, box.max_corner.z}) {
                mesh.vertices.push_back({{x, y, z}, {}, {}});
            }
        }
    }
    mesh.bones = {bone};
    return mesh;
}

// A body with the bone `Bip01 Head`, the bone `jaw` under it and the bone `Bip01 Spine` beside it. The head is a
// box 300 high over the feet, rigidly bound to its bone.
struct Headed : Standing {
    Box head{{-50.0F, -150.0F, 1700.0F}, {50.0F, -50.0F, 2000.0F}};

    Headed() : Standing("Bip01 Head") {
        body.models.front().bones.push_back({"jaw", std::size_t{0}, {}, model::identity});
        body.models.front().bones.push_back({"Bip01 Spine", std::nullopt, {}, model::identity});
        body.meshes.push_back(box_on(0, head));
        pose = body.initial_pose();
    }
};

// Where the portrait has a box of the turned creature: its middle, and the larger of its width and its height. The
// portrait is 2 wide and 2 high, with y down.
std::pair<glm::vec2, float> seen(const scene::Portrait& portrait, const Box& box) {
    glm::vec2 min_corner(2.0F);
    glm::vec2 max_corner(-2.0F);
    for (const auto& vertex : box_on(0, box).vertices) {
        const auto at =
            on_the_portrait(portrait, level::world_position(portrait.turned.transform, vertex.position), 1.0F);
        min_corner = glm::min(min_corner, glm::vec2(at));
        max_corner = glm::max(max_corner, glm::vec2(at));
    }
    return {(min_corner + max_corner) / 2.0F, std::max(max_corner.x - min_corner.x, max_corner.y - min_corner.y)};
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

TEST_CASE("the head of a body with the bone Bip01 Head takes half of the portrait, in the middle of what the player "
          "frame shows of it") {
    Headed headed;
    const float under_the_middle = 2.0F * (46.0F + 67.0F / 2.0F - 64.0F) / 128.0F;
    const auto portrait = scene::portrait_of(headed.subject, headed.bodies, 0.2F, 1.0F);
    const auto [middle, size] = seen(portrait, headed.head);
    // But for the perspective, which makes the near side of the head larger.
    CHECK(size == doctest::Approx(1.0F).epsilon(0.04));
    CHECK(middle.x == doctest::Approx(0.0F).epsilon(0.01));
    CHECK(middle.y == doctest::Approx(under_the_middle).epsilon(0.04));

    SUBCASE("from the side that the game sees the creature from, and under the game's light") {
        const auto shot = scene::portrait_shot({1000.0F, 50.0F, 2000.0F}, 0.0F);
        const auto of_the_head = level::world_position(portrait.turned.transform, {0.0F, -100.0F, 1850.0F});
        const auto to_the_game = glm::normalize(glm::vec3(shot.camera.x, shot.camera.y, shot.camera.z) -
                                                glm::vec3(of_the_head.x, of_the_head.y, of_the_head.z));
        const auto to_the_camera = glm::normalize(glm::vec3(portrait.camera.position) -
                                                  glm::vec3(of_the_head.x, of_the_head.y, of_the_head.z));
        CHECK(glm::dot(to_the_game, to_the_camera) == doctest::Approx(1.0F).epsilon(0.0001));
        CHECK(portrait.turned.heading == doctest::Approx(shot.heading));
        CHECK(portrait.light.position.y == doctest::Approx(shot.light.y));
    }
    SUBCASE("as large on a screen of any size") {
        const auto narrow = seen(scene::portrait_of(headed.subject, headed.bodies, 0.05F, 1.0F), headed.head);
        CHECK(narrow.second == doctest::Approx(1.0F).epsilon(0.04));
        CHECK(narrow.first.y == doctest::Approx(under_the_middle).epsilon(0.04));
    }
    SUBCASE("a larger head is seen from further away") {
        const Box large{{-100.0F, -200.0F, 1500.0F}, {100.0F, 0.0F, 2100.0F}};
        headed.body.meshes.front() = box_on(0, large);
        const auto further = scene::portrait_of(headed.subject, headed.bodies, 0.2F, 1.0F);
        CHECK(seen(further, large).second == doctest::Approx(1.0F).epsilon(0.04));
        CHECK(further.camera.position.z > portrait.camera.position.z + 2000.0);
    }
    SUBCASE("what a bone under that of the head moves is of the head, and the rest of the body is not") {
        headed.body.meshes.push_back(box_on(2, {{-400.0F, -300.0F, 0.0F}, {400.0F, 100.0F, 1600.0F}}));
        CHECK(scene::portrait_of(headed.subject, headed.bodies, 0.2F, 1.0F).camera.position ==
              portrait.camera.position);

        headed.body.meshes.push_back(box_on(1, {{-50.0F, -150.0F, 1400.0F}, {50.0F, -50.0F, 1700.0F}}));
        const Box with_the_jaw{{-50.0F, -150.0F, 1400.0F}, {50.0F, -50.0F, 2000.0F}};
        const auto framed = seen(scene::portrait_of(headed.subject, headed.bodies, 0.2F, 1.0F), with_the_jaw);
        CHECK(framed.second == doctest::Approx(1.0F).epsilon(0.04));
    }
    SUBCASE("a vertex with weights is of the bone that moves it most") {
        // Two vertices far to the sides, each bound to the head and to the spine.
        model::Mesh skinned;
        skinned.vertices = {{{-900.0F, -100.0F, 1850.0F}, {}, {}}, {{900.0F, -100.0F, 1850.0F}, {}, {}}};
        skinned.rigid = false;
        skinned.bones = {std::size_t{0}, std::size_t{2}};
        skinned.weights_per_vertex = 2;
        skinned.bone_indices = {0, 1, 0, 1};
        skinned.bone_weights = {55, 200, 55, 200};
        headed.body.meshes.push_back(skinned);
        CHECK(scene::portrait_of(headed.subject, headed.bodies, 0.2F, 1.0F).camera.position ==
              portrait.camera.position);

        headed.body.meshes.back().bone_weights = {200, 55, 200, 55};
        CHECK(scene::portrait_of(headed.subject, headed.bodies, 0.2F, 1.0F).camera.position.z >
              portrait.camera.position.z + 2000.0);
    }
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

    const auto direction = 2.0F * std::numbers::pi_v<float> * portrait.turned.heading / 1024.0F;
    const formats::Vec3 head{1000.0F + 100.0F * std::sin(direction), 1850.0F, 2000.0F + 100.0F * std::cos(direction)};
    const auto middle = on_the_portrait(portrait, head, 1.0F);
    CHECK(middle.x == doctest::Approx(0.0F).epsilon(0.001));
    CHECK(middle.y == doctest::Approx(0.0F).epsilon(0.001));
    // Vulkan's y points down, and what is to the creature's left is on the right of the portrait.
    CHECK(on_the_portrait(portrait, head + formats::Vec3{0.0F, 100.0F, 0.0F}, 1.0F).y < 0.0F);
    CHECK(on_the_portrait(portrait, head + formats::Vec3{-100.0F, 0.0F, 0.0F}, 1.0F).x > 0.0F);

    SUBCASE("a bone named ArrowHead comes before it, and a body without either is seen whole") {
        Standing with_arrow("ArrowHead");
        const auto aimed = scene::portrait_of(with_arrow.subject, with_arrow.bodies, 0.2F, 1.0F);
        CHECK(aimed.camera.view_projection == portrait.camera.view_projection);

        Standing bare("Spine");
        const auto whole = scene::portrait_of(bare.subject, bare.bodies, 0.2F, 1.0F);
        const auto centre = on_the_portrait(whole, {1000.0F, 50.0F + 900.0F, 2000.0F}, 1.0F);
        CHECK(centre.x == doctest::Approx(0.0F).epsilon(0.001));
        // In the middle of the 67 rows from 46 on, but for the camera, which looks a little down.
        CHECK(centre.y == doctest::Approx((46.0F + 33.5F) / 64.0F - 1.0F).epsilon(0.01));
        const auto side = on_the_portrait(whole, {2000.0F, 50.0F + 900.0F, 2000.0F}, 1.0F);
        CHECK(std::abs(side.x) == doctest::Approx(1.0F).epsilon(0.03));
    }
    SUBCASE("a large body without a head is seen whole too") {
        standing.subject.radius = 2000.0F;
        const auto whole = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F);
        const auto side = on_the_portrait(whole, {3000.0F, 50.0F + 900.0F, 2000.0F}, 1.0F);
        CHECK(std::abs(side.x) == doctest::Approx(1.0F).epsilon(0.03));
    }
    SUBCASE("in the units of a scene") {
        const auto small = scene::portrait_of(standing.subject, standing.bodies, 0.2F, 1.0F / 16.0F);
        CHECK(small.camera.position.z == doctest::Approx(5360.0 / 16.0));
        CHECK(small.light.position.y == doctest::Approx(2434.0F / 16.0F));
        CHECK(small.light.range == doctest::Approx(32000.0F / 16.0F));
        const auto same = on_the_portrait(small, head, 1.0F / 16.0F);
        CHECK(same.x == doctest::Approx(0.0F).epsilon(0.001));
        CHECK(same.y == doctest::Approx(0.0F).epsilon(0.001));
    }
}

TEST_CASE("the page of the gear sees the player from in front and to its left, over the whole screen of 800 by 600") {
    Standing standing("HelmBase");
    const scene::FigureArea screen{0.0F, 0.0F, 800.0F, 600.0F};
    const auto figure =
        scene::figure_of(standing.subject, standing.bodies, scene::collectors_figure, screen, 1.0F);
    CHECK(figure.camera.position.x == doctest::Approx(1000.0 - 1728.0));
    CHECK(figure.camera.position.y == doctest::Approx(50.0 + 928.0));
    CHECK(figure.camera.position.z == doctest::Approx(2000.0 + 3712.0));
    CHECK(figure.light.position.x == doctest::Approx(1000.0F).epsilon(0.0001));
    CHECK(figure.light.position.y == doctest::Approx(50.0F + 2976.0F));
    CHECK(figure.light.position.z == doctest::Approx(2000.0F + 3712.0F));
    // It faces the camera and 24 units past it.
    const float to_the_camera = std::atan(1728.0F / 3712.0F) * 1024.0F / (2.0F * std::numbers::pi_v<float>);
    CHECK(figure.turned.heading == doctest::Approx(1024.0F + 24.0F - to_the_camera));

    // The camera looks along z, not at the player: with a focal length of 500 the feet are left of the middle.
    const auto feet = on_the_portrait(figure, {1000.0F, 50.0F, 2000.0F}, 1.0F);
    CHECK((feet.x + 1.0F) * 400.0F == doctest::Approx(400.0F - 500.0F * 1728.0F / 3712.0F));
    CHECK((feet.y + 1.0F) * 300.0F == doctest::Approx(300.0F + 500.0F * 928.0F / 3712.0F));

    SUBCASE("and an area has its part of that") {
        const scene::FigureArea area{100.0F, 150.0F, 120.0F, 280.0F};
        const auto take = scene::figure_in(scene::collectors_figure, area);
        const auto part = take(standing.subject, standing.bodies, 1.0F / 16.0F);
        const auto there = on_the_portrait(part, {1000.0F, 50.0F, 2000.0F}, 1.0F / 16.0F);
        CHECK(100.0F + (there.x + 1.0F) * 60.0F == doctest::Approx((feet.x + 1.0F) * 400.0F));
        CHECK(150.0F + (there.y + 1.0F) * 140.0F == doctest::Approx((feet.y + 1.0F) * 300.0F));
    }
    SUBCASE("whatever way the player faces") {
        standing.subject.creature.heading = 300.0F;
        const auto turned =
            scene::figure_of(standing.subject, standing.bodies, scene::collectors_figure, screen, 1.0F);
        const auto same = on_the_portrait(turned, {1000.0F, 50.0F, 2000.0F}, 1.0F);
        CHECK(same.x == doctest::Approx(feet.x));
        CHECK(same.y == doctest::Approx(feet.y));
        CHECK(turned.turned.heading == doctest::Approx(300.0F + 24.0F - to_the_camera));
    }
}

TEST_CASE("Steam's equipment window sees the player from further off, turned to the camera, and its feet are in the "
          "middle of the window") {
    Standing standing("HelmBase");
    const auto figure = scene::figure_of(standing.subject, standing.bodies, scene::steam_figure,
                                         {0.0F, 0.0F, 1280.0F, 1024.0F}, 1.0F);
    CHECK(figure.camera.position.x == doctest::Approx(1000.0 - 2336.0));
    CHECK(figure.camera.position.y == doctest::Approx(50.0 + 864.0));
    CHECK(figure.camera.position.z == doctest::Approx(2000.0 + 6144.0));
    CHECK(figure.light.position.x == doctest::Approx(1000.0F).epsilon(0.0001));
    CHECK(figure.light.position.y == doctest::Approx(50.0F + 2912.0F));
    CHECK(figure.light.position.z == doctest::Approx(2000.0F + 6144.0F));
    const float to_the_camera = std::atan(2336.0F / 6144.0F) * 1024.0F / (2.0F * std::numbers::pi_v<float>);
    CHECK(figure.turned.heading == doctest::Approx(1024.0F - to_the_camera));

    // The window is 500 wide at 16, and its art has a shadow on the ground at 497 from its top, which is at 152.
    const auto feet = on_the_portrait(figure, {1000.0F, 50.0F, 2000.0F}, 1.0F);
    CHECK((feet.x + 1.0F) * 640.0F == doctest::Approx(16.0F + 250.0F).epsilon(0.005));
    CHECK((feet.y + 1.0F) * 512.0F == doctest::Approx(152.0F + 497.0F).epsilon(0.005));
}

TEST_CASE("a new character stands with its feet on the place of its version's screen, and a wider screen of the "
          "Collector's Edition moves nothing") {
    Standing standing("Bip01 Head");
    const auto feet_of = [&](const scene::HeroShot& hero) {
        standing.subject.creature.position = hero.feet;
        const auto portrait = scene::hero_of(standing.subject, standing.bodies, hero, 1.0F);
        CHECK(portrait.turned.heading == hero.heading);
        CHECK(portrait.light.position == glm::vec3(-1024.0F, 1552.0F, 1440.0F));
        const auto seen = on_the_portrait(portrait, hero.feet, 1.0F);
        return (glm::vec2(seen) + 1.0F) / 2.0F * hero.screen;
    };
    const auto steam = feet_of(scene::steam_hero(1280.0F, 1024.0F));
    CHECK(steam.x == doctest::Approx(871.0F).epsilon(0.001));
    CHECK(steam.y == doctest::Approx(779.0F).epsilon(0.001));
    // Further off, and so as large against the height of the screen as before.
    CHECK(scene::steam_hero(1920.0F, 1080.0F).feet.z == doctest::Approx(3579.5F));
    for (const float width : {800.0F, 1066.0F}) {
        const auto collectors = feet_of(scene::collectors_hero(30, width, 600.0F));
        CHECK(collectors.x == doctest::Approx(303.0F).epsilon(0.002));
        CHECK(collectors.y == doctest::Approx(333.0F).epsilon(0.002));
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

    SUBCASE("the player character takes less of the light and more of its ambient light") {
        standing.subject.is_player = true;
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
