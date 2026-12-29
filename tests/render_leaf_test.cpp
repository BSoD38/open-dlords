#include "drawing.h"
#include "render_scenes.h"

#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/targets.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

constexpr Quarters rolled_to_the_left{green, black, red, white};
constexpr Quarters rolled_to_the_right{white, red, black, green};

} // namespace

// As `flat_view`, from `camera_position` towards the origin, with `up` towards the top of the frame.
render::View flat_view_from(glm::vec3 camera_position, glm::vec3 up = {0.0F, 1.0F, 0.0F}) {
    auto view = flat_view();
    view.camera_position = camera_position;
    view.camera = glm::lookAtLH(camera_position, glm::vec3(0.0F), up);
    return view;
}

TEST_CASE("a leaf is a camera-facing quad that shows its texture upright, at its bone's position") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto draw = [&](const std::vector<ModelRenderer::Instance>& instances,
                          const render::View& view = flat_view()) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, view, instances);
            },
            blue);
    };

    SUBCASE("of the size it is given, with the first row of its texture at the top") {
        const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        check_quarters(drawn, {0.0F, 0.0F}, 1.0F, upright_quarters);
        check_colour(drawn, -0.36F, 0.36F, red);
        check_colour(drawn, 0.36F, -0.36F, black);
    }
    SUBCASE("at its bone's bind position, and at the bone's position in a pose") {
        auto drawable = leafy({{-0.5F, 0.5F, 0.0F}, {0.5F, -0.5F, 1.0F}}, 0.5F, four_quarters());
        model::Animation rise;
        rise.duration = 2.0F;
        const formats::Gr2Scene::Curve up_and_down{
            1, {0.0F, 1.0F, 2.0F}, {0.5F, -0.5F, 1, 0.5F, 0.5F, 1, 0.5F, -0.5F, 1}};
        rise.tracks = {{}, formats::Gr2Scene::TransformTrack{"LeafBase1", up_and_down, {}, {}}};
        drawable.animation = rise;
        auto drawn = scene.draw(drawable);
        check_quarters(drawn, {-0.5F, 0.5F}, 0.5F, upright_quarters);
        check_quarters(drawn, {0.5F, -0.5F}, 0.5F, upright_quarters);

        scene.renderer.set_pose(drawable.pose(&rise, 1.0F));
        drawn = scene.draw(flat_view());
        check_quarters(drawn, {-0.5F, 0.5F}, 0.5F, upright_quarters);
        check_quarters(drawn, {0.5F, 0.5F}, 0.5F, upright_quarters);
        check_colour(drawn, 0.5F, -0.5F, background);
    }
    SUBCASE("whatever the rotation of its model's world transform, and scaled by that transform") {
        scene.renderer.load(leafy({{-1.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        const auto half_as_large = glm::scale(glm::mat4(1.0F), glm::vec3(0.5F));
        check_quarters(draw({{0, half_as_large}}), {-0.5F, 0.0F}, 0.5F, upright_quarters);
        const auto turned_round = glm::rotate(glm::mat4(1.0F), std::numbers::pi_v<float>, glm::vec3(0.0F, 1.0F, 0.0F));
        check_quarters(draw({{0, turned_round * half_as_large}}), {0.5F, 0.0F}, 0.5F, upright_quarters);
        const auto moved = glm::translate(glm::mat4(1.0F), {1.0F, 0.5F, 0.0F});
        check_quarters(draw({{0, moved * half_as_large}}), {0.5F, 0.5F}, 0.5F, upright_quarters);
    }
    SUBCASE("in the game's axes, where a file's z is up") {
        auto view = flat_view();
        view.world = ModelRenderer::axis_conversion();
        const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.5F}}, 0.5F, four_quarters()), view);
        check_quarters(drawn, {0.0F, 0.5F}, 0.5F, upright_quarters);
    }
    SUBCASE("from any camera direction that is not nearly straight above or below it") {
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        const glm::vec3 from_the_right{5.0F, 0.0F, 0.0F};
        const glm::vec3 from_behind{0.0F, 0.0F, 5.0F};
        const glm::vec3 from_above_to_the_left{-3.0F, 3.0F, 3.0F};
        for (const glm::vec3 camera_position : {from_the_right, from_behind, from_above_to_the_left}) {
            CAPTURE(camera_position.x);
            CAPTURE(camera_position.z);
            const auto drawn = scene.draw(flat_view_from(camera_position));
            check_quarters(drawn, {0.0F, 0.0F}, 1.0F, upright_quarters);
            // As wide and as high as from the front: it faces the camera fully, not only about the up axis.
            check_colour(drawn, -0.36F, 0.36F, red);
            check_colour(drawn, 0.36F, -0.36F, black);
        }
    }
    SUBCASE("from nearly straight above or below, its top is to the north, and its right is to the right of that") {
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        const glm::vec3 north{0.0F, 0.0F, 1.0F};
        // Seen with north at the top of the frame, along a direction this far east of straight down,
        // as a component of the unit vector to the leaf.
        const auto from_above = [&](float east) {
            return flat_view_from(5.0F * glm::vec3(-east, std::sqrt(1.0F - east * east), 0.0F), north);
        };
        check_quarters(scene.draw(from_above(0.0F)), {0.0F, 0.0F}, 1.0F, upright_quarters);
        // The game switches to the other orientation once the square of that component reaches 0.1.
        check_quarters(scene.draw(from_above(0.3F)), {0.0F, 0.0F}, 1.0F, upright_quarters);
        check_quarters(scene.draw(from_above(0.33F)), {0.0F, 0.0F}, 1.0F, rolled_to_the_right);
        // From below, the right of the texture is to the left.
        const Quarters upside_down{black, white, green, red};
        check_quarters(scene.draw(flat_view_from({0.0F, -5.0F, 0.0F}, north)), {0.0F, 0.0F}, 1.0F, upside_down);
    }
}

TEST_CASE("the wind rolls a leaf about its centre and offsets it along its width and height") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    auto view = flat_view();

    SUBCASE("to the left and up and to the right while the sway is one way, and back while it is the other") {
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        // A quarter of the way through the sway, at its peak: an offset of 0.05 of the size to the
        // right and of 0.033 up.
        view.leaves = {0.0F, 256.0F};
        check_quarters(scene.draw(view), {0.05F, 0.033F}, 1.0F, upright_quarters);
        // With a roll of 90 degrees.
        view.leaves = {256.0F, 256.0F};
        check_quarters(scene.draw(view), {0.05F, 0.033F}, 1.0F, rolled_to_the_left);
        view.leaves = {256.0F, 768.0F};
        check_quarters(scene.draw(view), {-0.05F, -0.033F}, 1.0F, rolled_to_the_right);
        // Where the sway changes sign, the leaf is as it is in no wind.
        view.leaves = {256.0F, 512.0F};
        check_quarters(scene.draw(view), {0.0F, 0.0F}, 1.0F, upright_quarters);
        view.leaves = {256.0F, 1024.0F};
        check_quarters(scene.draw(view), {0.0F, 0.0F}, 1.0F, upright_quarters);
    }
    SUBCASE("by 0.05 of its size along its width and 0.033 along its height") {
        // 1.6 wide and high, so that it is offset by 2.6 pixels and by 1.7.
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.6F, four_quarters()));
        const auto shows = [](const formats::Image& drawn, float x, float y) {
            return colour_at(drawn, x, y) != background;
        };
        view.leaves = {0.0F, 256.0F};
        auto drawn = scene.draw(view);
        CHECK(!shows(drawn, -0.75F, 0.0F));
        CHECK(shows(drawn, 0.86F, 0.0F));
        CHECK(shows(drawn, 0.0F, 0.83F));
        CHECK(!shows(drawn, 0.0F, -0.77F));
        view.leaves = {0.0F, 768.0F};
        drawn = scene.draw(view);
        CHECK(shows(drawn, -0.86F, 0.0F));
        CHECK(!shows(drawn, 0.75F, 0.0F));
        CHECK(!shows(drawn, 0.0F, 0.77F));
        CHECK(shows(drawn, 0.0F, -0.83F));
        view.leaves = {0.0F, 0.0F};
        drawn = scene.draw(view);
        for (const float side : {-1.0F, 1.0F}) {
            CHECK(shows(drawn, 0.75F * side, 0.0F));
            CHECK(!shows(drawn, 0.86F * side, 0.0F));
            CHECK(shows(drawn, 0.0F, 0.77F * side));
            CHECK(!shows(drawn, 0.0F, 0.83F * side));
        }
    }
    SUBCASE("a leaf's sway phase is the wind's phase plus the leaf's own phase lead") {
        auto drawable = leafy({{-0.5F, 0.0F, 0.0F}, {0.5F, 0.0F, 0.0F}}, 0.5F, four_quarters());
        drawable.leaves[1].phase_lead = 256.0F;
        scene.renderer.load(drawable);
        view.leaves = {256.0F, 0.0F};
        auto drawn = scene.draw(view);
        check_quarters(drawn, {-0.5F, 0.0F}, 0.5F, upright_quarters);
        check_quarters(drawn, {0.525F, 0.0165F}, 0.5F, rolled_to_the_left);
        view.leaves = {256.0F, 512.0F};
        drawn = scene.draw(view);
        check_quarters(drawn, {-0.5F, 0.0F}, 0.5F, upright_quarters);
        check_quarters(drawn, {0.475F, -0.0165F}, 0.5F, rolled_to_the_right);
    }
}

TEST_CASE("a leaf is alpha-tested: drawn opaque where the alpha of its texture is 40 of 255 or more") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Four stripes side by side, each two texels wide: red of alpha 0, 39, 40 and 128.
    const auto stripes = image(8, 1, {255, 0, 0, 0,  255, 0, 0, 0,  255, 0, 0, 39,  255, 0, 0, 39,
                                      255, 0, 0, 40, 255, 0, 0, 40, 255, 0, 0, 128, 255, 0, 0, 128});
    Scene scene(*graphics);
    const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, stripes));
    check_colour(drawn, -0.375F, 0.0F, background);
    check_colour(drawn, -0.125F, 0.0F, background);
    check_colour(drawn, 0.125F, 0.0F, red);
    check_colour(drawn, 0.375F, 0.0F, red);
}

TEST_CASE("a minified leaf is sampled from mip levels of its texture that preserve its alpha-test coverage") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Of every four blocks of two texels by two, three are red and one is green and transparent.
    formats::Image dotted{8, 8, true, {}};
    for (std::size_t y = 0; y < 8; ++y) {
        for (std::size_t x = 0; x < 8; ++x) {
            const bool clear = x / 2 % 2 == 1 && y / 2 % 2 == 1;
            for (const int part : clear ? std::array{0, 255, 0, 0} : std::array{255, 0, 0, 255}) {
                dotted.rgba.push_back(static_cast<std::byte>(part));
            }
        }
    }
    Scene scene(*graphics);
    // Two pixels wide and high: the mip level of two texels by two, which is red all over, and not
    // the mean of red and green that the texture averages to there.
    const float two_pixels = 4.0F / static_cast<float>(frame_size.width);
    const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.0F}}, two_pixels, dotted));
    for (const float x : {-0.015F, 0.015F}) {
        for (const float y : {-0.015F, 0.015F}) {
            check_colour(drawn, x, y, red);
        }
    }
    check_colour(drawn, -0.05F, 0.0F, background);
    check_colour(drawn, 0.05F, 0.0F, background);
    check_colour(drawn, 0.0F, 0.05F, background);
}

TEST_CASE("a leaf is lit as a surface whose normal points at the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 0.5F, image(1, 1, {200, 100, 50, 255})));
    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    const auto draw = [&](const std::vector<ModelRenderer::Instance>& instances) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, view, instances);
            },
            blue);
    };
    const glm::vec3 from_the_right{1.0F, 0.0F, 0.0F};

    SUBCASE("by the view's light, whichever side the leaf is seen from") {
        view.light_direction = straight_at_the_wall;
        check_colour(scene.draw(view), 0.0F, 0.0F, {150, 75, 38});
        view.light_direction = from_the_right;
        check_colour(scene.draw(view), 0.0F, 0.0F, {50, 25, 13});
        view.camera_position = {5.0F, 0.0F, 0.0F};
        view.camera = glm::lookAtLH(view.camera_position, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
        check_colour(scene.draw(view), 0.0F, 0.0F, {150, 75, 38});
    }
    SUBCASE("by its instance's own lighting") {
        // A directional light, at a cosine of incidence of 0.8 to the leaf.
        const std::array<render::Light, 1> lights{render::Light{{0.6F, 0.0F, -0.8F}, 0.0F, glm::vec3(1.0F)}};
        ModelRenderer::Instance copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{lights, glm::vec3(0.0F), glm::vec3(0.0F)};
        check_colour(draw({copy}), 0.0F, 0.0F, {160, 80, 40});
        copy.lighting = render::Lighting{{}, glm::vec3(0.5F), glm::vec3(0.0F)};
        check_colour(draw({copy}), 0.0F, 0.0F, {100, 50, 25});
    }
    SUBCASE("by the sun, from the bounding sphere and the shade of its instance") {
        // The light of a sphere of radius 1 is 2 in front of the leaf's centre with a range of 4. The
        // leaf is lit at its corners, 2.031 from the light and inclined to it accordingly: 0.4847 of it.
        const glm::vec3 toward_the_camera{0.0F, 0.0F, -1.0F};
        view.sun = render::Sun{toward_the_camera, toward_the_camera, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F,
                               0.0F};
        ModelRenderer::Instance copy{0, glm::mat4(1.0F)};
        copy.sunlit = {{0.0F, 0.0F, 0.0F}, 1.0F, 1.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {97, 48, 24});
        copy.sunlit->shade = 0.5F;
        check_colour(draw({copy}), 0.0F, 0.0F, {48, 24, 12});
        // A bounding sphere of radius 2, with the light 3 in front and a range of 8: 0.6181 at the corners.
        copy.sunlit = {{0.0F, 0.0F, 0.0F}, 2.0F, 1.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {124, 62, 31});
    }
    SUBCASE("with the specular highlight of its main light") {
        // A directional light behind the camera, which the leaf reflects back at it: 0.978 of the
        // highlight at the corners, which are a little off the camera's axis.
        const std::array<render::Light, 1> lights{render::Light{{0.0F, 0.0F, -1.0F}, 0.0F, glm::vec3(0.5F)}};
        ModelRenderer::Instance copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{lights, glm::vec3(0.0F), glm::vec3(0.25F)};
        check_colour(draw({copy}), 0.0F, 0.0F, {162, 112, 87});
    }
    SUBCASE("and is fogged by the distance of its corners from the camera") {
        ModelRenderer::Instance copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{{}, glm::vec3(1.0F), glm::vec3(0.0F)};
        // The corners are 5.0125 from the camera.
        view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 4.0F, 6.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {99, 114, 25});
        view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 1.0F, 4.5F};
        check_colour(draw({copy}), 0.0F, 0.0F, {0, 128, 0});
        view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 5.5F, 9.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {200, 100, 50});
    }
    SUBCASE("per vertex at its corners, interpolated between them") {
        // A light just in front of the centre of the leaf, whose range does not reach its corners.
        const std::array<render::Light, 1> lights{render::Light{{0.0F, 0.0F, -0.1F}, 0.3F, glm::vec3(1.0F)}};
        ModelRenderer::Instance copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{lights, glm::vec3(0.5F), glm::vec3(0.0F)};
        const auto drawn = draw({copy});
        check_colour(drawn, 0.0F, 0.0F, {100, 50, 25});
        check_colour(drawn, 0.2F, -0.2F, {100, 50, 25});
    }
}

TEST_CASE("the leaves of every instance of a model are drawn, each instance's with its lighting and its pose") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    // A trunk at the centre of the model, and a leaf above it.
    model::Mesh trunk;
    add_quad(trunk, -0.0625F, -0.25F, 0.0625F, 0.0F, 0.0F, 0);
    auto tree = leafy({{0.0F, 0.125F, 0.0F}}, 0.25F, image(1, 1, {200, 100, 50, 255}));
    tree.textures.insert(tree.textures.begin(), texture("bark", 0, image(1, 1, {100, 200, 100, 255})));
    tree.leaves[0].texture = 1;
    tree.meshes.push_back(trunk);
    const std::size_t tree_model = scene.renderer.add(tree);
    const auto bush = leafy({{0.0F, 0.0F, 0.0F}}, 0.25F, image(1, 1, {0, 100, 200, 255}));
    const std::size_t bush_model = scene.renderer.add(bush);

    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    view.light_direction = straight_at_the_wall;
    const glm::vec3 toward_the_camera{0.0F, 0.0F, -1.0F};
    view.sun = render::Sun{toward_the_camera, toward_the_camera, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F, 0.0F};
    const auto at = [&](std::size_t model, float x, float y) {
        return ModelRenderer::Instance{model, glm::translate(glm::mat4(1.0F), {x, y, 0.0F})};
    };
    const auto sunlit = [&](std::size_t model, float x, float y, float leaf_height, float shade) {
        auto copy = at(model, x, y);
        copy.sunlit = {{x + to_pixel_centre, y + leaf_height - to_pixel_centre, 0.0F}, 1.0F, shade};
        return copy;
    };
    auto dim = at(tree_model, 0.0F, 0.5F);
    dim.lighting = render::Lighting{{}, glm::vec3(0.5F), glm::vec3(0.0F)};
    auto raised = scene.renderer.drawable(tree_model).initial_pose();
    raised.skin_matrices.at(1) = moved_to(0.0F, 0.25F, 0.0F);
    auto posed = at(tree_model, 0.0F, -0.5F);
    posed.pose = &raised;
    auto posed_in_the_sun = sunlit(tree_model, 0.8125F, 0.0F, 0.375F, 1.0F);
    posed_in_the_sun.pose = &raised;

    const std::vector<ModelRenderer::Instance> copies{
        at(tree_model, -0.5F, 0.5F),
        at(tree_model, 0.5F, 0.5F),
        at(bush_model, -0.75F, 0.0F),
        dim,
        sunlit(tree_model, -0.5F, -0.5F, 0.125F, 1.0F),
        sunlit(tree_model, 0.5F, -0.5F, 0.125F, 0.5F),
        sunlit(bush_model, -0.75F, -0.75F, 0.0F, 1.0F),
        posed,
        posed_in_the_sun,
    };
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, copies); },
        blue);
    CHECK(scene.renderer.drawn() == copies.size());
    const Rgb leaf_in_the_light{150, 75, 38};
    const Rgb bark_in_the_light{75, 150, 75};
    // Two with the view's lighting, which are instanced in one draw call.
    check_colour(drawn, -0.5F, 0.625F, leaf_in_the_light);
    check_colour(drawn, -0.5F, 0.375F, bark_in_the_light);
    check_colour(drawn, 0.5F, 0.625F, leaf_in_the_light);
    check_colour(drawn, 0.5F, 0.375F, bark_in_the_light);
    check_colour(drawn, -0.75F, 0.0F, {0, 75, 150});
    // One with its own lighting.
    check_colour(drawn, 0.0F, 0.625F, {100, 50, 25});
    check_colour(drawn, 0.0F, 0.375F, {50, 100, 50});
    // Three in sunlight, one of them with half its light. Half the sun's light reaches a leaf,
    // which faces the camera and so is inclined a little to the light in front of it.
    check_colour(drawn, -0.5F, -0.375F, {99, 50, 25});
    check_colour(drawn, -0.5F, -0.625F, {50, 100, 50});
    check_colour(drawn, 0.5F, -0.375F, {50, 25, 12});
    check_colour(drawn, -0.75F, -0.75F, {0, 49, 98});
    // Two in a pose that moves the leaf up by a quarter, which the trunk does not follow.
    check_colour(drawn, 0.0F, -0.125F, leaf_in_the_light);
    check_colour(drawn, 0.0F, -0.375F, background);
    check_colour(drawn, 0.0F, -0.625F, bark_in_the_light);
    check_colour(drawn, 0.8125F, 0.375F, {98, 49, 25});
    check_colour(drawn, 0.8125F, 0.125F, background);
}

TEST_CASE("a model is visible while its leaves are, and its bounding sphere includes them") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    model::Mesh trunk;
    add_quad(trunk, -0.05F, -0.05F, 0.05F, 0.05F, 0.0F, std::nullopt);
    auto tree = leafy({{0.8F, 0.0F, 0.0F}}, 0.25F, image(1, 1, {255, 0, 0, 255}));
    tree.meshes.push_back(trunk);
    scene.renderer.load(tree);

    // A leaf stays within 0.77 of its size from its bone, whatever the wind.
    const auto bound = scene.renderer.bounding_sphere();
    CHECK(bound.centre.x == doctest::Approx(0.47125));
    CHECK(bound.centre.y == doctest::Approx(0.0).scale(1.0));
    CHECK(bound.radius == doctest::Approx(0.58806).epsilon(1e-4));
    CHECK(scene.renderer.bounding_sphere(7).radius == 0.0F);

    const auto at = [](float x) {
        return ModelRenderer::Instance{0, glm::translate(glm::mat4(1.0F), {x, 0.0F, 0.0F})};
    };
    const std::vector<ModelRenderer::Instance> copies{at(-1.4F), at(-3.0F), at(0.9F), at(1.7F)};
    CHECK(scene.renderer.visible(flat_view(), copies) == std::vector<bool>{true, false, true, false});
    const auto view = flat_view();
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, copies); },
        blue);
    CHECK(scene.renderer.drawn() == 2);
    // Visible: the leaf of the first copy, whose trunk is outside the frame, and the trunk of the third.
    check_colour(drawn, -0.6F, 0.0F, red);
    check_colour(drawn, 0.9F, 0.0F, white);

    model::Drawable bare;
    bare.meshes.push_back(trunk);
    scene.renderer.load(bare);
    CHECK(scene.renderer.bounding_sphere().radius == doctest::Approx(0.070711).epsilon(1e-4));
}

TEST_CASE("a renderer rejects an inconsistent model and keeps the one it has loaded") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh sound;
    add_quad(sound, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    const auto good = one_mesh({texture("red", 0, image(1, 1, {255, 0, 0, 255}))}, sound);
    Scene scene(*graphics);
    scene.renderer.load(good);

    const auto refused = [&](const model::Drawable& drawable) {
        CHECK_THROWS_AS(scene.renderer.load(drawable), render::RenderError);
        check_colour(scene.draw(flat_view()), 0.0F, 0.0F, red);
    };
    auto bad = good;
    bad.meshes[0].indices[4] = 4;
    refused(bad);
    bad = good;
    bad.meshes[0].batches[0].texture = 1;
    refused(bad);
    bad = good;
    bad.meshes[0].batches[0].index_count = 9;
    refused(bad);
    bad = good;
    bad.meshes[0].batches[0].first_index = 3;
    refused(bad);
    bad = good;
    bad.meshes[0].batches[0].index_count = 4;
    refused(bad);
    bad = good;
    bad.textures[0].image.width = 2;
    refused(bad);
    bad = good;
    bad.textures[0].image = formats::Image{0, 1, true, {std::byte{1}}};
    refused(bad);
    // A leaf with a model, bone or texture index that the drawable does not have.
    bad = good;
    bad.leaves = {{0, 0, 0, 1.0F, 0.0F}};
    refused(bad);
    bad.models = {{"model", {{"bone", std::nullopt, {}, model::identity}}}};
    bad.leaves = {{0, 1, 0, 1.0F, 0.0F}};
    refused(bad);
    bad.leaves = {{1, 0, 0, 1.0F, 0.0F}};
    refused(bad);
    bad.leaves = {{0, 0, 1, 1.0F, 0.0F}};
    refused(bad);
    bad.leaves = {{0, 0, 0, 1.0F, 0.0F}};
    scene.renderer.load(bad);
}
