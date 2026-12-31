#include "drawing.h"
#include "render_scenes.h"

#include "engine/level/fog.h"
#include "engine/model/world_transform.h"
#include "engine/render/device.h"
#include "engine/render/scenery_renderer.h"
#include "engine/terrain/day.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdlib>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

// A quad that lies flat on the ground and faces up, `along_x` by `along_z` world units at a
// scale of 1, centred on the position of a prop of it.
model::Drawable sheet(float along_x, float along_z, const Rgb& colour = paint) {
    model::Mesh mesh;
    const formats::Vec3 upwards{0, 0, 1};
    const float x = along_x / 2.0F;
    const float z = along_z / 2.0F;
    // The file's y is the world's z negated.
    mesh.vertices = {{{-x, z, 0}, upwards, {0, 1}}, {{-x, -z, 0}, upwards, {0, 0}}, {{x, -z, 0}, upwards, {1, 0}},
                     {{x, z, 0}, upwards, {1, 1}}};
    mesh.indices = {0, 1, 2, 0, 2, 3};
    mesh.batches.push_back({0, 6, 0});
    const auto of_255 = [](int part) { return static_cast<std::uint8_t>(part); };
    return one_mesh(
        {texture("paint", 0, image(1, 1, {of_255(colour[0]), of_255(colour[1]), of_255(colour[2]), 255}))}, mesh);
}

// A square quad whose animation translates it along world x: by its own width in the first
// second, and back in the next.
model::Drawable sliding_quad(const Rgb& colour) {
    auto drawable = sheet(1.0F, 1.0F, colour);
    drawable.meshes[0].bones = {0};
    drawable.models.push_back({"model", {{"bone", std::nullopt, {}, model::identity}}});
    model::Animation slide;
    slide.duration = 2.0F;
    slide.tracks = {formats::Gr2Scene::TransformTrack{
        "bone", formats::Gr2Scene::Curve{1, {0.0F, 1.0F, 2.0F}, {0, 0, 0, 1, 0, 0, 0, 0, 0}}, {}, {}}};
    drawable.animation = slide;
    return drawable;
}

terrain::SceneryProp prop_at(std::size_t model, const formats::Vec3& position, float scale = 1.0F,
                             const formats::Vec3& angles = {}) {
    terrain::SceneryProp prop;
    prop.model = model;
    prop.position = position;
    prop.transform = model::world_transform(position, angles, scale);
    prop.centre = position;
    prop.radius = scale;
    prop.shade = 255;
    return prop;
}

} // namespace

TEST_CASE("a scenery prop is drawn at its position, as precisely far from the world origin as near it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(7, sheet(1.0F, 1.0F));
    scene.renderer.set_model(3, sheet(2.0F, 1.0F));
    CHECK(scene.renderer.has_model(7));
    CHECK_FALSE(scene.renderer.has_model(0));
    scene.renderer.set_block(40, {prop_at(7, from_far(300.0F, 50.0F, -200.0F), 400.0F)});
    CHECK(scene.renderer.has_block(40));
    CHECK(scene.renderer.prop_count() == 1);
    scene.look_straight_at(far_east, far_north, 1000.0F);

    auto drawn = scene.draw();
    CHECK(scene.renderer.visible_props() == 1);
    for (const auto& [x, y] : {std::pair{0.3F, -0.2F}, std::pair{0.15F, -0.05F}, std::pair{0.45F, -0.35F}}) {
        check_colour(drawn, x, y, paint);
    }
    for (const auto& [x, y] :
         {std::pair{0.05F, -0.2F}, std::pair{0.55F, -0.2F}, std::pair{0.3F, 0.05F}, std::pair{0.3F, -0.45F}}) {
        check_colour(drawn, x, y, background);
    }

    SUBCASE("a prop is rotated and scaled about its position") {
        // Twice as long as wide; a 90-degree rotation about the up axis lays its length along z.
        scene.renderer.set_block(40, {prop_at(3, from_far(-500.0F, 0.0F, 400.0F), 200.0F),
                                      prop_at(3, from_far(500.0F, 0.0F, 400.0F), 200.0F, {0, 256, 0})});
        drawn = scene.draw();
        CHECK(scene.renderer.visible_props() == 2);
        check_colour(drawn, -0.65F, 0.4F, paint);
        check_colour(drawn, -0.35F, 0.4F, paint);
        check_colour(drawn, -0.5F, 0.55F, background);
        check_colour(drawn, 0.5F, 0.55F, paint);
        check_colour(drawn, 0.5F, 0.25F, paint);
        check_colour(drawn, 0.65F, 0.4F, background);
    }
    SUBCASE("the camera position is not rounded to float precision so far out") {
        scene.renderer.set_block(40, {prop_at(7, from_far(1.5F, 0.0F, 0.0F))});
        // A pixel is a sixteenth of a world unit, and the quad starts 0.7 units right of the camera.
        scene.look_straight_at(far_east + 0.3, far_north, 2.0F);
        drawn = scene.draw();
        check_colour(drawn, 0.33F, 0.0F, background);
        check_colour(drawn, 0.36F, 0.0F, paint);
        check_colour(drawn, 0.83F, 0.0F, paint);
        check_colour(drawn, 0.86F, 0.0F, background);
    }
    SUBCASE("a block's props are dropped with the block") {
        scene.renderer.set_block(41, {prop_at(7, from_far(-600.0F, 0.0F, 600.0F), 200.0F)});
        CHECK(scene.renderer.prop_count() == 2);
        drawn = scene.draw();
        check_colour(drawn, 0.3F, -0.2F, paint);
        check_colour(drawn, -0.6F, 0.6F, paint);

        scene.renderer.drop_block(40);
        CHECK_FALSE(scene.renderer.has_block(40));
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.visible_props() == 1);
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.6F, 0.6F, paint);

        scene.renderer.set_block(41, {});
        CHECK(scene.renderer.has_block(41));
        check_colour(scene.draw(), -0.6F, 0.6F, background);
        CHECK(scene.renderer.visible_props() == 0);
    }
}

TEST_CASE("a scenery prop is culled by its bounding sphere, wherever in it the prop's position is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // Its position is outside the frame and its mesh reaches into it.
    auto reaching_in = prop_at(1, from_far(1400.0F, 0.0F, 0.0F), 1000.0F);
    reaching_in.radius = 750.0F;
    scene.renderer.set_block(0, {reaching_in});
    check_colour(scene.draw(), 0.95F, 0.0F, paint);
    CHECK(scene.renderer.visible_props() == 1);

    // A block's props are culled one by one.
    scene.renderer.set_block(0, {prop_at(1, from_far(5000.0F, 0.0F, 0.0F), 500.0F),
                                 prop_at(1, from_far(-400.0F, 0.0F, 300.0F), 500.0F)});
    scene.renderer.set_block(1, {prop_at(1, from_far(0.0F, 0.0F, 9000.0F), 500.0F)});
    const auto drawn = scene.draw();
    CHECK(scene.renderer.prop_count() == 3);
    CHECK(scene.renderer.visible_props() == 1);
    check_colour(drawn, -0.4F, 0.3F, paint);
}

TEST_CASE("a scenery tree has its leaves, which extend beyond its bounding sphere and sway in the wind") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.look_straight_at(far_east, far_north, 1000.0F);

    SUBCASE("a leaf is inside the frame while the tree and its bounding sphere are outside it") {
        // A leaf half as wide as the tree is large, three times its size to the west of it.
        scene.renderer.set_model(1, leafy({{-3.0F, 0.0F, 0.0F}}, 0.5F, four_quarters()));
        scene.renderer.set_block(0, {prop_at(1, from_far(2500.0F, 0.0F, 0.0F), 800.0F)});
        // Seen from straight above, its top is to the north.
        check_quarters(scene.draw(), {0.1F, 0.0F}, 0.4F, upright_quarters);
        CHECK(scene.renderer.visible_props() == 1);
    }
    SUBCASE("the time advanced drives the wind") {
        scene.renderer.set_model(1, leafy({{0.0F, 0.0F, 0.0F}}, 1.5F, four_quarters()));
        scene.renderer.set_block(0, {prop_at(1, from_far(0.0F, 0.0F, 0.0F), 800.0F)});
        // Just inside two opposite corners of the leaf while it is still. Rolled by 5 degrees or
        // more, it has left the one that its offset takes it away from.
        const auto in_both_corners = [&]() {
            const auto drawn = scene.draw();
            return colour_at(drawn, 0.56F, 0.56F) != background && colour_at(drawn, -0.56F, -0.56F) != background;
        };
        CHECK(in_both_corners());
        scene.renderer.advance(0.0F);
        CHECK(in_both_corners());
        // A time at which the wind rolls the leaf by at least 20/1024 of a turn.
        float seconds = 5.0F;
        const auto rolled_by = [](float at) {
            const auto sway = model::leaf_sway_at(at);
            return std::abs(sway.roll * std::sin(sway.phase * 2.0F * std::numbers::pi_v<float> / 1024.0F));
        };
        while (rolled_by(seconds) < 20.0F && seconds < 60.0F) {
            seconds += 0.125F;
        }
        REQUIRE(rolled_by(seconds) >= 20.0F);
        scene.renderer.advance(seconds);
        CHECK(!in_both_corners());
    }
}

TEST_CASE("a scenery prop is lit by the day, with a light positioned by its bounding sphere and dimmed by its shade") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 100.0F);
    scene.renderer.lit = true;
    scene.renderer.day.ground = {255.0F, 255.0F, 255.0F};
    scene.renderer.factors = {1.0F, 0.0F, 0.0F};
    // With a bounding sphere of radius 1024 the light is 4096 units off along each axis: 0.57735 of
    // it falls on an upward-facing surface, from 7094.5 units away of its range of 32768.
    const auto with_shade = [](std::uint8_t shade) {
        auto prop = prop_at(1, from_far(0.0F, 30.0F, 0.0F), 64.0F);
        prop.radius = 1024.0F;
        prop.shade = shade;
        return std::vector{prop};
    };
    scene.renderer.set_block(0, with_shade(255));

    // 0.78349 x 0.57735 from the light, and 0.18775 ambient.
    check_colour(scene.draw(), 0.0F, 0.0F, {128, 64, 32});

    SUBCASE("the factors weight the diffuse light, which is clamped to full intensity, and the ambient light") {
        scene.renderer.factors = {1.33F, 0.5F, 0.5F};
        // 0.57735 and 0.165 + 0.18775.
        check_colour(scene.draw(), 0.0F, 0.0F, {186, 93, 47});
    }
    SUBCASE("the shade of the ground dims it") {
        scene.renderer.set_block(0, with_shade(128));
        // 0.50196 x 0.45235, and 0.12549 ambient.
        check_colour(scene.draw(), 0.0F, 0.0F, {70, 35, 18});
    }
    SUBCASE("the day's colour tints it") {
        scene.renderer.day.ground = {128.0F, 255.0F, 255.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {83, 64, 32});
    }
    SUBCASE("the light is positioned from the centre of the bounding sphere, not from the prop's position") {
        auto prop = with_shade(255);
        // The light is then straight above the quad, 4096 units away.
        prop[0].centre = {prop[0].position.x + 4096.0F, prop[0].position.y, prop[0].position.z + 4096.0F};
        scene.renderer.set_block(0, prop);
        // 0.875 of it, and 0.18775 ambient.
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 100, 50});
        scene.renderer.factors = {0.5F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {125, 63, 31});
    }
    SUBCASE("in the Steam release the hour mixes in the blue of the sky") {
        scene.renderer.rules = terrain::steam_rules;
        scene.renderer.hour = 0.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {135, 68, 41});
        scene.renderer.hour = 12.0F;
        // Half the day's white and half of the mean of white and the sky's blue.
        check_colour(scene.draw(), 0.0F, 0.0F, {143, 72, 39});
    }
    SUBCASE("without the day's lighting a prop is lit by the renderer's own light") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
    }
}

TEST_CASE("a prop with its own light factors is lit by them, and the others by the renderer's") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 400.0F);
    scene.renderer.lit = true;
    scene.renderer.day.ground = {255.0F, 255.0F, 255.0F};
    scene.renderer.factors = {1.0F, 0.0F, 0.0F};
    const auto standing_at = [](float x, float z, std::optional<data::LightFactors> factors) {
        auto prop = prop_at(1, from_far(x, 30.0F, z), 128.0F);
        prop.radius = 1024.0F;
        prop.factors = factors;
        return prop;
    };
    const data::LightFactors bright{1.33F, 0.5F, 0.5F};
    const data::LightFactors dim{0.5F, 0.0F, 0.0F};
    scene.renderer.set_block(0, {standing_at(-200.0F, 200.0F, dim), standing_at(0.0F, 200.0F, std::nullopt)});
    scene.renderer.set_placed(0, {standing_at(-200.0F, -200.0F, bright), standing_at(0.0F, -200.0F, std::nullopt),
                                  standing_at(200.0F, -200.0F, dim)});
    scene.renderer.set_placed(1, {standing_at(200.0F, 200.0F, bright)});

    // Each is lit as the scenery's props are: 0.78349 x 0.57735 of the light at full intensity, and
    // 0.18775 ambient.
    const Rgb usual{128, 64, 32};
    const Rgb brightly{186, 93, 47};
    // Half of 0.45235, and 0.18775 ambient.
    const Rgb dimly{83, 41, 21};
    auto drawn = scene.draw();
    CHECK(scene.renderer.visible_props() == 6);
    check_colour(drawn, -0.5F, 0.5F, dimly);
    check_colour(drawn, 0.0F, 0.5F, usual);
    check_colour(drawn, 0.5F, 0.5F, brightly);
    check_colour(drawn, -0.5F, -0.5F, brightly);
    check_colour(drawn, 0.0F, -0.5F, usual);
    check_colour(drawn, 0.5F, -0.5F, dimly);

    SUBCASE("whichever of the others are drawn with it") {
        scene.renderer.props_shown = false;
        drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.5F, background);
        check_colour(drawn, 0.5F, 0.5F, brightly);
        check_colour(drawn, -0.5F, -0.5F, brightly);
        check_colour(drawn, 0.0F, -0.5F, usual);
        check_colour(drawn, 0.5F, -0.5F, dimly);
    }
    SUBCASE("the renderer's factors do not weight its light") {
        scene.renderer.factors = bright;
        drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.5F, dimly);
        check_colour(drawn, 0.0F, 0.5F, brightly);
        check_colour(drawn, 0.5F, -0.5F, dimly);
    }
    SUBCASE("its shade dims it, and the day's colour tints it") {
        auto shaded = standing_at(-200.0F, -200.0F, data::LightFactors{1.0F, 0.0F, 0.0F});
        shaded.shade = 128;
        scene.renderer.set_placed(0, {shaded});
        check_colour(scene.draw(), -0.5F, -0.5F, {70, 35, 18});
        scene.renderer.set_placed(0, {standing_at(-200.0F, -200.0F, data::LightFactors{1.0F, 0.0F, 0.0F})});
        scene.renderer.day.ground = {128.0F, 255.0F, 255.0F};
        check_colour(scene.draw(), -0.5F, -0.5F, {83, 64, 32});
    }
    SUBCASE("its light is positioned from the centre of its bounding sphere, not from its position") {
        auto aside = standing_at(-200.0F, -200.0F, dim);
        // The light is then straight above the quad, 4096 units away: 0.875 of half of it, and
        // 0.18775 ambient.
        aside.centre = {aside.position.x + 4096.0F, aside.position.y, aside.position.z + 4096.0F};
        scene.renderer.set_placed(0, {aside});
        check_colour(scene.draw(), -0.5F, -0.5F, {125, 63, 31});
    }
    SUBCASE("without the day's lighting it is lit by the renderer's own light") {
        scene.renderer.lit = false;
        drawn = scene.draw();
        check_colour(drawn, -0.5F, -0.5F, paint);
        check_colour(drawn, 0.5F, 0.5F, paint);
    }
}

TEST_CASE("a scenery prop is lit besides the sun by the lights that props carry and by those of the frame") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 400.0F);
    scene.renderer.lit = true;
    scene.renderer.day.ground = {255.0F, 255.0F, 255.0F};
    scene.renderer.factors = {1.0F, 0.0F, 0.0F};
    const auto standing_at = [](float x, float z) {
        auto prop = prop_at(1, from_far(x, 30.0F, z), 128.0F);
        prop.radius = 1024.0F;
        return prop;
    };
    const auto near = standing_at(-200.0F, 200.0F);
    const auto apart = standing_at(200.0F, 200.0F);
    // Two thirds of a light reach the prop that it is 100 units over, and nothing of it the other.
    const auto over = [](const terrain::SceneryProp& prop, const level::Colour& colour, bool special = false) {
        return terrain::ObjectLight{{prop.centre.x, prop.centre.y + 100.0F, prop.centre.z}, 300.0F, colour, special};
    };
    const std::vector<terrain::ObjectLight> a_lamp{over(near, {0.3F, 0.6F, 0.9F})};
    // 0.45235 of the sun's light and 0.18775 ambient, as in the sun alone.
    const Rgb in_the_sun{128, 64, 32};
    // And 0.2, 0.4 and 0.6 of the lamp's.
    const Rgb by_the_lamp{168, 100, 50};
    scene.renderer.set_block(0, {near, apart}, a_lamp);
    auto drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.5F, by_the_lamp);
    check_colour(drawn, 0.5F, 0.5F, in_the_sun);

    SUBCASE("a light that a prop of another block carries lights it as well, while those props are shown") {
        scene.renderer.set_block(0, {near, apart});
        check_colour(scene.draw(), -0.5F, 0.5F, in_the_sun);
        scene.renderer.set_block(9, {}, a_lamp);
        check_colour(scene.draw(), -0.5F, 0.5F, by_the_lamp);
        scene.renderer.set_block(9, {});
        scene.renderer.set_placed(9, {}, a_lamp);
        check_colour(scene.draw(), -0.5F, 0.5F, by_the_lamp);
        scene.renderer.placed_shown = false;
        check_colour(scene.draw(), -0.5F, 0.5F, in_the_sun);
        scene.renderer.placed_shown = true;
        scene.renderer.set_block(0, {});
        scene.renderer.set_placed(0, {near, apart});
        scene.renderer.set_placed(9, {});
        scene.renderer.set_block(9, {}, a_lamp);
        check_colour(scene.draw(), -0.5F, 0.5F, by_the_lamp);
        scene.renderer.props_shown = false;
        check_colour(scene.draw(), -0.5F, 0.5F, in_the_sun);
    }
    SUBCASE("a light of the frame lights it too") {
        scene.renderer.set_block(0, {near, apart});
        scene.renderer.object_lights = a_lamp;
        drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.5F, by_the_lamp);
        check_colour(drawn, 0.5F, 0.5F, in_the_sun);
    }
    SUBCASE("it takes every light in reach") {
        const std::vector<terrain::ObjectLight> lamps{over(near, {0.0F, 0.0F, 0.2F}), over(near, {0.5F, 0.0F, 0.0F}),
                                                      over(near, {0.0F, 0.4F, 0.0F})};
        scene.renderer.set_block(0, {near, apart}, lamps);
        // A third of red, four fifteenths of green and two of blue more.
        check_colour(scene.draw(), -0.5F, 0.5F, {195, 91, 39});
    }
    SUBCASE("the monsters and the items are lit as the props are") {
        scene.renderer.set_body(4, sheet(1.0F, 1.0F));
        scene.renderer.set_item_model(5, sheet(1.0F, 1.0F));
        auto monster = standing_at(-200.0F, -200.0F);
        monster.model = 4;
        auto item = standing_at(200.0F, -200.0F);
        item.model = 5;
        scene.renderer.set_monsters(0, {monster});
        scene.renderer.set_items(0, {item});
        scene.renderer.object_lights = {over(monster, {0.3F, 0.6F, 0.9F}), over(item, {0.3F, 0.6F, 0.9F})};
        drawn = scene.draw();
        check_colour(drawn, -0.5F, -0.5F, by_the_lamp);
        check_colour(drawn, 0.5F, -0.5F, by_the_lamp);
        check_colour(drawn, 0.5F, 0.5F, in_the_sun);
    }
    SUBCASE("a prop with its own light factors takes the lights by them") {
        auto dim = near;
        dim.factors = data::LightFactors{0.5F, 0.0F, 0.0F};
        scene.renderer.set_block(0, {dim, apart}, a_lamp);
        // Half of 0.45235 and of the lamp's light, and 0.18775 ambient.
        const Rgb dimly{103, 61, 36};
        check_colour(scene.draw(), -0.5F, 0.5F, dimly);
        auto dim_too = apart;
        dim_too.factors = dim.factors;
        scene.renderer.set_block(0, {dim, dim_too}, std::vector{a_lamp.front(), over(apart, {0.3F, 0.6F, 0.9F})});
        drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.5F, dimly);
        check_colour(drawn, 0.5F, 0.5F, dimly);
    }
    SUBCASE("without the day's lighting the lights light nothing") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), -0.5F, 0.5F, paint);
    }
}

TEST_CASE("a special light of the frame is a scenery prop's main light, and the sun is summed with the rest") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 400.0F);
    scene.renderer.lit = true;
    scene.renderer.day.ground = {255.0F, 255.0F, 255.0F};
    scene.renderer.factors = {1.0F, 0.5F, 1.0F};
    const auto standing_at = [](float x, float z) {
        auto prop = prop_at(1, from_far(x, 30.0F, z), 128.0F);
        prop.radius = 1024.0F;
        prop.shade = 64;
        return prop;
    };
    const auto near = standing_at(-200.0F, 200.0F);
    const auto apart = standing_at(200.0F, 200.0F);
    auto dull = standing_at(-200.0F, -200.0F);
    dull.without_highlight = true;
    const auto over = [](const terrain::SceneryProp& prop, bool special) {
        return terrain::ObjectLight{{prop.centre.x, prop.centre.y + 100.0F, prop.centre.z}, 300.0F, {0.3F, 0.6F, 0.9F},
                                    special};
    };
    scene.renderer.set_block(0, {near, apart, dull});
    // A quarter of the sun reaches them: 0.11353 of its light, 0.08282 of ambient light and 0.09412 more.
    const Rgb in_the_sun{58, 29, 15};
    auto drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.5F, in_the_sun);
    check_colour(drawn, -0.5F, -0.5F, in_the_sun);

    scene.renderer.object_lights = {over(near, true), over(dull, true)};
    drawn = scene.draw();
    // 0.2, 0.4 and 0.6 of the light reach the prop: 0.231 of that is ambient light and half of it
    // the specular highlight, of which the pixel that is read, a little to the side of the light,
    // has 0.966.
    check_colour(drawn, -0.5F, 0.5F, {132, 128, 124});
    check_colour(drawn, 0.5F, 0.5F, in_the_sun);
    // A prop of a kind without a highlight has none.
    check_colour(drawn, -0.5F, -0.5F, {107, 78, 50});

    SUBCASE("a light that is not special is summed with the ambient light, and adds none to it") {
        scene.renderer.object_lights = {over(near, false)};
        check_colour(scene.draw(), -0.5F, 0.5F, {98, 69, 45});
    }
    SUBCASE("the member that the player controls takes 0.7 of the special light, and 0.33 of it as ambient light") {
        auto leading = dull;
        leading.leads = true;
        scene.renderer.set_block(0, {near, apart, leading});
        check_colour(scene.draw(), -0.5F, -0.5F, {99, 70, 45});
    }
    SUBCASE("with a special light a prop has the others too") {
        auto red_light = over(near, false);
        red_light.colour = {0.3F, 0.0F, 0.0F};
        auto green_light = red_light;
        green_light.colour = {0.0F, 0.15F, 0.0F};
        scene.renderer.set_block(0, {near, apart, dull}, std::vector{green_light, red_light});
        // 0.2 of red more, and 0.1 of green.
        check_colour(scene.draw(), -0.5F, 0.5F, {172, 138, 124});
    }
    SUBCASE("a prop with its own light factors takes it by them") {
        auto own = near;
        own.shade = 255;
        own.factors = data::LightFactors{0.5F, 1.0F, 1.0F};
        scene.renderer.set_block(0, {own});
        // Half of the light, a third of ambient light with 0.231 of the light, the sun's 0.22617
        // and 0.18775, and 0.966 of the light itself as the highlight.
        check_colour(scene.draw(), -0.5F, 0.5F, {227, 198, 198});
    }
}

TEST_CASE("a light source on the ground raises the shade that a scenery prop has of the sun") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 400.0F);
    scene.renderer.lit = true;
    scene.renderer.day.ground = {255.0F, 255.0F, 255.0F};
    scene.renderer.factors = {1.0F, 0.0F, 0.0F};
    auto prop = prop_at(1, from_far(-200.0F, 430.0F, 200.0F), 128.0F);
    prop.radius = 1024.0F;
    prop.shade = 128;
    // The ground is 400 under its centre.
    prop.ground = 30.0F;
    scene.renderer.set_block(0, {prop});
    // A shade of 255 gives 0.45235 of the sun's light and 0.18775 ambient, and none a sixteenth.
    const auto in_shade = [](int shade) {
        const float of_the_sun = static_cast<float>(shade) / 255.0F;
        const float light = of_the_sun * 0.45235F + 0.0627451F + 0.125F * of_the_sun;
        return Rgb{static_cast<int>(std::lround(200.0F * light)), static_cast<int>(std::lround(100.0F * light)),
                   static_cast<int>(std::lround(50.0F * light))};
    };
    CHECK(in_shade(128) == Rgb{71, 35, 18});
    check_colour(scene.draw(), -0.5F, 0.5F, in_shade(128));

    // 300 over the corner of the cell of the prop's centre, as high as the ground under it.
    const formats::Vec3 corner{std::floor(prop.centre.x / 1024.0F) * 1024.0F, prop.ground,
                               std::floor(prop.centre.z / 1024.0F) * 1024.0F};
    scene.renderer.ground_lights = {{{corner.x, corner.y + 300.0F, corner.z}, 4096.0F, {255.0F, 255.0F, 255.0F}}};
    const auto raised = terrain::lit_under(terrain::collectors_rules, scene.renderer.ground_lights, prop.centre.x,
                                           prop.centre.z, prop.ground, prop.shade);
    CHECK(raised.shade == 205);
    check_colour(scene.draw(), -0.5F, 0.5F, in_shade(205));

    SUBCASE("by the height of the ground under it, not by its own") {
        scene.renderer.ground_lights[0].position.y = prop.centre.y;
        const auto less = terrain::lit_under(terrain::collectors_rules, scene.renderer.ground_lights, prop.centre.x,
                                             prop.centre.z, prop.ground, prop.shade);
        CHECK(less.shade < 205);
        CHECK(less.shade > 128);
        check_colour(scene.draw(), -0.5F, 0.5F, in_shade(less.shade));
    }
    SUBCASE("a prop with its own light factors has its shade raised as well") {
        prop.factors = data::LightFactors{1.0F, 0.0F, 0.0F};
        scene.renderer.set_block(0, {prop});
        check_colour(scene.draw(), -0.5F, 0.5F, in_shade(205));
        scene.renderer.ground_lights.clear();
        check_colour(scene.draw(), -0.5F, 0.5F, in_shade(128));
    }
    SUBCASE("a light whose radius ends short of the points round the prop leaves its shade") {
        scene.renderer.ground_lights[0].position.x += 9000.0F;
        check_colour(scene.draw(), -0.5F, 0.5F, in_shade(128));
    }
    SUBCASE("in the Steam release, where a light leaves the shade of the ground, the prop is as without it") {
        scene.renderer.rules = terrain::steam_rules;
        const auto lit = colour_at(scene.draw(), -0.5F, 0.5F);
        scene.renderer.ground_lights.clear();
        CHECK(colour_at(scene.draw(), -0.5F, 0.5F) == lit);
    }
}

TEST_CASE("the props placed on a block are drawn with its scenery, and each of the two can be hidden") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(7, sheet(1.0F, 1.0F));
    scene.renderer.set_block(40, {prop_at(7, from_far(300.0F, 50.0F, -200.0F), 400.0F)});
    scene.renderer.set_placed(40, {prop_at(7, from_far(-500.0F, 0.0F, 400.0F), 200.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);
    CHECK(scene.renderer.prop_count() == 2);

    auto drawn = scene.draw();
    CHECK(scene.renderer.visible_props() == 2);
    check_colour(drawn, 0.3F, -0.2F, paint);
    check_colour(drawn, -0.5F, 0.4F, paint);

    SUBCASE("the placed ones") {
        scene.renderer.placed_shown = false;
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.visible_props() == 1);
        check_colour(drawn, 0.3F, -0.2F, paint);
        check_colour(drawn, -0.5F, 0.4F, background);
    }
    SUBCASE("the scenery's") {
        scene.renderer.props_shown = false;
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.visible_props() == 1);
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.5F, 0.4F, paint);
        scene.renderer.placed_shown = false;
        CHECK(scene.renderer.prop_count() == 0);
        check_colour(scene.draw(), -0.5F, 0.4F, background);
        CHECK(scene.renderer.visible_props() == 0);
    }
    SUBCASE("each of the two is set without the other") {
        scene.renderer.set_placed(40, {prop_at(7, from_far(-500.0F, 0.0F, -600.0F), 200.0F),
                                       prop_at(7, from_far(700.0F, 0.0F, 700.0F), 200.0F)});
        CHECK(scene.renderer.prop_count() == 3);
        drawn = scene.draw();
        check_colour(drawn, 0.3F, -0.2F, paint);
        check_colour(drawn, -0.5F, 0.4F, background);
        check_colour(drawn, -0.5F, -0.6F, paint);
        check_colour(drawn, 0.7F, 0.7F, paint);

        scene.renderer.set_block(40, {});
        CHECK(scene.renderer.prop_count() == 2);
        drawn = scene.draw();
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.5F, -0.6F, paint);
    }
    SUBCASE("they are dropped with the block, and a block may have them alone") {
        scene.renderer.set_placed(41, {prop_at(7, from_far(700.0F, 0.0F, 700.0F), 200.0F)});
        CHECK(scene.renderer.has_block(41));
        CHECK(scene.renderer.prop_count() == 3);
        scene.renderer.drop_block(40);
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.visible_props() == 1);
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.5F, 0.4F, background);
        check_colour(drawn, 0.7F, 0.7F, paint);
    }
    SUBCASE("one of a model the renderer was not given is rejected, and the block stays as it was") {
        CHECK_THROWS_AS(scene.renderer.set_placed(40, {prop_at(7, from_far(700.0F, 0.0F, 700.0F), 200.0F),
                                                       prop_at(2, from_far(0.0F, 0.0F, 0.0F), 400.0F)}),
                        render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_placed(5, {prop_at(9, from_far(0.0F, 0.0F, 0.0F))}), render::RenderError);
        CHECK_FALSE(scene.renderer.has_block(5));
        CHECK(scene.renderer.prop_count() == 2);
        drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.4F, paint);
        check_colour(drawn, 0.7F, 0.7F, background);
    }
    SUBCASE("placed props far from the scenery's are culled separately when outside the view frustum") {
        scene.renderer.set_placed(40, {prop_at(7, from_far(50000.0F, 0.0F, 0.0F), 200.0F)});
        drawn = scene.draw();
        CHECK(scene.renderer.visible_props() == 1);
        check_colour(drawn, 0.3F, -0.2F, paint);
        scene.look_straight_at(far_east + 50000.0, far_north, 1000.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        CHECK(scene.renderer.visible_props() == 1);
    }
}

TEST_CASE("the monsters and the items placed on a block are drawn with it, and each of the two can be hidden") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    // The same number in three tables: models, body types and item models.
    scene.renderer.set_model(7, sheet(1.0F, 1.0F));
    scene.renderer.set_body(7, sheet(1.0F, 1.0F, red));
    scene.renderer.set_item_model(7, sheet(1.0F, 1.0F, green));
    scene.renderer.set_block(40, {prop_at(7, from_far(300.0F, 50.0F, -200.0F), 400.0F)});
    scene.renderer.set_monsters(40, {prop_at(7, from_far(-500.0F, 0.0F, 400.0F), 200.0F)});
    scene.renderer.set_items(40, {prop_at(7, from_far(-500.0F, 20.0F, -600.0F), 200.0F),
                                  prop_at(7, from_far(700.0F, 20.0F, 700.0F), 200.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);
    CHECK(scene.renderer.prop_count() == 1);
    CHECK(scene.renderer.monster_count() == 1);
    CHECK(scene.renderer.item_count() == 2);

    const auto check = [&](const Rgb& prop, const Rgb& monster, const Rgb& item) {
        const auto drawn = scene.draw();
        check_colour(drawn, 0.3F, -0.2F, prop);
        check_colour(drawn, -0.5F, 0.4F, monster);
        check_colour(drawn, -0.5F, -0.6F, item);
        check_colour(drawn, 0.7F, 0.7F, item);
    };
    check(paint, red, green);
    CHECK(scene.renderer.visible_props() == 1);
    CHECK(scene.renderer.visible_monsters() == 1);
    CHECK(scene.renderer.visible_items() == 2);

    SUBCASE("the monsters") {
        scene.renderer.monsters_shown = false;
        CHECK(scene.renderer.monster_count() == 0);
        CHECK(scene.renderer.item_count() == 2);
        check(paint, background, green);
        CHECK(scene.renderer.visible_props() == 1);
        CHECK(scene.renderer.visible_monsters() == 0);
        CHECK(scene.renderer.visible_items() == 2);
    }
    SUBCASE("the items") {
        scene.renderer.items_shown = false;
        CHECK(scene.renderer.monster_count() == 1);
        CHECK(scene.renderer.item_count() == 0);
        check(paint, red, background);
        CHECK(scene.renderer.visible_props() == 1);
        CHECK(scene.renderer.visible_monsters() == 1);
        CHECK(scene.renderer.visible_items() == 0);
    }
    SUBCASE("and they stay when the props are hidden") {
        scene.renderer.props_shown = false;
        scene.renderer.placed_shown = false;
        check(background, red, green);
        CHECK(scene.renderer.visible_props() == 0);
        CHECK(scene.renderer.visible_monsters() == 1);
        CHECK(scene.renderer.visible_items() == 2);
    }
    SUBCASE("those culled are not counted among the visible") {
        scene.look_straight_at(far_east - 500.0, far_north - 600.0, 150.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
        CHECK(scene.renderer.visible_props() == 0);
        CHECK(scene.renderer.visible_monsters() == 0);
        CHECK(scene.renderer.visible_items() == 1);
        scene.look_straight_at(far_east - 500.0, far_north + 400.0, 150.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, red);
        CHECK(scene.renderer.visible_props() == 0);
        CHECK(scene.renderer.visible_monsters() == 1);
        CHECK(scene.renderer.visible_items() == 0);

        scene.renderer.set_monsters(40, {prop_at(7, from_far(-500.0F, 0.0F, 400.0F), 200.0F),
                                         prop_at(7, from_far(700.0F, 0.0F, -700.0F), 200.0F)});
        scene.draw();
        CHECK(scene.renderer.visible_monsters() == 1);
    }
    SUBCASE("set again, they replace those the block had") {
        scene.renderer.set_monsters(40, {});
        scene.renderer.set_items(40, {prop_at(7, from_far(0.0F, 0.0F, 0.0F), 200.0F)});
        CHECK(scene.renderer.monster_count() == 0);
        CHECK(scene.renderer.item_count() == 1);
        CHECK(scene.renderer.prop_count() == 1);
        check(paint, background, background);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
    }
    SUBCASE("they are dropped with the block, and a block may have them alone") {
        scene.renderer.set_monsters(41, {prop_at(7, from_far(0.0F, 0.0F, 0.0F), 200.0F)});
        CHECK(scene.renderer.has_block(41));
        scene.renderer.set_items(42, {prop_at(7, from_far(0.0F, 0.0F, -300.0F), 200.0F)});
        CHECK(scene.renderer.has_block(42));
        CHECK(scene.renderer.monster_count() == 2);
        CHECK(scene.renderer.item_count() == 3);

        scene.renderer.drop_block(40);
        CHECK(scene.renderer.prop_count() == 0);
        CHECK(scene.renderer.monster_count() == 1);
        CHECK(scene.renderer.item_count() == 1);
        check(background, background, background);
        const auto drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.0F, -0.3F, green);
        CHECK(scene.renderer.visible_monsters() == 1);
        CHECK(scene.renderer.visible_items() == 1);
    }
}

TEST_CASE("a scenery monster is posed by its body type's animation, and all monsters of one body type share the pose") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_body(3, sliding_quad(red));
    scene.renderer.set_body(4, sheet(1.0F, 1.0F, green));
    scene.renderer.set_monsters(40, {prop_at(3, from_far(-600.0F, 0.0F, 500.0F), 300.0F),
                                     prop_at(3, from_far(-600.0F, 0.0F, -500.0F), 300.0F),
                                     prop_at(4, from_far(-600.0F, 0.0F, 0.0F), 300.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // The sliding quads are this far to the right of their positions.
    const auto check_slid_by = [&](float slid) {
        CAPTURE(slid);
        const auto drawn = scene.draw();
        for (const float y : {0.5F, -0.5F}) {
            check_colour(drawn, -0.6F + slid, y, red);
            check_colour(drawn, -0.6F + slid - 0.3F, y, background);
            check_colour(drawn, -0.6F + slid + 0.3F, y, background);
        }
        check_colour(drawn, -0.6F, 0.0F, green);
        check_colour(drawn, -0.3F, 0.0F, background);
    };
    check_slid_by(0.0F);
    scene.renderer.advance(1.0F);
    check_slid_by(0.3F);
    scene.renderer.advance(0.5F);
    check_slid_by(0.15F);
    scene.renderer.advance(0.5F);
    check_slid_by(0.0F);

    SUBCASE("by the time that has passed, whether it was visible or not") {
        scene.look_straight_at(far_east + 50000.0, far_north, 1000.0F);
        scene.renderer.advance(1.0F);
        scene.draw();
        CHECK(scene.renderer.visible_monsters() == 0);
        scene.look_straight_at(far_east, far_north, 1000.0F);
        check_slid_by(0.3F);
        CHECK(scene.renderer.visible_monsters() == 3);
    }
    SUBCASE("and is drawn again when the animation brings it back into view") {
        scene.renderer.set_monsters(40, {prop_at(3, from_far(-600.0F, 0.0F, 0.0F), 300.0F)});
        // The view starts 50 world units to the right of the monster's bounding sphere.
        scene.look_straight_at(far_east + 750.0, far_north, 1000.0F);
        for (const bool in_view : {false, true, false, true}) {
            check_colour(scene.draw(), -0.95F, 0.0F, in_view ? red : background);
            CHECK(scene.renderer.visible_monsters() == (in_view ? 1 : 0));
            CHECK(scene.renderer.visible_props() == 0);
            scene.renderer.advance(1.0F);
        }
    }
    SUBCASE("and time does not go back") {
        scene.renderer.advance(1.0F);
        scene.renderer.advance(-0.5F);
        check_slid_by(0.3F);
    }
}

TEST_CASE("a scenery prop is posed by the animation its model starts in, and all props of one model share the pose") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(3, sliding_quad(red));
    scene.renderer.set_model(4, sheet(1.0F, 1.0F, green));
    scene.renderer.set_block(40, {prop_at(3, from_far(-600.0F, 0.0F, 500.0F), 300.0F),
                                  prop_at(4, from_far(-600.0F, 0.0F, 0.0F), 300.0F)});
    scene.renderer.set_placed(40, {prop_at(3, from_far(-600.0F, 0.0F, -500.0F), 300.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // The sliding quads are this far to the right of their positions.
    const auto check_slid_by = [&](float slid) {
        CAPTURE(slid);
        const auto drawn = scene.draw();
        for (const float y : {0.5F, -0.5F}) {
            check_colour(drawn, -0.6F + slid, y, red);
            check_colour(drawn, -0.6F + slid - 0.3F, y, background);
            check_colour(drawn, -0.6F + slid + 0.3F, y, background);
        }
        check_colour(drawn, -0.6F, 0.0F, green);
        check_colour(drawn, -0.3F, 0.0F, background);
    };
    check_slid_by(0.0F);
    scene.renderer.advance(1.0F);
    check_slid_by(0.3F);
    scene.renderer.advance(0.5F);
    check_slid_by(0.15F);
    scene.renderer.advance(0.5F);
    check_slid_by(0.0F);

    SUBCASE("and is drawn where the animation takes it when its own place is out of view") {
        scene.renderer.drop_block(40);
        scene.renderer.set_placed(41, {prop_at(3, from_far(-600.0F, 0.0F, 0.0F), 300.0F)});
        // The view starts 50 world units to the right of the prop's bounding sphere.
        scene.look_straight_at(far_east + 750.0, far_north, 1000.0F);
        check_colour(scene.draw(), -0.95F, 0.0F, background);
        CHECK(scene.renderer.visible_props() == 0);
        scene.renderer.advance(1.0F);
        check_colour(scene.draw(), -0.95F, 0.0F, red);
        CHECK(scene.renderer.visible_props() == 1);
    }
}

namespace {

// A sliding quad with a hand bone, one and a half quad widths along model-space x from its centre.
model::Drawable body_with_a_hand(const Rgb& colour) {
    auto body = sliding_quad(colour);
    formats::Gr2Transform beside;
    beside.flags = 1;
    beside.position = {1.5F, 0.0F, 0.0F};
    body.models[0].bones.push_back({"hand", 0, beside, model::identity});
    return body;
}

// A sliding quad that lies one and a half quad widths up the frame from its position.
model::Drawable hat(const Rgb& colour) {
    auto drawable = sliding_quad(colour);
    for (auto& vertex : drawable.meshes[0].vertices) {
        vertex.position.y -= 1.5F;
    }
    return drawable;
}

} // namespace

TEST_CASE("what a scenery monster holds is drawn at its bone, and what it wears is posed with its skeleton") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(7, sheet(1.0F, 1.0F));
    scene.renderer.set_body(7, body_with_a_hand(red));
    scene.renderer.set_item_model(7, sheet(1.0F, 1.0F, green));
    scene.renderer.set_worn_model(8, 7, hat(white));
    CHECK(scene.renderer.has_worn_model(8, 7));
    CHECK_FALSE(scene.renderer.has_worn_model(7, 7));
    CHECK_FALSE(scene.renderer.has_worn_model(8, 8));
    CHECK_FALSE(scene.renderer.has_item_model(8));

    const std::vector<terrain::SceneryProp> monsters{prop_at(7, from_far(-500.0F, 0.0F, 400.0F), 200.0F)};
    // A sword scaled to half of what the body's transform would give it, and a hat.
    const std::vector<terrain::WornPiece> pieces{{0, 7, std::size_t{1}, 0.5F}, {0, 8, std::nullopt, 1.0F}};
    scene.renderer.set_block(40, {prop_at(7, from_far(300.0F, 50.0F, -200.0F), 400.0F)});
    scene.renderer.set_monsters(40, monsters, pieces);
    scene.renderer.set_items(40, {prop_at(7, from_far(700.0F, 20.0F, 700.0F), 200.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);
    CHECK(scene.renderer.monster_count() == 1);
    CHECK(scene.renderer.item_count() == 1);

    // At the monster's position, offset to the right by `slid`; the hand is on the side `hand`.
    const auto check = [&](float monster_x, float slid, float hand, bool dressed) {
        CAPTURE(monster_x);
        CAPTURE(slid);
        const auto drawn = scene.draw();
        const float x = monster_x + slid;
        check_colour(drawn, x, 0.4F, red);
        check_colour(drawn, x + hand * 0.3F, 0.4F, dressed ? green : background);
        check_colour(drawn, x + hand * 0.38F, 0.4F, background);
        check_colour(drawn, x + hand * 0.22F, 0.4F, background);
        check_colour(drawn, x - hand * 0.3F, 0.4F, background);
        check_colour(drawn, x, 0.7F, dressed ? white : background);
        check_colour(drawn, 0.3F, -0.2F, paint);
        check_colour(drawn, 0.7F, 0.7F, green);
    };
    const auto check_counts = [&](std::size_t monsters_seen, std::size_t pieces_seen) {
        CHECK(scene.renderer.visible_props() == 1);
        CHECK(scene.renderer.visible_monsters() == monsters_seen);
        CHECK(scene.renderer.visible_pieces() == pieces_seen);
        CHECK(scene.renderer.visible_items() == 1);
    };
    check(-0.5F, 0.0F, 1.0F, true);
    check_counts(1, 2);

    SUBCASE("and follows the monster as its animation moves it") {
        scene.renderer.advance(1.0F);
        check(-0.5F, 0.2F, 1.0F, true);
        scene.renderer.advance(0.5F);
        check(-0.5F, 0.1F, 1.0F, true);
        check_counts(1, 2);
    }
    SUBCASE("on the other side of a monster that is mirrored") {
        auto turned_round = monsters;
        turned_round[0].transform = model::mirrored(turned_round[0].transform);
        scene.renderer.set_monsters(40, turned_round, pieces);
        check(-0.5F, 0.0F, -1.0F, true);
        check_counts(1, 2);
        scene.renderer.advance(0.5F);
        check(-0.5F, -0.1F, -1.0F, true);
    }
    SUBCASE("and follows a monster in a pose of its own, which the others of its body type are not in") {
        const auto& body = scene.renderer.body(7);
        const auto& wig = scene.renderer.worn_model(8, 7);
        const auto pose = body.pose(&*body.animation, 1.0F);
        const auto pose_of_the_hat = wig.pose(&*wig.animation, 1.0F);
        auto two = monsters;
        two.push_back(prop_at(7, from_far(-500.0F, 0.0F, -500.0F), 200.0F));
        scene.renderer.set_monsters(40, two, pieces, {}, {{&pose, nullptr}, {nullptr, &pose_of_the_hat}});
        check(-0.5F, 0.2F, 1.0F, true);
        check_colour(scene.draw(), -0.5F, -0.5F, red);
        check_counts(2, 2);
        // The hat alone.
        scene.renderer.set_monsters(40, monsters, pieces, {}, {{}, {nullptr, &pose_of_the_hat}});
        const auto drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.4F, red);
        check_colour(drawn, -0.3F, 0.7F, white);
        check_colour(drawn, -0.5F, 0.7F, background);
    }
    SUBCASE("each monster of a block has its own") {
        auto two = monsters;
        two.push_back(prop_at(7, from_far(-500.0F, 0.0F, -500.0F), 200.0F));
        scene.renderer.set_monsters(40, two, std::vector<terrain::WornPiece>{{1, 7, std::size_t{1}, 0.5F}});
        const auto drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.4F, red);
        check_colour(drawn, -0.2F, 0.4F, background);
        check_colour(drawn, -0.5F, 0.7F, background);
        check_colour(drawn, -0.5F, -0.5F, red);
        check_colour(drawn, -0.2F, -0.5F, green);
        check_counts(2, 1);
    }
    SUBCASE("it can be hidden, and is hidden with the monsters") {
        scene.renderer.gear_shown = false;
        check(-0.5F, 0.0F, 1.0F, false);
        check_counts(1, 0);
        scene.renderer.gear_shown = true;
        scene.renderer.monsters_shown = false;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.4F, background);
        check_colour(drawn, -0.2F, 0.4F, background);
        check_colour(drawn, -0.5F, 0.7F, background);
        check_counts(0, 0);
    }
    SUBCASE("that of a monster outside the view frustum is not drawn, nor counted") {
        scene.look_straight_at(far_east + 300.0, far_north - 200.0, 150.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        CHECK(scene.renderer.visible_props() == 1);
        CHECK(scene.renderer.visible_monsters() == 0);
        CHECK(scene.renderer.visible_pieces() == 0);
        // The hand alone in the frame: what it holds is visible on its own.
        scene.look_straight_at(far_east - 200.0, far_north + 400.0, 60.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
        CHECK(scene.renderer.visible_monsters() == 0);
        CHECK(scene.renderer.visible_pieces() == 1);
        scene.renderer.advance(1.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        scene.look_straight_at(far_east, far_north + 400.0, 60.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
    }
    SUBCASE("set again without it, the monsters are bare, and it is dropped with the block") {
        scene.renderer.set_monsters(40, monsters);
        check(-0.5F, 0.0F, 1.0F, false);
        check_counts(1, 0);
        scene.renderer.set_monsters(40, monsters, pieces);
        check(-0.5F, 0.0F, 1.0F, true);
        scene.renderer.drop_block(40);
        const auto drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.4F, background);
        check_colour(drawn, -0.2F, 0.4F, background);
        check_colour(drawn, -0.5F, 0.7F, background);
        CHECK(scene.renderer.visible_pieces() == 0);
    }
    SUBCASE("a renderer rejects what does not fit the block and keeps what the block had") {
        using Pieces = std::vector<terrain::WornPiece>;
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, Pieces{{1, 7, std::size_t{1}, 0.5F}}),
                             "block 40 has a monster that wears something and is not of the block",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, Pieces{{0, 8, std::size_t{1}, 0.5F}}),
                             "block 40 has a monster that wears item model 8, which the scenery was not given",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, Pieces{{0, 7, std::size_t{2}, 0.5F}}),
                             "block 40 has a monster that wears something at a bone that body type 7 does not have",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(
            scene.renderer.set_monsters(40, monsters, Pieces{{0, 7, std::nullopt, 1.0F}}),
            "block 40 has a monster that wears item model 7 as body type 7 wears it, which the scenery was not given",
            render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_monsters(41, monsters, Pieces{{0, 9, std::size_t{0}, 1.0F}}),
                        render::RenderError);
        CHECK_FALSE(scene.renderer.has_block(41));
        CHECK_THROWS_WITH_AS(scene.renderer.set_worn_model(8, 7, hat(white)),
                             "the scenery has item model 8 as body type 7 wears it already", render::RenderError);
        check(-0.5F, 0.0F, 1.0F, true);
        check_counts(1, 2);
    }
}

TEST_CASE("a scenery monster and a scenery item are culled beyond the same distance as a prop") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_body(1, sheet(1.0F, 1.0F, red));
    scene.renderer.set_item_model(1, sheet(1.0F, 1.0F, green));
    // The fade end is 2048 units short of the view distance.
    scene.renderer.view_distance = 10000.0F;
    scene.renderer.set_monsters(0, {prop_at(1, from_far(-3000.0F, 100.0F, 0.0F), 2000.0F)});
    scene.renderer.set_items(0, {prop_at(1, from_far(3000.0F, 100.0F, 0.0F), 2000.0F)});

    // 7616 units from each.
    scene.look_down_from(far_east, 100.0 + 7000.0, far_north);
    auto drawn = scene.draw();
    check_colour(drawn, -3.0F / 7.0F, 0.0F, red);
    check_colour(drawn, 3.0F / 7.0F, 0.0F, green);
    CHECK(scene.renderer.visible_monsters() == 1);
    CHECK(scene.renderer.visible_items() == 1);

    // 8078 units.
    scene.look_down_from(far_east, 100.0 + 7500.0, far_north);
    drawn = scene.draw();
    check_colour(drawn, -0.4F, 0.0F, background);
    check_colour(drawn, 0.4F, 0.0F, background);
    CHECK(scene.renderer.visible_monsters() == 0);
    CHECK(scene.renderer.visible_items() == 0);

    scene.renderer.view_distance = 10200.0F;
    drawn = scene.draw();
    check_colour(drawn, -0.4F, 0.0F, red);
    check_colour(drawn, 0.4F, 0.0F, green);

    // A view distance that ends before the fade does shows neither.
    for (const auto& [east, colour] : {std::pair{-3000.0, red}, std::pair{3000.0, green}}) {
        scene.look_down_from(far_east + east, 100.0 + 500.0, far_north);
        scene.renderer.view_distance = 2600.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, colour);
        scene.renderer.view_distance = 1000.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        CHECK(scene.renderer.visible_monsters() == 0);
        CHECK(scene.renderer.visible_items() == 0);
    }
}

TEST_CASE("a scenery renderer rejects a monster of a body type and an item of a model it was not given") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(5, sheet(1.0F, 1.0F));
    scene.renderer.set_body(1, sheet(1.0F, 1.0F, red));
    scene.renderer.set_item_model(2, sheet(1.0F, 1.0F, green));
    CHECK(scene.renderer.has_body(1));
    CHECK(scene.renderer.has_item_model(2));
    for (const std::size_t other : {2U, 5U}) {
        CHECK_FALSE(scene.renderer.has_body(other));
    }
    for (const std::size_t other : {1U, 5U}) {
        CHECK_FALSE(scene.renderer.has_item_model(other));
    }
    CHECK_FALSE(scene.renderer.has_model(1));
    CHECK_FALSE(scene.renderer.has_model(2));

    CHECK_THROWS_WITH_AS(scene.renderer.set_body(1, sheet(2.0F, 2.0F)), "the scenery has body type 1 already",
                         render::RenderError);
    CHECK_THROWS_WITH_AS(scene.renderer.set_item_model(2, sheet(2.0F, 2.0F)), "the scenery has item model 2 already",
                         render::RenderError);

    scene.renderer.set_monsters(0, {prop_at(1, from_far(0.0F, 0.0F, 0.0F), 400.0F)});
    scene.renderer.set_items(0, {prop_at(2, from_far(500.0F, 0.0F, 500.0F), 400.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // A number that is a model's or an item model's is not thereby a body type's.
    CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(0, {prop_at(1, from_far(-500.0F, 0.0F, -500.0F), 400.0F),
                                                         prop_at(5, from_far(0.0F, 0.0F, 0.0F), 400.0F)}),
                         "block 0 has something of body type 5, which the scenery was not given", render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_monsters(0, {prop_at(2, from_far(0.0F, 0.0F, 0.0F))}), render::RenderError);
    CHECK_THROWS_WITH_AS(scene.renderer.set_items(0, {prop_at(2, from_far(-500.0F, 0.0F, -500.0F), 400.0F),
                                                      prop_at(1, from_far(0.0F, 0.0F, 0.0F), 400.0F)}),
                         "block 0 has something of item model 1, which the scenery was not given", render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_items(0, {prop_at(5, from_far(0.0F, 0.0F, 0.0F))}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_monsters(6, {prop_at(9, from_far(0.0F, 0.0F, 0.0F))}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_items(7, {prop_at(9, from_far(0.0F, 0.0F, 0.0F))}), render::RenderError);
    CHECK_FALSE(scene.renderer.has_block(6));
    CHECK_FALSE(scene.renderer.has_block(7));
    CHECK(scene.renderer.monster_count() == 1);
    CHECK(scene.renderer.item_count() == 1);

    const auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.5F, green);
    check_colour(drawn, -0.5F, -0.5F, background);
}

TEST_CASE("a scenery monster with texture swaps is drawn as the body that was set with those swaps") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    using Swaps = std::vector<data::TextureSwap>;
    const Swaps hair{{"head", "textures/", "headhair"}};
    const Swaps scar{{"face", "textures/", "facescar"}, {"head", "textures/", "headhair"}};
    SceneryScene scene(*graphics);
    scene.renderer.set_body(7, sheet(1.0F, 1.0F, red));
    scene.renderer.set_dressed_body(7, hair, sheet(1.0F, 1.0F, green));
    scene.renderer.set_dressed_body(7, scar, sheet(1.0F, 1.0F));
    CHECK(scene.renderer.has_dressed_body(7, hair));
    CHECK(scene.renderer.has_dressed_body(7, scar));
    CHECK_FALSE(scene.renderer.has_dressed_body(7, {}));
    CHECK_FALSE(scene.renderer.has_dressed_body(7, Swaps{{"head", "textures/", "headbald"}}));
    CHECK_FALSE(scene.renderer.has_dressed_body(8, hair));
    CHECK_THROWS_WITH_AS(scene.renderer.set_dressed_body(7, hair, sheet(2.0F, 2.0F)),
                         "the scenery has body type 7 with those textures already", render::RenderError);

    const std::vector<terrain::SceneryProp> monsters{prop_at(7, from_far(-500.0F, 0.0F, 400.0F), 200.0F),
                                                     prop_at(7, from_far(300.0F, 0.0F, -200.0F), 200.0F),
                                                     prop_at(7, from_far(600.0F, 0.0F, 600.0F), 200.0F)};
    const std::vector<terrain::DressedMonster> dressed{{1, hair}, {2, scar}};
    scene.renderer.set_monsters(40, monsters, {}, dressed);
    scene.look_straight_at(far_east, far_north, 1000.0F);
    const auto check = [&](const Rgb& first, const Rgb& second, const Rgb& third) {
        const auto drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.4F, first);
        check_colour(drawn, 0.3F, -0.2F, second);
        check_colour(drawn, 0.6F, 0.6F, third);
    };
    check(red, green, paint);
    CHECK(scene.renderer.monster_count() == 3);
    CHECK(scene.renderer.visible_monsters() == 3);

    SUBCASE("and as its plain body when it is set without them") {
        scene.renderer.set_monsters(40, monsters);
        check(red, red, red);
    }
    SUBCASE("texture swaps that the scenery was not given are rejected, and the block keeps its monsters") {
        const std::vector<terrain::DressedMonster> bald{{0, Swaps{{"head", "textures/", "headbald"}}}};
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, {}, bald),
                             "block 40 has a monster that wears textures on body type 7 that the scenery was not given",
                             render::RenderError);
        const std::vector<terrain::DressedMonster> of_another{{3, hair}};
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, {}, of_another),
                             "block 40 has a monster that wears other textures and is not of the block",
                             render::RenderError);
        check(red, green, paint);
    }
    SUBCASE("as its body is while what the monsters wear is hidden") {
        scene.renderer.gear_shown = false;
        check(red, red, red);
        scene.renderer.gear_shown = true;
        check(red, green, paint);
    }
    SUBCASE("hidden with the monsters") {
        scene.renderer.monsters_shown = false;
        check(background, background, background);
        scene.renderer.gear_shown = false;
        check(background, background, background);
    }
}

TEST_CASE("a scenery prop is culled beyond the distance where the game has faded it out") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    // The fade end is 2048 units short of the view distance.
    scene.renderer.view_distance = 10000.0F;
    auto prop = prop_at(1, from_far(0.0F, 100.0F, 0.0F), 4000.0F);
    // The distance to the prop's position counts, not to the centre of its bounding sphere.
    prop.centre = from_far(0.0F, 100.0F, 3000.0F);
    prop.radius = 6000.0F;
    scene.renderer.set_block(0, {prop});

    scene.look_down_from(far_east, 100.0 + 7900.0, far_north);
    check_colour(scene.draw(), 0.0F, 0.0F, paint);
    CHECK(scene.renderer.visible_props() == 1);

    scene.look_down_from(far_east, 100.0 + 8000.0, far_north);
    check_colour(scene.draw(), 0.0F, 0.0F, background);
    CHECK(scene.renderer.visible_props() == 0);

    scene.renderer.view_distance = 10100.0F;
    check_colour(scene.draw(), 0.0F, 0.0F, paint);

    // A view distance that ends before the fade does shows no props.
    scene.look_down_from(far_east, 100.0 + 500.0, far_north);
    scene.renderer.view_distance = 2600.0F;
    check_colour(scene.draw(), 0.0F, 0.0F, paint);
    scene.renderer.view_distance = 1000.0F;
    check_colour(scene.draw(), 0.0F, 0.0F, background);
    CHECK(scene.renderer.visible_props() == 0);
}

TEST_CASE("fog is applied to a scenery prop by its distance from the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.renderer.set_block(0, {prop_at(1, from_far(0.0F, 0.0F, 0.0F), 4000.0F)});
    scene.look_down_from(far_east, 1000.0, far_north);
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    // The ranges for the ground are not a prop's.
    scene.renderer.fog = level::Fog{haze, 0.0F, 1.0F, 500.0F, 1500.0F};
    const auto drawn = scene.draw();
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.5F, -0.75F}}) {
        const auto at = pixel_centre(x, y);
        const float left = level::Fog::factor(500.0F, 1500.0F, 1000.0F * glm::length(glm::vec3(at, 1.0F)));
        check_colour(drawn, x, y, as_drawn(mixed(haze, {200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F}, left)));
    }
    check_colour(drawn, 0.0F, 0.0F, {100, 114, 25});
}

TEST_CASE("a scenery renderer rejects a prop of a model it was not given, and a model it already has") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.renderer.set_block(0, {prop_at(1, from_far(0.0F, 0.0F, 0.0F), 400.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);

    CHECK_THROWS_AS(scene.renderer.set_model(1, sheet(2.0F, 2.0F)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_block(0, {prop_at(1, from_far(500.0F, 0.0F, 500.0F), 400.0F),
                                                 prop_at(2, from_far(0.0F, 0.0F, 0.0F), 400.0F)}),
                    render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_block(5, {prop_at(9, from_far(0.0F, 0.0F, 0.0F))}), render::RenderError);
    CHECK_FALSE(scene.renderer.has_block(5));
    CHECK(scene.renderer.prop_count() == 1);

    const auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, paint);
    check_colour(drawn, 0.5F, 0.5F, background);
    check_colour(drawn, 0.3F, 0.0F, background);
}
