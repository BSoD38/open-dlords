#include "drawing.h"
#include "render_scenes.h"

#include "engine/level/fog.h"
#include "engine/level/moving_light.h"
#include "engine/level/water.h"
#include "engine/render/device.h"
#include "engine/render/level_renderer.h"
#include "engine/render/model_renderer.h"
#include "engine/render/targets.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

using LevelTexture = std::vector<formats::Image>;

// Sets the lightmap coordinates of the wall added last: its top left corner at `from` and its
// bottom right one at `to`, both in texels.
void set_lightmap_coordinates(level::LevelMesh& mesh, std::array<float, 2> from, std::array<float, 2> to) {
    const auto corners = std::span(mesh.vertices).last(4);
    corners[0].lightmap_coordinates = {from[0], to[1]};
    corners[1].lightmap_coordinates = from;
    corners[2].lightmap_coordinates = {to[0], from[1]};
    corners[3].lightmap_coordinates = to;
}

// A camera-facing water quad at depth z, after the walls of its level, fully lit. All of it has
// one texture coordinate in the wave bump map.
void add_water(level::LevelMesh& mesh, float left, float bottom, float right, float top, float z,
               std::array<float, 2> wave_coordinates = {0.5F, 0.5F}, bool turned_away = false) {
    if (mesh.lightmap.rgba.empty()) {
        mesh.lightmap = plain(2, 255, 255, 255);
    }
    const std::array<float, 2> lightmap_coordinates{1.0F, 1.0F};
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({{left, bottom, z}, wave_coordinates, lightmap_coordinates});
    mesh.vertices.push_back({{left, top, z}, wave_coordinates, lightmap_coordinates});
    mesh.vertices.push_back({{right, top, z}, wave_coordinates, lightmap_coordinates});
    mesh.vertices.push_back({{right, bottom, z}, wave_coordinates, lightmap_coordinates});
    if (mesh.water_index_count == 0) {
        mesh.first_water_index = static_cast<std::uint32_t>(mesh.indices.size());
    }
    const auto corners = turned_away ? std::array{0U, 2U, 1U, 0U, 3U, 2U} : std::array{0U, 1U, 2U, 0U, 2U, 3U};
    for (const std::uint32_t corner : corners) {
        mesh.indices.push_back(first + corner);
    }
    mesh.water_index_count += 6;
}

level::WaveBumpMap uniform_bump_map(std::int8_t to_the_right, std::int8_t downwards) {
    return {1, 1, {to_the_right, downwards}};
}

// So far away that the direction to it is the same from every pixel of the frame.
glm::vec3 far_towards(glm::vec3 direction) {
    return glm::normalize(direction) * 1.0e6F;
}

struct LevelScene {
    explicit LevelScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {}
    ~LevelScene() { CHECK(device_.validation_messages() == 0); }

    // The walls, then the water as it is seen from `camera_position`.
    formats::Image draw_with_water(const glm::vec3& camera_position, const level::WaterMotion& motion = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, to_clip, model_transforms);
                renderer.draw_water(commands, extent, to_clip, camera_position, motion);
            },
            blue);
    }

    formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, to_clip, model_transforms);
            },
            blue);
    }
    formats::Image draw(const level::LevelMesh& mesh, const std::vector<LevelTexture>& textures) {
        renderer.load(mesh, textures);
        return draw();
    }

    render::OffscreenTarget target;
    render::LevelRenderer renderer;
    std::vector<glm::mat4> model_transforms;
    glm::mat4 to_clip = flat_view().projection * flat_view().camera;

private:
    const render::Device& device_;
};

} // namespace

TEST_CASE("a level's walls are drawn with their textures where their triangles are wound clockwise") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 0.0F, 0.0F, 2);
    add_wall(mesh, 0.0F, -1.0F, 1.0F, 0.0F, 0.0F, 0);
    add_wall(mesh, -1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0, 1.0F, true);
    add_wall(mesh, 0.0F, 0.0F, 1.0F, 1.0F, 0.0F, 2, 1.0F, true);
    add_wall(mesh, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, 0);
    LevelScene scene(*graphics);

    // Texture 1 is drawn by no batch and needs no image.
    const auto drawn = scene.draw(mesh, {{plain(1, 255, 0, 0)}, {}, {red_and_green}});

    check_colour(drawn, -0.75F, -0.5F, red);
    check_colour(drawn, -0.25F, -0.5F, green);
    check_colour(drawn, 0.5F, -0.5F, red);
    check_colour(drawn, -0.5F, 0.5F, background);
    // Behind the back-facing wall, which occludes nothing.
    check_colour(drawn, 0.5F, 0.5F, red);
}

TEST_CASE("a level's models are drawn with their world transforms, and one without a transform as the file stores it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 0.0F, 0.0F, 0);
    add_wall(mesh, 0.0F, -1.0F, 1.0F, 0.0F, 0.0F, 1);
    mesh.batches.back().model = 1;
    add_wall(mesh, -1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 2);
    mesh.batches.back().model = 2;
    LevelScene scene(*graphics);
    const std::vector<LevelTexture> textures{{plain(1, 255, 0, 0)}, {plain(1, 0, 255, 0)}, {plain(1, 255, 255, 255)}};

    const auto as_in_the_file = scene.draw(mesh, textures);
    check_colour(as_in_the_file, -0.5F, -0.5F, red);
    check_colour(as_in_the_file, 0.5F, -0.5F, green);
    check_colour(as_in_the_file, -0.5F, 0.5F, {255, 255, 255});
    check_colour(as_in_the_file, 0.5F, 0.5F, background);

    scene.model_transforms = {glm::mat4(1.0F), glm::translate(glm::mat4(1.0F), {0.0F, 1.0F, 0.0F})};
    const auto moved = scene.draw();
    check_colour(moved, -0.5F, -0.5F, red);
    check_colour(moved, 0.5F, -0.5F, background);
    check_colour(moved, 0.5F, 0.5F, green);
    check_colour(moved, -0.5F, 0.5F, {255, 255, 255});
}

TEST_CASE("a level's texture wraps, and is sampled from the mip levels it comes with when minified") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const LevelTexture texture{plain(4, 255, 0, 0), plain(2, 0, 255, 0), plain(1, 255, 255, 255)};
    LevelScene scene(*graphics);
    const std::array<float, 4> places{-0.9F, -0.3F, 0.3F, 0.9F};
    const auto filled_with = [&](float repeats, const Rgb& expected) {
        CAPTURE(repeats);
        level::LevelMesh mesh;
        add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0, repeats);
        const auto drawn = scene.draw(mesh, {texture});
        for (const float x : places) {
            for (const float y : places) {
                check_colour(drawn, x, y, expected);
            }
        }
    };
    // The frame is 64 pixels wide: one texel of mip level 0 per pixel, then two, then four.
    filled_with(16.0F, red);
    filled_with(32.0F, green);
    filled_with(64.0F, white);
}

TEST_CASE("a level's walls are drawn with their textures modulated by the lightmap") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
    add_wall(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    // One texel on each quarter of the lightmap, and each wall at the centre of one of them.
    mesh.lightmap = image(2, 2, {128, 255, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 255, 128, 64, 255});
    set_lightmap_coordinates(mesh, {0.5F, 0.5F}, {0.5F, 0.5F});
    for (auto& corner : std::span(mesh.vertices).first(4)) {
        corner.lightmap_coordinates = {1.5F, 1.5F};
    }
    LevelScene scene(*graphics);
    const std::vector<LevelTexture> textures{{plain(1, 200, 100, 50)}};

    auto drawn = scene.draw(mesh, textures);
    check_colour(drawn, -0.5F, 0.0F, {200, 50, 13});
    check_colour(drawn, 0.5F, 0.0F, {100, 100, 0});

    scene.renderer.lit = false;
    drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.0F, {200, 100, 50});
    check_colour(drawn, 0.5F, 0.0F, {200, 100, 50});

    scene.renderer.lit = true;
    scene.renderer.textured = false;
    drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.0F, {255, 128, 64});
    check_colour(drawn, 0.5F, 0.0F, {128, 255, 0});

    scene.renderer.lit = false;
    check_colour(scene.draw(), 0.5F, 0.0F, white);
}

TEST_CASE("a level's lightmap is filtered bilinearly between texels, and offset by the shift it is given") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    // Two identical rows, so that only the coordinate along them counts: dark, light, dark, dark.
    mesh.lightmap = image(4, 2, {0, 0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255,
                                 0, 0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255});
    constexpr float from = 1.25F;
    constexpr float to = 1.75F;
    set_lightmap_coordinates(mesh, {from, 1.0F}, {to, 1.0F});
    LevelScene scene(*graphics);
    scene.draw(mesh, {{plain(1, 255, 255, 255)}});

    // The light texel has full weight at its centre, 1.5 texels from the left, and half weight on
    // either edge of it.
    const auto shade_at = [&](float x, float shift) {
        const float pixel = std::floor((x + 1.0F) / 2.0F * static_cast<float>(frame_size.width)) + 0.5F;
        const float texels = from + (to - from) * pixel / static_cast<float>(frame_size.width) + shift;
        return static_cast<int>(std::lround(255.0F * std::max(0.0F, 1.0F - std::abs(texels - 1.5F))));
    };
    for (const float shift : {0.0F, level::lightmap_correction, 0.5F, -1.0F}) {
        CAPTURE(shift);
        scene.renderer.lightmap_offset = shift;
        const auto drawn = scene.draw();
        for (const float x : {-0.9F, -0.5F, 0.0F, 0.5F, 0.9F}) {
            CAPTURE(x);
            const int shade = shade_at(x, shift);
            check_colour(drawn, x, 0.3F, {shade, shade, shade});
        }
    }
    CHECK(shade_at(0.0F, 0.0F) > 250);
    CHECK(shade_at(0.5F, 0.5F) < 100);
}

TEST_CASE("a level renderer loads one level after another, and none") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh first;
    add_wall(first, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    level::LevelMesh second;
    add_wall(second, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
    LevelScene scene(*graphics);

    check_colour(scene.draw(), 0.0F, 0.0F, background);
    check_colour(scene.draw(first, {{plain(1, 255, 0, 0)}}), 0.5F, 0.0F, red);
    const auto drawn = scene.draw(second, {{plain(2, 0, 255, 0), plain(1, 0, 255, 0)}});
    check_colour(drawn, -0.5F, 0.0F, green);
    check_colour(drawn, 0.5F, 0.0F, background);
    check_colour(scene.draw(level::LevelMesh{}, {}), -0.5F, 0.0F, background);

    level::LevelMesh hollow;
    hollow.batches.push_back({0, 0, 0, 0});
    check_colour(scene.draw(hollow, {{plain(1, 255, 0, 0)}}), -0.5F, 0.0F, background);
    check_colour(scene.draw(first, {{plain(1, 255, 0, 0)}}), -0.5F, 0.0F, red);
}

TEST_CASE("a level renderer rejects an inconsistent level and keeps the one it has loaded") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh good;
    add_wall(good, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    const std::vector<LevelTexture> images{{plain(2, 255, 0, 0), plain(1, 255, 0, 0)}};
    LevelScene scene(*graphics);
    scene.renderer.load(good, images);

    const auto refused = [&](const level::LevelMesh& mesh, const std::vector<LevelTexture>& textures) {
        CHECK_THROWS_AS(scene.renderer.load(mesh, textures), render::RenderError);
        check_colour(scene.draw(), 0.0F, 0.0F, red);
    };
    auto bad = good;
    bad.indices[4] = 4;
    refused(bad, images);
    bad = good;
    bad.batches[0].texture = 1;
    refused(bad, images);
    bad = good;
    bad.batches[0].index_count = 9;
    refused(bad, images);
    bad = good;
    bad.batches[0].first_index = 3;
    refused(bad, images);
    bad = good;
    bad.batches[0].index_count = 4;
    refused(bad, images);

    bad = good;
    bad.lightmap = {};
    refused(bad, images);
    bad = good;
    bad.lightmap.rgba.pop_back();
    refused(bad, images);

    refused(good, {});
    refused(good, {{}});
    refused(good, {{plain(2, 255, 0, 0), plain(2, 255, 0, 0)}});
    refused(good, {{plain(1, 255, 0, 0), plain(1, 255, 0, 0)}});
    auto short_of_pixels = images;
    short_of_pixels[0][0].rgba.pop_back();
    refused(good, short_of_pixels);
    refused(good, {{formats::Image{0, 0, false, {}}}});
}

TEST_CASE("a level's water seen from above adds specular by its environment map's alpha and transmits a quarter") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0);
    add_water(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.5F);
    const std::vector<LevelTexture> textures{{plain(1, 255, 0, 0)}};
    const auto from_above = far_towards({0.0F, 1.0F, 0.0F});
    LevelScene scene(*graphics);

    level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    scene.renderer.load(mesh, textures, &water);
    auto drawn = scene.draw_with_water(from_above);
    check_colour(drawn, -0.5F, 0.0F, {159, 86, 67});
    check_colour(drawn, 0.5F, 0.0F, red);

    water.reflection = image(1, 1, {40, 80, 120, 102});
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(from_above), -0.5F, 0.0F, {102, 34, 27});

    water.reflection = image(1, 1, {40, 80, 120, 0});
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(from_above), -0.5F, 0.0F, {64, 0, 0});
}

TEST_CASE("a level's water reflects more the lower the view angle, and is opaque from low down") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0);
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    const std::vector<LevelTexture> textures{{plain(1, 255, 0, 0)}};
    LevelScene scene(*graphics);

    level::WaterTextures water{image(1, 1, {40, 80, 120, 0}), flat_bump_map};
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.0F, -1.0F})), 0.0F, 0.0F, {40, 80, 120});
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.6F, -0.8F})), 0.0F, 0.0F, {16, 32, 48});
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.8F, -0.6F})), 0.0F, 0.0F, {33, 14, 22});
    // From under the water.
    check_colour(scene.draw_with_water(far_towards({0.0F, -1.0F, 0.0F})), 0.0F, 0.0F, {40, 80, 120});

    water.reflection = image(1, 1, {40, 80, 120, 255});
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.0F, -1.0F})), 0.0F, 0.0F, {168, 195, 209});
}

TEST_CASE("a level's water samples its environment map by the horizontal direction to the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    LevelScene scene(*graphics);

    // Red on the left and green on the right.
    level::WaterTextures water{image(4, 1, {255, 0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0}), flat_bump_map};
    scene.renderer.load(mesh, {}, &water);
    check_colour(scene.draw_with_water(far_towards({0.3F, 0.0F, -0.954F})), 0.0F, 0.0F, red);
    check_colour(scene.draw_with_water(far_towards({-0.3F, 0.0F, -0.954F})), 0.0F, 0.0F, green);
    check_colour(scene.draw_with_water(far_towards({0.3F, 0.0F, 0.954F})), 0.0F, 0.0F, red);

    // Red at the top and green at the bottom.
    water.reflection = image(1, 4, {255, 0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0});
    scene.renderer.load(mesh, {}, &water);
    check_colour(scene.draw_with_water(far_towards({0.954F, 0.0F, 0.3F})), 0.0F, 0.0F, red);
    check_colour(scene.draw_with_water(far_towards({0.954F, 0.0F, -0.3F})), 0.0F, 0.0F, green);
}

TEST_CASE("the wave bump map perturbs a level's water reflection, rotated and scrolled by the water's motion") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F, {0.25F, 0.5F});
    LevelScene scene(*graphics);

    // Black, then 64 more red with each of four texels, then red: 0.04 of the texture's width
    // makes 51 of red where it rises.
    formats::Image rising{20, 1, true, {}};
    for (int column = 0; column < 20; ++column) {
        const auto redness = static_cast<std::uint8_t>(std::clamp((column - 8) * 64, 0, 255));
        rising.rgba.insert(rising.rgba.end(), {std::byte{redness}, std::byte{0}, std::byte{0}, std::byte{0}});
    }
    // Reflects 0.46 of the way across the texture, between the last black texel and the first that is not.
    const auto camera_position = far_towards({0.04F, 0.0F, -1.0F});
    const level::WaterMotion still;
    const level::WaterMotion quarter_turn{{0.0F, 0.0F}, {0.0F, 1.0F}};
    const auto redness_with = [&](const level::WaveBumpMap& waves, const level::WaterMotion& motion) {
        const level::WaterTextures water{rising, waves};
        scene.renderer.load(mesh, {}, &water);
        const auto colour = colour_at(scene.draw_with_water(camera_position, motion), 0.0F, 0.0F);
        CHECK(colour[1] == 0);
        CHECK(colour[2] == 0);
        return colour[0];
    };
    const int unperturbed = 45;
    const int perturbed_right = 96;

    CHECK(std::abs(redness_with(flat_bump_map, still) - unperturbed) <= slack);
    CHECK(std::abs(redness_with(uniform_bump_map(127, 0), still) - perturbed_right) <= slack);
    CHECK(redness_with(uniform_bump_map(-127, 0), still) == 0);
    CHECK(redness_with(uniform_bump_map(-128, 0), still) == 0);
    // A downward slope perturbs the lookup downwards, which this texture does not show.
    CHECK(std::abs(redness_with(uniform_bump_map(0, 127), still) - unperturbed) <= slack);

    CHECK(std::abs(redness_with(uniform_bump_map(127, 0), quarter_turn) - unperturbed) <= slack);
    CHECK(std::abs(redness_with(uniform_bump_map(0, 127), quarter_turn) - perturbed_right) <= slack);
    CHECK(redness_with(uniform_bump_map(0, -127), quarter_turn) == 0);

    // The water is at u = 0.25 of a bump map that slopes one way on its left half and the other on its right.
    const level::WaveBumpMap two_slopes{2, 1, {127, 0, -127, 0}};
    CHECK(std::abs(redness_with(two_slopes, still) - perturbed_right) <= slack);
    CHECK(redness_with(two_slopes, {{0.5F, 0.0F}, {1.0F, 0.0F}}) == 0);
    CHECK(std::abs(redness_with(two_slopes, {{0.25F, 0.0F}, {1.0F, 0.0F}}) - unperturbed) <= slack);
    CHECK(std::abs(redness_with(two_slopes, {{0.0F, 0.75F}, {1.0F, 0.0F}}) - perturbed_right) <= slack);
}

TEST_CASE("a level's water faces the camera a little more where its waves tilt its normal towards it, and never less") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    LevelScene scene(*graphics);
    const auto brightness = [&](const level::WaveBumpMap& waves, glm::vec3 towards, const level::WaterMotion& motion) {
        const level::WaterTextures water{image(1, 1, {255, 255, 255, 0}), waves};
        scene.renderer.load(mesh, {}, &water);
        return colour_at(scene.draw_with_water(far_towards(towards), motion), 0.0F, 0.0F)[0];
    };
    const level::WaterMotion still;
    const level::WaterMotion quarter_turn{{0.0F, 0.0F}, {0.0F, 1.0F}};
    const int leaning = 250; // a fiftieth less of its reflection

    CHECK(brightness(flat_bump_map, {1.0F, 0.0F, 0.0F}, still) == 255);
    CHECK(std::abs(brightness(uniform_bump_map(127, 0), {1.0F, 0.0F, 0.0F}, still) - leaning) <= 1);
    CHECK(brightness(uniform_bump_map(-127, 0), {1.0F, 0.0F, 0.0F}, still) == 255);
    CHECK(brightness(uniform_bump_map(127, 0), {-1.0F, 0.0F, 0.0F}, still) == 255);
    CHECK(brightness(uniform_bump_map(127, 0), {0.0F, 0.0F, 1.0F}, still) == 255);
    CHECK(std::abs(brightness(uniform_bump_map(0, 127), {0.0F, 0.0F, 1.0F}, still) - leaning) <= 1);

    CHECK(std::abs(brightness(uniform_bump_map(127, 0), {0.0F, 0.0F, 1.0F}, quarter_turn) - leaning) <= 1);
    CHECK(brightness(uniform_bump_map(127, 0), {1.0F, 0.0F, 0.0F}, quarter_turn) == 255);
    CHECK(std::abs(brightness(uniform_bump_map(0, -127), {1.0F, 0.0F, 0.0F}, quarter_turn) - leaning) <= 1);
}

TEST_CASE("a level's water is modulated by the lightmap") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.5F);
    add_water(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    mesh.lightmap = image(2, 2, {128, 255, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 255, 128, 64, 255});
    for (auto& corner : std::span(mesh.vertices).first(4)) {
        corner.lightmap_coordinates = {1.5F, 1.5F};
    }
    for (auto& corner : std::span(mesh.vertices).last(4)) {
        corner.lightmap_coordinates = {0.5F, 0.5F};
    }
    const level::WaterTextures water{image(1, 1, {200, 100, 50, 0}), flat_bump_map};
    const auto camera_position = far_towards({0.0F, 0.0F, -1.0F});
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, {}, &water);

    auto drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, -0.5F, 0.0F, {200, 50, 13});
    check_colour(drawn, 0.5F, 0.0F, {100, 100, 0});

    scene.renderer.lit = false;
    drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, -0.5F, 0.0F, {200, 100, 50});
    check_colour(drawn, 0.5F, 0.0F, {200, 100, 50});

    // The water's lightmap lookup is shifted with that of the walls: half a texel towards the black one.
    scene.renderer.lit = true;
    scene.renderer.lightmap_offset = -0.5F;
    for (auto& corner : std::span(mesh.vertices).first(4)) {
        corner.lightmap_coordinates = {1.0F, 2.0F};
    }
    scene.renderer.load(mesh, {}, &water);
    check_colour(scene.draw_with_water(camera_position), -0.5F, 0.0F, {0, 0, 0});
}

TEST_CASE("a level's water is double-sided, and occludes what is drawn after it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, 0);
    add_wall(mesh, 0.0F, 0.0F, 1.0F, 1.0F, 0.25F, 0);
    add_water(mesh, -1.0F, 0.0F, 1.0F, 1.0F, 0.5F);
    add_water(mesh, -1.0F, -1.0F, 1.0F, 0.0F, 0.5F, {0.5F, 0.5F}, true);
    const std::vector<LevelTexture> textures{{plain(1, 255, 0, 0)}};
    const level::WaterTextures water{image(1, 1, {0, 0, 0, 255}), flat_bump_map};
    const auto from_above = far_towards({0.0F, 1.0F, 0.0F});
    const Rgb over_red{159, 86, 67};
    const Rgb over_the_background{96, 86, 131};
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, textures, &water);

    auto drawn = scene.draw_with_water(from_above);
    check_colour(drawn, -0.5F, 0.5F, over_red);
    check_colour(drawn, -0.5F, -0.5F, over_red);
    check_colour(drawn, 0.5F, -0.5F, over_the_background);
    // The wall in front of the water.
    check_colour(drawn, 0.5F, 0.5F, red);

    const auto view = flat_view();
    const glm::mat4 to_clip = view.projection * view.camera;
    drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            scene.renderer.draw_water(commands, extent, to_clip, from_above);
            scene.renderer.draw(commands, extent, to_clip);
        },
        blue);
    check_colour(drawn, -0.5F, 0.5F, over_the_background);
    check_colour(drawn, -0.5F, -0.5F, over_the_background);
    check_colour(drawn, 0.5F, 0.5F, red);
}

TEST_CASE("a level renderer draws the water it has textures for, of a level with walls or without") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, 0);
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    level::LevelMesh water_alone;
    add_water(water_alone, 0.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    level::LevelMesh dry;
    add_wall(dry, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, 0);
    const std::vector<LevelTexture> textures{{plain(1, 255, 0, 0)}};
    const level::WaterTextures water{image(1, 1, {40, 80, 120, 0}), flat_bump_map};
    const auto camera_position = far_towards({0.0F, 0.0F, -1.0F});
    const Rgb mirrored{40, 80, 120};
    LevelScene scene(*graphics);

    check_colour(scene.draw_with_water(camera_position), 0.0F, 0.0F, background);

    scene.renderer.load(mesh, textures);
    auto drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, background);

    scene.renderer.load(mesh, textures, &water);
    drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, -0.5F, 0.0F, mirrored);
    check_colour(drawn, 0.5F, 0.0F, mirrored);
    // Only what is asked for is drawn.
    check_colour(scene.draw(), 0.5F, 0.0F, background);

    scene.renderer.load(water_alone, {}, &water);
    drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, -0.5F, 0.0F, background);
    check_colour(drawn, 0.5F, 0.0F, mirrored);

    scene.renderer.load(water_alone, {});
    check_colour(scene.draw_with_water(camera_position), 0.5F, 0.0F, background);

    scene.renderer.load(mesh, textures, &water);
    scene.renderer.load(dry, textures, &water);
    drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, background);
}

TEST_CASE("a level renderer rejects inconsistent water and keeps the level it has loaded") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh good;
    add_water(good, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    const level::WaterTextures water{image(1, 1, {40, 80, 120, 0}), flat_bump_map};
    const auto camera_position = far_towards({0.0F, 0.0F, -1.0F});
    LevelScene scene(*graphics);
    scene.renderer.load(good, {}, &water);

    const auto refused = [&](const level::LevelMesh& mesh, const level::WaterTextures* images) {
        CHECK_THROWS_AS(scene.renderer.load(mesh, {}, images), render::RenderError);
        check_colour(scene.draw_with_water(camera_position), 0.0F, 0.0F, {40, 80, 120});
    };
    auto bad = good;
    bad.water_index_count = 9;
    refused(bad, &water);
    refused(bad, nullptr);
    bad = good;
    bad.water_index_count = 4;
    refused(bad, &water);
    bad = good;
    bad.first_water_index = 3;
    refused(bad, &water);
    bad = good;
    bad.first_water_index = 7;
    bad.water_index_count = 0;
    refused(bad, nullptr);
    bad = good;
    bad.indices[2] = 4;
    refused(bad, &water);
    bad = good;
    bad.lightmap = {};
    refused(bad, &water);

    auto images = water;
    images.bump_map.slopes.pop_back();
    refused(good, &images);
    images = water;
    images.bump_map = {0, 1, {}};
    refused(good, &images);
    images = water;
    images.bump_map = {2, 1, {0, 0}};
    refused(good, &images);
    images = water;
    images.reflection.rgba.pop_back();
    refused(good, &images);
    images = water;
    images.reflection = {};
    refused(good, &images);
}

namespace {

// Marks the four vertices added last as a face with its normal along z, whose lightmap
// axes are x and y.
void face_along_z(level::LevelMesh& mesh) {
    for (auto& corner : std::span(mesh.vertices).last(4)) {
        corner.normal = {0, 0, -1};
        corner.lightmap_axes = {0, 1};
    }
}

// From the origin along +z with a 90-degree field of view: a face at depth 1 fills the frame
// from -1 to 1.
glm::mat4 perspective_90_degrees() {
    return ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 0.1F, 100.0F) *
           glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}

constexpr level::Colour warm{1.0F, 0.5F, 0.25F};

} // namespace

TEST_CASE("a moving light shows on a level's wall wherever it exceeds the wall's lightmap") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    face_along_z(mesh);
    mesh.lightmap = plain(2, 0, 0, 0);
    const std::vector<LevelTexture> textures{{plain(1, 255, 255, 255)}};
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, textures);
    const auto over = pixel_centre(0.0F, 0.0F);

    check_colour(scene.draw(), 0.0F, 0.0F, {0, 0, 0});

    scene.renderer.lights = {{{over.x, over.y, 0.0F}, 2.0F, 0.0F, warm}};
    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {255, 128, 64});
    check_colour(drawn, 0.75F, 0.0F, {159, 80, 40});
    check_colour(drawn, 0.0F, -0.75F, {159, 80, 40});
    // The distance counts as the longer offset plus half the shorter: 0.5 + 0.125 = 0.625, out of a range of 2.
    check_colour(drawn, 0.5F, 0.25F, {175, 88, 44});
    check_colour(drawn, -0.25F, 0.5F, {175, 88, 44});

    SUBCASE("as the level module computes it, everywhere") {
        const level::MovingLight light{{0.3F, -0.2F, -0.4F}, 1.5F, 0.25F, warm};
        scene.renderer.lights = {light};
        drawn = scene.draw();
        const formats::LevelBsp::Plane plane{{0, 0, -1}, 0.0F, 2};
        for (const float x : {-0.875F, -0.5F, 0.0F, 0.25F, 0.5F, 0.875F}) {
            for (const float y : {-0.875F, -0.25F, 0.0F, 0.5F, 0.875F}) {
                const auto at = pixel_centre(x, y);
                check_colour(drawn, x, y, as_drawn(light.on(plane, {0, 1}, {at.x, at.y, 0.0F})));
            }
        }
    }
    SUBCASE("a light off the wall has a shorter range on it, less what its extra gives back") {
        scene.renderer.lights = {{{over.x, over.y, -1.0F}, 2.0F, 0.5F, warm}};
        drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, {191, 96, 48});
        check_colour(drawn, 0.75F, 0.0F, {96, 48, 24});

        scene.renderer.lights = {{{over.x, over.y, 1.0F}, 2.0F, 0.5F, warm}};
        check_colour(scene.draw(), 0.0F, 0.0F, {191, 96, 48});
    }
    SUBCASE("each colour channel is the maximum of the wall's lightmap and the moving light") {
        mesh.lightmap = plain(2, 100, 100, 100);
        scene.renderer.load(mesh, textures);
        drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, {255, 128, 100});
        check_colour(drawn, 0.75F, 0.0F, {159, 100, 100});
        check_colour(drawn, 0.9F, 0.9F, {100, 100, 100});
    }
    SUBCASE("of two lights the one that gives more") {
        scene.renderer.lights.push_back({{over.x + 0.75F, over.y, 0.0F}, 1.0F, 0.0F, {0.0F, 1.0F, 0.0F}});
        drawn = scene.draw();
        check_colour(drawn, 0.75F, 0.0F, {159, 255, 40});
        check_colour(drawn, 0.0F, 0.0F, {255, 128, 64});
    }
    SUBCASE("the wall's texture is modulated by it") {
        scene.renderer.load(mesh, std::vector<LevelTexture>{{plain(1, 200, 100, 255)}});
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 50, 64});
    }
    SUBCASE("walls drawn unlit take none of it") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.75F, 0.0F, white);
    }
    SUBCASE("no more lights than the game keeps are shown") {
        const level::MovingLight dark{{0, 0, 5}, 1.0F, 0.0F, {}};
        std::vector<level::MovingLight> lights(level::max_moving_lights, dark);
        lights.push_back(scene.renderer.lights.front());
        scene.renderer.lights = lights;
        check_colour(scene.draw(), 0.0F, 0.0F, {0, 0, 0});

        std::swap(scene.renderer.lights.front(), scene.renderer.lights.back());
        check_colour(scene.draw(), 0.0F, 0.0F, {255, 128, 64});
    }
}

TEST_CASE("a moving light lights a level's model at the model's world transform") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 0.0F, 0.0F, 0);
    face_along_z(mesh);
    mesh.batches.back().model = 1;
    mesh.lightmap = plain(2, 0, 0, 0);
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, std::vector<LevelTexture>{{plain(1, 255, 255, 255)}});
    const auto over = pixel_centre(0.5F, 0.5F);
    scene.renderer.lights = {{{over.x, over.y, 0.0F}, 1.0F, 0.0F, warm}};

    check_colour(scene.draw(), -0.5F, -0.5F, {0, 0, 0});

    scene.model_transforms = {glm::mat4(1.0F), glm::translate(glm::mat4(1.0F), {1.0F, 1.0F, 0.0F})};
    auto drawn = scene.draw();
    check_colour(drawn, 0.5F, 0.5F, {255, 128, 64});
    check_colour(drawn, 0.75F, 0.5F, {191, 96, 48});

    // A 90-degree rotation about x lays the model flat, seen from above: x to the right and z up
    // the frame. The light is a quarter of a unit above it.
    const float height = 0.5F;
    scene.model_transforms[1] = glm::translate(glm::mat4(1.0F), {1.0F, height, 0.5F}) *
                            glm::rotate(glm::mat4(1.0F), glm::half_pi<float>(), {1.0F, 0.0F, 0.0F});
    scene.to_clip = flat_view().projection *
                    glm::lookAtLH(glm::vec3(0.0F, 5.0F, 0.0F), glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    const auto under = pixel_centre(0.5F, 0.0F);
    scene.renderer.lights = {{{under.x, height + 0.25F, under.y}, 2.0F, 0.0F, warm}};
    drawn = scene.draw();
    check_colour(drawn, 0.5F, 0.0F, {223, 112, 56});
    check_colour(drawn, 0.5F, 0.25F, {191, 96, 48});
    check_colour(drawn, 0.25F, 0.0F, {191, 96, 48});
    check_colour(drawn, 0.5F, 0.75F, background);
}

TEST_CASE("a level's water is lit by a moving light as its walls are") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    face_along_z(mesh);
    mesh.lightmap = plain(2, 0, 0, 0);
    const level::WaterTextures water{image(1, 1, {200, 100, 50, 0}), flat_bump_map};
    const auto camera_position = far_towards({0.0F, 0.0F, -1.0F});
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, {}, &water);
    const auto over = pixel_centre(0.0F, 0.0F);

    check_colour(scene.draw_with_water(camera_position), 0.0F, 0.0F, {0, 0, 0});

    scene.renderer.lights = {{{over.x, over.y, 0.5F}, 2.0F, 0.0F, warm}};
    auto drawn = scene.draw_with_water(camera_position);
    check_colour(drawn, 0.0F, 0.0F, {200, 50, 13});
    check_colour(drawn, 0.75F, 0.0F, {125, 31, 8});

    scene.renderer.lit = false;
    check_colour(scene.draw_with_water(camera_position), 0.75F, 0.0F, {200, 100, 50});
}

TEST_CASE("fog is applied to a level's walls by view depth, and to its water by distance from the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    const std::vector<LevelTexture> textures{{plain(1, 255, 255, 255)}};
    LevelScene scene(*graphics);
    scene.to_clip = perspective_90_degrees();

    SUBCASE("a wall perpendicular to the view axis is equally fogged everywhere") {
        level::LevelMesh mesh;
        add_wall(mesh, -3.0F, -3.0F, 3.0F, 3.0F, 3.0F, 0);
        scene.renderer.load(mesh, textures);
        check_colour(scene.draw(), 0.0F, 0.0F, white);

        scene.renderer.fog = level::Fog{haze, 2.0F, 4.0F, 0.0F, 0.0F};
        auto drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, {128, 191, 128});
        check_colour(drawn, 0.9F, -0.9F, {128, 191, 128});

        scene.renderer.fog = level::Fog{haze, 2.0F, 6.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.5F, 0.5F, {191, 223, 191});
        scene.renderer.fog = level::Fog{haze, 3.5F, 6.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.5F, 0.5F, white);
        scene.renderer.fog = level::Fog{haze, 1.0F, 2.5F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.5F, 0.5F, {0, 128, 0});
        // The game's formula leaves everything unfogged when the fog ends before it starts.
        scene.renderer.fog = level::Fog{haze, 2.0F, 1.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.5F, 0.5F, white);

        scene.renderer.fog.reset();
        check_colour(scene.draw(), 0.9F, -0.9F, white);
    }
    SUBCASE("the fog is applied over the lighting and the texture of a wall") {
        level::LevelMesh mesh;
        add_wall(mesh, -3.0F, -3.0F, 3.0F, 3.0F, 3.0F, 0);
        mesh.lightmap = plain(2, 128, 128, 128);
        scene.renderer.load(mesh, std::vector<LevelTexture>{{plain(1, 255, 0, 0)}});
        scene.renderer.fog = level::Fog{haze, 2.0F, 4.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 64, 0});
    }
    SUBCASE("water is more fogged the farther from the camera it is") {
        level::LevelMesh mesh;
        add_water(mesh, -3.0F, -3.0F, 3.0F, 3.0F, 3.0F);
        const level::WaterTextures water{image(1, 1, {200, 100, 50, 0}), flat_bump_map};
        scene.renderer.load(mesh, {}, &water);
        const glm::vec3 camera_position{0.0F};
        const auto clear = scene.draw_with_water(camera_position);
        const auto own = [&](float x, float y) {
            const auto colour = colour_at(clear, x, y);
            return level::Colour{static_cast<float>(colour[0]) / 255.0F, static_cast<float>(colour[1]) / 255.0F,
                                 static_cast<float>(colour[2]) / 255.0F};
        };

        // Its fog uses the second pair of distances.
        const level::Fog fog{haze, 0.0F, 0.1F, 3.0F, 4.5F};
        scene.renderer.fog = fog;
        const auto drawn = scene.draw_with_water(camera_position);
        for (const float x : {0.0F, 0.5F, 0.75F, 0.875F}) {
            const float y = 0.0F;
            const auto at = pixel_centre(x, y) * 3.0F;
            const float left = level::Fog::factor(fog.start, fog.end, glm::length(glm::vec3(at, 3.0F)));
            check_colour(drawn, x, y, as_drawn(mixed(haze, own(x, y), left)));
        }
        CHECK(colour_at(drawn, 0.875F, 0.0F) != colour_at(clear, 0.875F, 0.0F));
    }
}

TEST_CASE("fog is applied to a model by its distance from the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    model::Mesh mesh;
    add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    const auto drawable = one_mesh({texture("wall", 0, plain(1, 255, 255, 255))}, mesh);
    auto view = flat_view();
    check_colour(scene.draw(drawable, view), 0.0F, 0.0F, white);

    // The camera is five units in front of the model.
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 4.0F, 6.0F};
    auto drawn = scene.draw(view);
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.875F, 0.0F}, std::pair{-0.875F, 0.875F}}) {
        const auto at = pixel_centre(x, y);
        const float left = level::Fog::factor(4.0F, 6.0F, glm::length(glm::vec3(at, 5.0F)));
        check_colour(drawn, x, y, as_drawn(mixed(haze, {1.0F, 1.0F, 1.0F}, left)));
    }
    check_colour(drawn, 0.0F, 0.0F, {128, 191, 128});

    view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 1.0F, 4.5F};
    check_colour(scene.draw(view), 0.0F, 0.0F, {0, 128, 0});
    view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 5.5F, 9.0F};
    check_colour(scene.draw(view), 0.0F, 0.0F, white);
}
