#include "drawing.h"
#include "render_scenes.h"

#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/culling.h"
#include "engine/render/targets.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using data::TextureTraits;
using render::ModelRenderer;
using Source = model::Texture::Source;

namespace {

// Gives the drawable a model of that many bones, all at the identity, and binds its mesh to
// them: rigidly to the first, or skinned with every vertex fully weighted to the first.
void with_bones(model::Drawable& drawable, std::size_t bone_count, bool skinned) {
    drawable.models = {{"model", {}}};
    auto& mesh = drawable.meshes.at(0);
    mesh.bones.clear();
    for (std::size_t bone = 0; bone < bone_count; ++bone) {
        drawable.models[0].bones.push_back({"bone", std::nullopt, {}, model::identity});
        mesh.bones.push_back(bone);
    }
    mesh.rigid = !skinned;
    if (skinned) {
        mesh.weights_per_vertex = 1;
        mesh.bone_weights.assign(mesh.vertices.size(), 255);
        mesh.bone_indices.assign(mesh.vertices.size(), 0);
    }
}

constexpr model::Matrix shifted(float x) {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, 0, 0, 1};
}

// 180 degrees about y.
constexpr model::Matrix rotated_180{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};

} // namespace

TEST_CASE("a bounding box is culled when it lies wholly outside one frustum plane") {
    const auto cube = [](glm::vec3 centre, float half) { return render::BoundingBox{centre - half, centre + half}; };

    SUBCASE("with a perspective projection") {
        // From the origin along +z: a 90-degree field of view, aspect 1, near plane 10, far plane 1000.
        const auto to_clip = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 10.0F, 1000.0F) *
                             glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 100.0F}, 0.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, 0.0F, -100.0F}, 10.0F)));
        CHECK(render::outside_frustum(to_clip, cube({-300.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK(render::outside_frustum(to_clip, cube({300.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, -300.0F, 100.0F}, 10.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, 300.0F, 100.0F}, 10.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 2000.0F}, 10.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 4.0F}, 2.0F)));

        CHECK_FALSE(render::outside_frustum(to_clip, cube({-105.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 105.0F, 100.0F}, 10.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 1000.0F}, 10.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 10.0F}, 5.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 0.0F}, 50.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 0.0F}, 5000.0F)));
        // Every corner is outside some plane, though not all outside the same one.
        CHECK_FALSE(render::outside_frustum(to_clip,
                                            render::BoundingBox{{-5000.0F, -1.0F, 100.0F}, {5000.0F, 1.0F, 101.0F}}));
    }
    SUBCASE("with an orthographic projection") {
        const auto to_clip = glm::orthoLH_ZO(-50.0F, 50.0F, -20.0F, 20.0F, 1.0F, 100.0F);
        CHECK_FALSE(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 50.0F}, 5.0F)));
        CHECK_FALSE(render::outside_frustum(to_clip, cube({52.0F, 0.0F, 50.0F}, 5.0F)));
        CHECK(render::outside_frustum(to_clip, cube({60.0F, 0.0F, 50.0F}, 5.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, -30.0F, 50.0F}, 5.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, 0.0F, 110.0F}, 5.0F)));
        CHECK(render::outside_frustum(to_clip, cube({0.0F, 0.0F, -10.0F}, 5.0F)));
    }
}

TEST_CASE("triangles wound clockwise on screen are drawn, the others only when double-sided") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, 0.2F, 0.2F, 0.8F, 0.8F, 0.0F, std::nullopt, true);
    add_quad(mesh, -0.8F, 0.2F, -0.2F, 0.8F, 0.0F, std::nullopt, false);
    add_quad(mesh, -0.8F, -0.8F, -0.2F, -0.2F, 0.0F, 0, false);
    add_quad(mesh, 0.2F, -0.8F, 0.8F, -0.2F, 0.0F, 0, true);
    Scene scene(*graphics);

    SUBCASE("with an orthographic projection") {
        const auto drawn = scene.draw(
            one_mesh({texture("cape", TextureTraits::DoubleSided, image(1, 1, {255, 0, 0, 255}))}, mesh));
        check_colour(drawn, 0.5F, 0.5F, white);
        check_colour(drawn, -0.5F, 0.5F, background);
        check_colour(drawn, -0.5F, -0.5F, red);
        check_colour(drawn, 0.5F, -0.5F, red);
        check_colour(drawn, 0.0F, 0.0F, background);
    }
    SUBCASE("with the viewer's perspective projection") {
        auto view = flat_view();
        view.camera_position = {0.0F, 0.0F, -2.0F};
        view.camera = glm::lookAtLH(view.camera_position, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
        // One unit to each edge at the distance of the model.
        view.projection = ModelRenderer::perspective(2.0F * std::atan(0.5F), 1.0F, 0.1F, 20.0F);
        const auto drawn = scene.draw(
            one_mesh({texture("cape", TextureTraits::DoubleSided, image(1, 1, {255, 0, 0, 255}))}, mesh), view);
        check_colour(drawn, 0.5F, 0.5F, white);
        check_colour(drawn, -0.5F, 0.5F, background);
        check_colour(drawn, -0.5F, -0.5F, red);
        check_colour(drawn, 0.5F, -0.5F, red);
    }
}

TEST_CASE("a texture is mapped onto a quad with its first row at the top") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    // Red and green above white and black, each two texels wide and high.
    formats::Image quarters{4, 4, false, {}};
    const std::array<std::array<std::uint8_t, 3>, 4> colours{{{255, 0, 0}, {0, 255, 0}, {255, 255, 255}, {0, 0, 0}}};
    for (std::size_t y = 0; y < 4; ++y) {
        for (std::size_t x = 0; x < 4; ++x) {
            const auto& colour = colours[y / 2 * 2 + x / 2];
            quarters.rgba.insert(quarters.rgba.end(),
                                 {std::byte{colour[0]}, std::byte{colour[1]}, std::byte{colour[2]}, std::byte{255}});
        }
    }
    Scene scene(*graphics);
    const auto drawn = scene.draw(one_mesh({texture("four", 0, quarters)}, mesh));
    check_colour(drawn, -0.5F, 0.5F, red);
    check_colour(drawn, 0.5F, 0.5F, green);
    check_colour(drawn, -0.5F, -0.5F, white);
    check_colour(drawn, 0.5F, -0.5F, {0, 0, 0});
}

TEST_CASE("the depth test keeps the nearer of two quads, whichever is drawn first") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, 0);
    add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 2.0F, std::nullopt);
    add_quad(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0);
    Scene scene(*graphics);
    const auto drawn = scene.draw(one_mesh({texture("red", 0, image(1, 1, {255, 0, 0, 255}))}, mesh));
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, red);
}

TEST_CASE("the depth test tells two quads apart at the far end of a view as deep as a level's") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    constexpr float away = 900000.0F;
    constexpr float behind = away + 16.0F;
    model::Mesh mesh;
    add_quad(mesh, -away, -away, 0.0F, away, away, 0);
    add_quad(mesh, -away, -away, 0.0F, away, behind, std::nullopt);
    add_quad(mesh, 0.0F, -away, away, away, behind, 0);
    add_quad(mesh, 0.0F, -away, away, away, away, std::nullopt);
    auto view = flat_view();
    view.camera_position = glm::vec3(0.0F);
    view.camera = glm::lookAtLH(view.camera_position, glm::vec3(0.0F, 0.0F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    view.projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 32.0F, 960000.0F);
    Scene scene(*graphics);
    const auto drawn = scene.draw(one_mesh({texture("red", 0, image(1, 1, {255, 0, 0, 255}))}, mesh), view);
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, white);
}

TEST_CASE("alpha only counts for textures flagged as alpha-tested or alpha-blended") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Four texels side by side: red of alpha 0, 39, 40 and 128.
    const auto steps = image(4, 1, {255, 0, 0, 0, 255, 0, 0, 39, 255, 0, 0, 40, 255, 0, 0, 128});
    const auto strip = [](std::size_t texture_index) {
        model::Mesh mesh;
        for (int i = 0; i < 4; ++i) {
            const float left = -1.0F + 0.5F * static_cast<float>(i);
            const float u = (static_cast<float>(i) + 0.5F) / 4.0F;
            add_quad(mesh, left, -1.0F, left + 0.5F, 1.0F, 0.0F, texture_index, true, {u, 0.5F}, {u, 0.5F});
        }
        return mesh;
    };
    Scene scene(*graphics);

    SUBCASE("an unflagged texture is opaque whatever its alpha") {
        const auto drawn = scene.draw(one_mesh({texture("plain", 0, steps)}, strip(0)));
        for (const float x : {-0.75F, -0.25F, 0.25F, 0.75F}) {
            check_colour(drawn, x, 0.0F, red);
        }
    }
    SUBCASE("an alpha-tested texture discards fragments of an alpha below 40 of 255 and is opaque elsewhere") {
        const auto drawn = scene.draw(one_mesh({texture("masked", TextureTraits::AlphaTested, steps)}, strip(0)));
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, -0.25F, 0.0F, background);
        check_colour(drawn, 0.25F, 0.0F, red);
        check_colour(drawn, 0.75F, 0.0F, red);
    }
    SUBCASE("an alpha-blended texture is blended over the framebuffer by its alpha, and discarded only at alpha 0") {
        const auto drawn = scene.draw(one_mesh({texture("blended", TextureTraits::AlphaBlended, steps)}, strip(0)));
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, -0.25F, 0.0F, {39, 0, 216});
        check_colour(drawn, 0.25F, 0.0F, {40, 0, 215});
        check_colour(drawn, 0.75F, 0.0F, {128, 0, 127});
    }
    SUBCASE("a file's texture without an alpha channel is drawn opaque, or not at all when asked") {
        auto opaque = image(1, 1, {255, 0, 0, 255});
        opaque.has_alpha = false;
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
        add_quad(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.0F, 1);
        const auto drawable = one_mesh({texture("masked", TextureTraits::AlphaTested, opaque),
                                        texture("blended", TextureTraits::AlphaBlended, opaque)}, mesh);
        REQUIRE(drawable.textures[0].alpha_is_undefined());
        auto drawn = scene.draw(drawable);
        check_colour(drawn, -0.5F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.0F, red);
        scene.renderer.undefined_alpha = ModelRenderer::UndefinedAlpha::Clear;
        drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.0F, background);
        check_colour(drawn, 0.5F, 0.0F, background);
    }
}

TEST_CASE("alpha-blended quads are drawn after the opaque ones and do not occlude what is behind them") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Red on the left and green on the right, both of alpha 128.
    const auto halves = image(2, 1, {255, 0, 0, 128, 0, 255, 0, 128});
    const std::array<float, 2> in_red{0.25F, 0.5F};
    const std::array<float, 2> in_green{0.75F, 0.5F};
    Scene scene(*graphics);

    SUBCASE("an opaque quad in front of an alpha-blended one occludes it, and one behind shows through") {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 2.0F, 0, true, in_red, in_red);
        add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, std::nullopt);
        add_quad(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 3.0F, std::nullopt);
        const auto drawn = scene.draw(one_mesh({texture("glass", TextureTraits::AlphaBlended, halves)}, mesh));
        check_colour(drawn, -0.5F, 0.0F, white);
        check_colour(drawn, 0.5F, 0.0F, {255, 127, 127});
    }
    SUBCASE("the triangles of a batch are sorted front to back, as the game sorts them") {
        model::Mesh mesh;
        mesh.vertices = {{{-1, -1, 3}, {0, 0, -1}, in_green}, {{-1, 1, 3}, {0, 0, -1}, in_green},
                         {{1, 1, 3}, {0, 0, -1}, in_green},   {{-1, -1, 1}, {0, 0, -1}, in_red},
                         {{-1, 1, 1}, {0, 0, -1}, in_red},    {{1, 1, 1}, {0, 0, -1}, in_red}};
        mesh.indices = {0, 1, 2, 3, 4, 5};
        mesh.batches = {{0, 6, 0}};
        scene.renderer.load(one_mesh({texture("glass", TextureTraits::AlphaBlended, halves)}, mesh));
        // The far green is blended over the near red.
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, {64, 128, 64});
        scene.renderer.triangle_order = ModelRenderer::TriangleOrder::BackToFront;
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, {128, 64, 64});
    }
    SUBCASE("the opacity of an instance multiplies the alpha of its alpha-blended batches, and of no others") {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 2.0F, 0, true, in_red, in_red);
        add_quad(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 2.0F, std::nullopt);
        scene.renderer.load(one_mesh({texture("glass", TextureTraits::AlphaBlended, halves)}, mesh));
        const auto at_opacity = [&](float opacity) {
            ModelRenderer::Instance instance{0, glm::mat4(1.0F)};
            instance.opacity = opacity;
            return scene.target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.renderer.draw(commands, extent, flat_view(), std::vector{instance});
                },
                blue);
        };
        check_colour(at_opacity(1.0F), -0.5F, 0.0F, {128, 0, 127});
        check_colour(at_opacity(0.5F), -0.5F, 0.0F, {64, 0, 191});
        check_colour(at_opacity(0.0F), -0.5F, 0.0F, background);
        check_colour(at_opacity(0.0F), 0.5F, 0.0F, white);
    }
    SUBCASE("the batches of the farther model are drawn first") {
        model::Drawable drawable;
        drawable.textures = {texture("glass", TextureTraits::AlphaBlended, halves)};
        model::Mesh near_mesh;
        near_mesh.model = 0;
        add_quad(near_mesh, -1.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0, true, in_red, in_red);
        model::Mesh far_mesh;
        far_mesh.model = 1;
        add_quad(far_mesh, -1.0F, -1.0F, 1.0F, 1.0F, 3.0F, 0, true, in_green, in_green);
        drawable.meshes = {near_mesh, far_mesh};
        check_colour(scene.draw(drawable), 0.0F, 0.0F, {128, 64, 64});
        std::swap(drawable.meshes[0], drawable.meshes[1]);
        check_colour(scene.draw(drawable), 0.0F, 0.0F, {128, 64, 64});
    }
}

TEST_CASE("an unlit texture is drawn unshaded and the others are lit") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
    add_quad(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.0F, 1);
    Scene scene(*graphics);
    scene.renderer.load(one_mesh({texture("lit", 0, image(1, 1, {200, 100, 50, 255})),
                                  texture("unlit", TextureTraits::Unlit, image(1, 1, {200, 100, 50, 255}))}, mesh));
    auto view = flat_view();
    view.ambient = glm::vec3(0.5F);
    view.light_colour = glm::vec3(0.25F);

    view.light_direction = {0.0F, 1.0F, 0.0F};
    auto drawn = scene.draw(view);
    check_colour(drawn, -0.5F, 0.0F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.0F, {200, 100, 50});

    view.light_direction = {0.0F, 0.0F, -3.0F};
    drawn = scene.draw(view);
    check_colour(drawn, -0.5F, 0.0F, {150, 75, 38});
    check_colour(drawn, 0.5F, 0.0F, {200, 100, 50});

    view.light_colour = glm::vec3(4.0F);
    check_colour(scene.draw(view), -0.5F, 0.0F, {200, 100, 50});
}

TEST_CASE("a scrolling texture scrolls the texture coordinates of its whole mesh") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -1.0F, 0.0F, 1.0F, 1.0F, 0.0F, 0);
    add_quad(mesh, -1.0F, -1.0F, 1.0F, 0.0F, 0.0F, 1);
    auto moving = texture("moving", 0, red_and_green);
    moving.traits.scroll_u = 5;
    auto drawable = one_mesh({moving, texture("carried along", 0, red_and_green)}, mesh);
    Scene scene(*graphics);

    SUBCASE("five units scroll one texture width per second, in frames of a tenth of a second at most") {
        scene.renderer.load(drawable);
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, red);
        check_colour(scene.draw(flat_view()), 0.5F, 0.5F, green);
        for (int frame = 0; frame < 5; ++frame) {
            scene.renderer.advance(0.1F);
        }
        auto drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.5F, green);
        check_colour(drawn, 0.5F, 0.5F, red);
        check_colour(drawn, -0.5F, -0.5F, green);
        check_colour(drawn, 0.5F, -0.5F, red);
    }
    SUBCASE("a frame of any length counts as a tenth of a second") {
        scene.renderer.load(drawable);
        scene.renderer.advance(30.0F);
        // Scrolled by a tenth of the texture: just inside the green half, where thirty whole widths would not be.
        check_colour(scene.draw(flat_view()), 0.1F, 0.5F, green);
        check_colour(scene.draw(flat_view()), -0.9F, 0.5F, red);
    }
    SUBCASE("a skinned mesh does not scroll") {
        drawable.meshes[0].rigid = false;
        scene.renderer.load(drawable);
        for (int frame = 0; frame < 5; ++frame) {
            scene.renderer.advance(0.1F);
        }
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, red);
    }
    SUBCASE("loading a model resets the scrolling") {
        scene.renderer.load(drawable);
        for (int frame = 0; frame < 5; ++frame) {
            scene.renderer.advance(0.1F);
        }
        scene.renderer.load(drawable);
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, red);
    }
}

TEST_CASE("a texture from an image file is sampled from its mipmaps when minified, a model file's from its one level") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Stripes four texels wide. Minified to an eighth of its size, every pixel of the frame samples
    // the centre of a black stripe in mip level 0, and grey in the smaller mip levels.
    formats::Image stripes{64, 64, false, {}};
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            const auto value = (x + 2) / 4 % 2 == 0 ? std::byte{255} : std::byte{0};
            stripes.rgba.insert(stripes.rgba.end(), {value, value, value, std::byte{255}});
        }
    }
    model::Mesh mesh;
    add_quad(mesh, -0.125F, -0.125F, 0.125F, 0.125F, 0.0F, 0);
    const std::array<float, 4> inside{-0.09F, -0.03F, 0.03F, 0.09F};
    Scene scene(*graphics);

    auto drawn = scene.draw(one_mesh({texture("loose", 0, stripes, Source::Cache)}, mesh));
    for (const float x : inside) {
        for (const float y : inside) {
            const auto colour = colour_at(drawn, x, y);
            CAPTURE(colour[0]);
            CHECK(std::abs(colour[0] - 128) <= 4);
        }
    }

    drawn = scene.draw(one_mesh({texture("in the file", 0, stripes, Source::File)}, mesh));
    for (const float x : inside) {
        for (const float y : inside) {
            check_colour(drawn, x, y, {0, 0, 0});
        }
    }
}

TEST_CASE("a pose transforms each mesh by its bones") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto red_texture = texture("red", 0, image(1, 1, {255, 0, 0, 255}));

    SUBCASE("a rigid mesh follows its bone through an animation") {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
        mesh.bones = {0};
        auto drawable = one_mesh({red_texture}, mesh);
        drawable.models.push_back({"model", {{"bone", std::nullopt, {}, model::identity}}});
        model::Animation slide;
        slide.duration = 2.0F;
        slide.tracks = {formats::Gr2Scene::TransformTrack{
            "bone", formats::Gr2Scene::Curve{1, {0.0F, 1.0F, 2.0F}, {0, 0, 0, 1, 0, 0, 0, 0, 0}}, {}, {}}};
        drawable.animation = slide;

        auto drawn = scene.draw(drawable);
        check_colour(drawn, -0.5F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.0F, background);

        scene.renderer.set_pose(drawable.pose(&slide, 1.0F));
        drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.0F, background);
        check_colour(drawn, 0.5F, 0.0F, red);

        scene.renderer.set_pose(drawable.pose(&slide, 2.5F));
        drawn = scene.draw(flat_view());
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.75F, 0.0F, background);
    }
    SUBCASE("the vertices of a skinned mesh are transformed by their bones' skinning matrices") {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
        auto drawable = one_mesh({red_texture}, mesh);
        with_bones(drawable, 2, true);
        // The right edge is weighted to the second bone.
        drawable.meshes[0].bone_indices = {0, 0, 1, 1};
        check_colour(scene.draw(drawable), 0.5F, 0.0F, background);

        auto pose = drawable.initial_pose();
        pose.skin_matrices.at(2) = shifted(1.0F);
        scene.renderer.set_pose(pose);
        auto drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.0F, red);

        scene.renderer.set_pose(drawable.initial_pose());
        check_colour(scene.draw(flat_view()), 0.5F, 0.0F, background);
    }
    SUBCASE("a vertex blends the skinning matrices of its bones by their weights, with up to eight influences") {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, -0.5F, 1.0F, 0.0F, 0);
        auto drawable = one_mesh({red_texture}, mesh);
        with_bones(drawable, 10, true);
        auto& skinned = drawable.meshes[0];
        skinned.weights_per_vertex = 9;
        skinned.bone_weights.clear();
        skinned.bone_indices.clear();
        for (std::size_t vertex = 0; vertex < skinned.vertices.size(); ++vertex) {
            // The second bone has zero weight and does not count as one of the eight influences.
            skinned.bone_weights.insert(skinned.bone_weights.end(), {32, 0, 32, 32, 32, 32, 32, 32, 31});
            skinned.bone_indices.insert(skinned.bone_indices.end(), {0, 1, 2, 3, 4, 5, 6, 7, 8});
        }
        check_colour(scene.draw(drawable), -0.75F, 0.0F, red);

        auto pose = drawable.initial_pose();
        pose.skin_matrices.at(1 + 1) = shifted(50.0F);
        // The last four weights are 127 of 255 together, which translates the strip by just under one unit.
        for (const std::size_t bone : {5U, 6U, 7U, 8U}) {
            pose.skin_matrices.at(1 + bone) = shifted(2.0F);
        }
        scene.renderer.set_pose(pose);
        const auto drawn = scene.draw(flat_view());
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, -0.1F, 0.0F, background);
        check_colour(drawn, 0.1F, 0.0F, red);
        check_colour(drawn, 0.4F, 0.0F, red);
        check_colour(drawn, 0.6F, 0.0F, background);

        SUBCASE("a vertex with more than eight bone influences is rejected, and the previous model stays loaded") {
            for (std::size_t vertex = 0; vertex < skinned.vertices.size(); ++vertex) {
                skinned.bone_weights[vertex * 9 + 1] = 1;
            }
            CHECK_THROWS_AS(scene.renderer.load(drawable), render::RenderError);
            check_colour(scene.draw(flat_view()), 0.1F, 0.0F, red);
        }
    }
    SUBCASE("lighting uses the normal as rotated by its bone") {
        for (const bool skinned : {false, true}) {
            CAPTURE(skinned);
            model::Mesh mesh;
            add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
            auto drawable =
                one_mesh({texture("grey", TextureTraits::DoubleSided, image(1, 1, {200, 200, 200, 255}))}, mesh);
            with_bones(drawable, 1, skinned);
            scene.renderer.load(drawable);
            auto view = flat_view();
            view.ambient = glm::vec3(0.5F);
            view.light_colour = glm::vec3(0.5F);
            view.light_direction = {0.0F, 0.0F, -1.0F};
            check_colour(scene.draw(view), 0.0F, 0.0F, {200, 200, 200});

            auto pose = drawable.initial_pose();
            // The quad now faces away from the light.
            pose.skin_matrices.at(1) = rotated_180;
            scene.renderer.set_pose(pose);
            check_colour(scene.draw(view), 0.0F, 0.0F, {100, 100, 100});
        }
    }
    SUBCASE("alpha-blended triangles are sorted by their posed positions") {
        const auto halves = image(2, 1, {255, 0, 0, 128, 0, 255, 0, 128});
        const std::array<float, 2> in_red{0.25F, 0.5F};
        const std::array<float, 2> in_green{0.75F, 0.5F};
        model::Mesh mesh;
        // An opaque corner triangle first, so that the alpha-blended batch does not start at the first
        // vertex. Then two triangles stored facing away from the camera, the red one nearer.
        mesh.vertices = {{{0.8F, -1, 2}, {0, 0, 1}, in_red}, {{1, -0.8F, 2}, {0, 0, 1}, in_red},
                         {{1, -1, 2}, {0, 0, 1}, in_red},    {{-1, -1, 1}, {0, 0, 1}, in_red},
                         {{1, 1, 1}, {0, 0, 1}, in_red},     {{-1, 1, 1}, {0, 0, 1}, in_red},
                         {{-1, -1, 3}, {0, 0, 1}, in_green}, {{1, 1, 3}, {0, 0, 1}, in_green},
                         {{-1, 1, 3}, {0, 0, 1}, in_green}};
        mesh.indices = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        mesh.batches = {{0, 3, 1}, {3, 6, 0}};
        auto drawable = one_mesh({texture("glass", TextureTraits::AlphaBlended, halves), red_texture}, mesh);
        with_bones(drawable, 1, false);
        check_colour(scene.draw(drawable), -0.5F, 0.5F, background);
        // A 180-degree rotation brings the green one nearer, so that the red is blended over it.
        auto turned = drawable.initial_pose();
        turned.skin_matrices.at(1) = rotated_180;
        const auto draw_instance_rotated = [&]() {
            const ModelRenderer::Instance instance{0, glm::mat4(1.0F), std::nullopt, &turned};
            return scene.target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.renderer.draw(commands, extent, flat_view(), std::span(&instance, 1));
                },
                blue);
        };

        SUBCASE("a rigid mesh by its bone's transform") {
            check_colour(draw_instance_rotated(), 0.5F, 0.5F, {128, 64, 64});
            scene.renderer.set_pose(turned);
            check_colour(scene.draw(flat_view()), 0.5F, 0.5F, {128, 64, 64});
        }
        SUBCASE("a skinned mesh by its skinned vertices") {
            with_bones(drawable, 1, true);
            scene.renderer.load(drawable);
            check_colour(draw_instance_rotated(), 0.5F, 0.5F, {128, 64, 64});
            check_colour(scene.draw(flat_view()), -0.5F, 0.5F, background);
            scene.renderer.set_pose(turned);
            check_colour(scene.draw(flat_view()), 0.5F, 0.5F, {128, 64, 64});
        }
    }
    SUBCASE("a pose of another model is rejected, and the model keeps its current pose") {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
        auto drawable = one_mesh({red_texture}, mesh);
        with_bones(drawable, 1, true);
        scene.renderer.load(drawable);
        const auto refused = [&](const model::Pose& pose) {
            CHECK_THROWS_AS(scene.renderer.set_pose(pose), render::RenderError);
            check_colour(scene.draw(flat_view()), 0.0F, 0.0F, red);
        };
        refused({});
        auto pose = drawable.initial_pose();
        pose.skin_matrices.pop_back();
        refused(pose);
        pose = drawable.initial_pose();
        pose.skin_matrices.push_back(model::identity);
        refused(pose);
    }
}

TEST_CASE("a renderer loads one model after another") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    for (int round = 0; round < 3; ++round) {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, round == 1 ? std::optional<std::size_t>() : 0);
        const auto drawn = scene.draw(one_mesh({texture("red", 0, image(1, 1, {255, 0, 0, 255})),
                                                texture("never drawn", 0, image(3, 5, {}))}, mesh));
        check_colour(drawn, 0.0F, 0.0F, round == 1 ? white : red);
        CHECK(scene.renderer.drawable().meshes.size() == 1);
    }
    check_colour(scene.draw(model::Drawable{}), 0.0F, 0.0F, background);
}

TEST_CASE("several models are drawn, each once per instance with that instance's world transform") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const auto square = [](std::uint8_t r, std::uint8_t g, bool skinned = false, float half = 0.25F) {
        model::Mesh mesh;
        add_quad(mesh, -half, -half, half, half, 0.0F, 0);
        auto drawable = one_mesh({texture("paint", 0, image(1, 1, {r, g, 0, 255}))}, mesh);
        with_bones(drawable, 1, skinned);
        return drawable;
    };
    const auto at = [](std::size_t model, float x, float y, float size = 1.0F) {
        return ModelRenderer::Instance{model,
                                       glm::scale(glm::translate(glm::mat4(1.0F), {x, y, 0.0F}), glm::vec3(size))};
    };
    Scene scene(*graphics);
    const auto draw = [&scene](const std::vector<ModelRenderer::Instance>& instances) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, flat_view(), instances);
            },
            blue);
    };
    // A rigid and a skinned model.
    CHECK(scene.renderer.add(square(255, 0)) == 0);
    CHECK(scene.renderer.add(square(0, 255, true)) == 1);
    CHECK(scene.renderer.count() == 2);

    const auto drawn = draw({at(0, -0.5F, 0.5F), at(1, 0.5F, 0.5F), at(0, 0.5F, -0.5F), at(1, -0.5F, -0.5F, 2.0F)});
    check_colour(drawn, -0.5F, 0.5F, red);
    check_colour(drawn, 0.5F, 0.5F, green);
    check_colour(drawn, 0.5F, -0.5F, red);
    check_colour(drawn, 0.0F, 0.5F, background);
    check_colour(drawn, 0.9F, 0.9F, background);
    // The instance scaled by two reaches the corner.
    check_colour(drawn, -0.9F, -0.9F, green);

    SUBCASE("without an instance list, the first model is drawn with the view's world matrix") {
        const auto first = scene.draw(flat_view());
        check_colour(first, 0.0F, 0.0F, red);
        check_colour(first, 0.5F, 0.5F, background);
    }
    SUBCASE("an empty instance list draws nothing") {
        check_colour(draw({}), 0.0F, 0.0F, background);
    }
    SUBCASE("a pose is set on the model it is given for") {
        auto pose = scene.renderer.drawable(1).initial_pose();
        pose.skin_matrices.at(1) = shifted(0.5F);
        scene.renderer.set_pose(std::move(pose), 1);
        const auto moved = draw({at(0, 0.0F, 0.0F), at(1, 0.0F, 0.0F)});
        check_colour(moved, -0.15F, 0.0F, red);
        check_colour(moved, 0.6F, 0.0F, green);
        CHECK_THROWS_AS(scene.renderer.set_pose(scene.renderer.drawable(1).initial_pose(), 2), render::RenderError);
    }
    SUBCASE("an instance with its own pose is drawn in it, and the other instances in the model's pose") {
        for (const bool skinned : {false, true}) {
            CAPTURE(skinned);
            const auto model = scene.renderer.add(square(255, 255, skinned));
            const Rgb yellow{255, 255, 0};
            auto to_the_right = scene.renderer.drawable(model).initial_pose();
            to_the_right.skin_matrices.at(1) = shifted(0.5F);
            auto to_the_left = to_the_right;
            to_the_left.skin_matrices.at(1) = shifted(-0.5F);
            auto first = at(model, 0.0F, 0.5F);
            first.pose = &to_the_right;
            auto second = at(model, 0.0F, 0.0F);
            auto third = at(model, 0.0F, -0.5F);
            third.pose = &to_the_left;
            const auto drawn_so = draw({at(0, -0.6F, 0.5F), first, second, third});
            check_colour(drawn_so, -0.6F, 0.5F, red);
            check_colour(drawn_so, 0.5F, 0.5F, yellow);
            check_colour(drawn_so, 0.0F, 0.5F, background);
            check_colour(drawn_so, 0.0F, 0.0F, yellow);
            check_colour(drawn_so, 0.5F, 0.0F, background);
            check_colour(drawn_so, -0.5F, -0.5F, yellow);
            check_colour(drawn_so, 0.0F, -0.5F, background);
        }
    }
    SUBCASE("an instance is culled when its model's bounding sphere is outside the view frustum") {
        // The bounding sphere of a quad half a unit wide has a radius of 0.354.
        const std::vector<ModelRenderer::Instance> instances{at(0, -0.5F, 0.5F),  at(1, 3.0F, 0.0F),
                                                             at(0, 1.2F, 0.8F),   at(1, 0.0F, -1.4F),
                                                             at(1, 1.9F, -0.6F, 4.0F)};
        const std::vector<bool> expected{true, false, true, false, true};
        CHECK(scene.renderer.visible(flat_view(), instances) == expected);
        const auto edge = draw(instances);
        CHECK(scene.renderer.drawn() == 3);
        check_colour(edge, -0.5F, 0.5F, red);
        // An instance that crosses the edge of the frame is drawn up to it.
        check_colour(edge, 0.97F, 0.8F, red);
        check_colour(edge, 0.9F, 0.8F, background);
        // The instance scaled by four, whose centre is far outside.
        check_colour(edge, 0.95F, -0.5F, green);
        check_colour(edge, 0.8F, -0.5F, background);

        draw({});
        CHECK(scene.renderer.drawn() == 0);

        SUBCASE("in front of the near plane or beyond the far plane as well") {
            auto near = at(0, 0.0F, 0.0F);
            near.transform = glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, -5.5F});
            auto far = at(0, 0.0F, 0.0F);
            far.transform = glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 16.0F});
            const std::vector<ModelRenderer::Instance> deep{near, at(1, 0.0F, 0.0F), far};
            CHECK(scene.renderer.visible(flat_view(), deep) == std::vector<bool>{false, true, false});
            check_colour(draw(deep), 0.0F, 0.0F, green);
            CHECK(scene.renderer.drawn() == 1);
        }
        SUBCASE("by the bounding sphere of the model's current pose") {
            auto pose = scene.renderer.drawable(1).initial_pose();
            pose.skin_matrices.at(1) = shifted(0.5F);
            scene.renderer.set_pose(std::move(pose), 1);
            const std::vector<ModelRenderer::Instance> posed_instances{at(1, 0.9F, 0.5F), at(1, -1.7F, -0.5F)};
            CHECK(scene.renderer.visible(flat_view(), posed_instances) == std::vector<bool>{false, true});
            const auto moved = draw(posed_instances);
            CHECK(scene.renderer.drawn() == 1);
            check_colour(moved, 0.9F, 0.5F, background);
            check_colour(moved, -0.97F, -0.5F, green);
        }
        SUBCASE("but not an instance with its own pose, which is never culled") {
            auto to_the_left = scene.renderer.drawable(1).initial_pose();
            to_the_left.skin_matrices.at(1) = shifted(-2.0F);
            auto own = at(1, 2.5F, 0.0F);
            own.pose = &to_the_left;
            const std::vector<ModelRenderer::Instance> with_its_own{own, at(1, 2.5F, 0.5F)};
            CHECK(scene.renderer.visible(flat_view(), with_its_own) == std::vector<bool>{true, false});
            const auto shown = draw(with_its_own);
            CHECK(scene.renderer.drawn() == 1);
            check_colour(shown, 0.5F, 0.0F, green);
            check_colour(shown, 0.5F, 0.5F, background);
        }
    }
    SUBCASE("many instances of two models, each with its own world transform") {
        constexpr int side = 8;
        const auto centre_of = [](int cell) { return (static_cast<float>(cell) + 0.5F) / side * 2.0F - 1.0F; };
        const auto is_red = [](int row, int column) { return (row + column) % 2 == 0; };
        const auto check_grid = [&](const formats::Image& grid, const auto& colour_of) {
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    check_colour(grid, centre_of(column), centre_of(row), colour_of(row, column));
                }
            }
        };
        std::vector<ModelRenderer::Instance> grid;
        for (int row = 0; row < side; ++row) {
            for (int column = 0; column < side; ++column) {
                grid.push_back(at(is_red(row, column) ? 0 : 1, centre_of(column), centre_of(row), 0.4F));
                // Depth by column, so that the instances of a model are not all at about the same depth.
                grid.back().transform[3][2] = static_cast<float>(column);
            }
        }

        SUBCASE("with the view's lighting") {
            check_grid(draw(grid), [&](int row, int column) { return is_red(row, column) ? red : green; });
            CHECK(scene.renderer.drawn() == grid.size());
        }
        SUBCASE("each with its own lighting") {
            const auto shade = [](int row, int column) { return static_cast<float>(row * side + column + 1) / 64.0F; };
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    // Every third one keeps the view's lighting.
                    if ((row * side + column) % 3 != 0) {
                        grid[static_cast<std::size_t>(row * side + column)].lighting =
                            render::Lighting{{}, glm::vec3(shade(row, column)), {}};
                    }
                }
            }
            check_grid(draw(grid), [&](int row, int column) {
                const bool in_its_own = (row * side + column) % 3 != 0;
                const int lit = in_its_own ? static_cast<int>(std::lround(255.0F * shade(row, column))) : 255;
                return is_red(row, column) ? Rgb{lit, 0, 0} : Rgb{0, lit, 0};
            });
        }
        SUBCASE("each with its own pose") {
            // Every fifth one keeps the model's pose. Of the others, the pose moves those in even columns
            // one row up and those in odd columns two rows up, and nearer than those that keep it.
            const auto rows_up = [](int row, int column) {
                return (row * side + column) % 5 == 0 ? 0 : 1 + column % 2;
            };
            std::vector<model::Pose> poses(grid.size());
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    const auto i = static_cast<std::size_t>(row * side + column);
                    poses[i] = scene.renderer.drawable(grid[i].model).initial_pose();
                    if (const int up = rows_up(row, column); up != 0) {
                        const float in_the_model = static_cast<float>(up) * 2.0F / side / 0.4F;
                        poses[i].skin_matrices.at(1) =
                            model::Matrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, in_the_model, -0.25F, 1};
                        grid[i].pose = &poses[i];
                    }
                }
            }
            check_grid(draw(grid), [&](int row, int column) {
                const int from = row - 1 - column % 2;
                if (from >= 0 && rows_up(from, column) != 0) {
                    return is_red(from, column) ? red : green;
                }
                return rows_up(row, column) == 0 ? (is_red(row, column) ? red : green) : background;
            });
        }
    }
    SUBCASE("instances with their own poses, more than fit in one draw call, before instances of a smaller model") {
        const auto small = scene.renderer.add(square(255, 255, false, 0.1F));
        const Rgb yellow{255, 255, 0};
        constexpr int in_a_row = 6;
        const auto x_of = [](int column) { return (static_cast<float>(column) + 0.5F) / in_a_row * 2.0F - 1.0F; };
        std::vector<ModelRenderer::Instance> instances;
        std::vector<model::Pose> poses(11, scene.renderer.drawable(0).initial_pose());
        for (int i = 0; i < 11; ++i) {
            instances.push_back(at(0, x_of(i % in_a_row), i < in_a_row ? 0.75F : 0.25F, 0.4F));
            instances.back().pose = &poses[static_cast<std::size_t>(i)];
        }
        for (int i = 0; i < 2 * in_a_row; ++i) {
            instances.push_back(at(small, x_of(i % in_a_row), i < in_a_row ? -0.25F : -0.75F));
        }
        const auto seen = draw(instances);
        for (int i = 0; i < 2 * in_a_row; ++i) {
            CAPTURE(i);
            check_colour(seen, x_of(i % in_a_row), i < in_a_row ? 0.75F : 0.25F, i < 11 ? red : background);
            check_colour(seen, x_of(i % in_a_row), i < in_a_row ? -0.25F : -0.75F, yellow);
            // Beside a small instance, where the larger model would reach.
            check_colour(seen, x_of(i % in_a_row) + 0.13F, i < in_a_row ? -0.25F : -0.75F, background);
        }
    }
    SUBCASE("nearer instances occlude farther ones, whatever their order in the list") {
        const auto deep = [&](std::size_t model, float x, float depth) {
            auto copy = at(model, x, 0.0F);
            copy.transform[3][2] = depth;
            return copy;
        };
        // Three that overlap, a red one before a green one before a red one, and beside them the same from behind.
        std::vector<ModelRenderer::Instance> stacked{deep(0, -0.6F, 6.0F), deep(1, -0.5F, 1.0F), deep(0, -0.4F, 0.2F),
                                                     deep(1, 0.4F, 6.0F),  deep(0, 0.5F, 1.0F),  deep(1, 0.6F, 0.2F)};
        for (int turn = 0; turn < 2; ++turn) {
            const auto seen = draw(stacked);
            check_colour(seen, -0.8F, 0.0F, red);
            check_colour(seen, -0.7F, 0.0F, green);
            check_colour(seen, -0.5F, 0.0F, red);
            check_colour(seen, -0.2F, 0.0F, red);
            check_colour(seen, 0.2F, 0.0F, green);
            check_colour(seen, 0.3F, 0.0F, red);
            check_colour(seen, 0.5F, 0.0F, green);
            check_colour(seen, 0.8F, 0.0F, green);
            std::reverse(stacked.begin(), stacked.end());
        }
    }
    SUBCASE("a pose of another model is rejected before anything is drawn") {
        model::Pose of_another = scene.renderer.drawable(0).initial_pose();
        of_another.skin_matrices.push_back(model::identity);
        auto wrong = at(0, 0.0F, 0.0F);
        wrong.pose = &of_another;
        const std::vector<ModelRenderer::Instance> instances{at(1, 0.0F, 0.0F), wrong};
        CHECK_THROWS_AS(scene.renderer.draw(VK_NULL_HANDLE, frame_size, flat_view(), instances), render::RenderError);
    }
    SUBCASE("an instance of a model that is not loaded is rejected before anything is drawn") {
        const std::vector<ModelRenderer::Instance> instances{at(0, 0.0F, 0.0F), at(2, 0.0F, 0.0F)};
        CHECK_THROWS_AS(scene.renderer.draw(VK_NULL_HANDLE, frame_size, flat_view(), instances), render::RenderError);
    }
    SUBCASE("a renderer that is cleared has nothing left to draw") {
        scene.renderer.clear();
        CHECK(scene.renderer.count() == 0);
        check_colour(scene.draw(flat_view()), 0.0F, 0.0F, background);
        CHECK(scene.renderer.add(square(0, 255)) == 0);
        check_colour(draw({at(0, 0.0F, 0.0F)}), 0.0F, 0.0F, green);
    }
}

TEST_CASE("an instance whose world transform mirrors its model shows the same front faces as the model, mirrored") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const std::array<float, 2> in_red{0.25F, 0.5F};
    const Rgb glass_over_the_background{128, 0, 127};
    for (const bool skinned : {false, true}) {
        CAPTURE(skinned);
        // From the top down: a front-facing quad, a back-facing one, and the same two alpha-blended.
        model::Mesh mesh;
        add_quad(mesh, 0.2F, 0.5F, 0.8F, 0.9F, 0.0F, 0);
        add_quad(mesh, 0.2F, 0.05F, 0.8F, 0.4F, 0.0F, 0, false);
        add_quad(mesh, 0.2F, -0.4F, 0.8F, -0.05F, 0.0F, 1, true, in_red, in_red);
        add_quad(mesh, 0.2F, -0.9F, 0.8F, -0.5F, 0.0F, 1, false, in_red, in_red);
        auto drawable = one_mesh({texture("red", 0, image(1, 1, {255, 0, 0, 255})),
                                  texture("glass", TextureTraits::AlphaBlended,
                                          image(2, 1, {255, 0, 0, 128, 0, 255, 0, 128}))}, mesh);
        with_bones(drawable, 1, skinned);
        Scene scene(*graphics);
        scene.renderer.load(std::move(drawable));
        const auto draw = [&scene](const std::vector<ModelRenderer::Instance>& instances) {
            return scene.target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.renderer.draw(commands, extent, flat_view(), instances);
                },
                blue);
        };
        const auto check_side = [&](const formats::Image& drawn, float x, bool there) {
            check_colour(drawn, x, 0.7F, there ? red : background);
            check_colour(drawn, x, 0.22F, background);
            check_colour(drawn, x, -0.22F, there ? glass_over_the_background : background);
            check_colour(drawn, x, -0.7F, background);
        };
        const ModelRenderer::Instance as_stored{0, glm::mat4(1.0F)};
        const ModelRenderer::Instance turned_round{0, glm::scale(glm::mat4(1.0F), {-1.0F, 1.0F, 1.0F})};

        auto drawn = draw({as_stored});
        check_side(drawn, 0.5F, true);
        check_side(drawn, -0.5F, false);
        drawn = draw({turned_round});
        check_side(drawn, 0.5F, false);
        check_side(drawn, -0.5F, true);
        // Instances of both kinds in one frame, in either order.
        drawn = draw({as_stored, turned_round});
        check_side(drawn, 0.5F, true);
        check_side(drawn, -0.5F, true);
        drawn = draw({turned_round, as_stored});
        check_side(drawn, 0.5F, true);
        check_side(drawn, -0.5F, true);
    }
}

TEST_CASE("an object attached to a body is drawn at the body's bone, in the body's world transform and pose") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const auto square = [](std::uint8_t r, std::uint8_t g) {
        model::Mesh mesh;
        add_quad(mesh, -0.1F, -0.1F, 0.1F, 0.1F, 0.0F, 0);
        return one_mesh({texture("paint", 0, image(1, 1, {r, g, 0, 255}))}, mesh);
    };
    // A red body whose hand bone is to its upper right, moves down in a second and back in the next.
    auto body = square(255, 0);
    formats::Gr2Transform beside;
    beside.flags = 1;
    beside.position = {0.5F, 0.25F, 0.0F};
    body.meshes[0].bones = {0};
    body.models = {{"body", {{"root", std::nullopt, {}, model::identity}, {"hand", 0, beside, model::identity}}}};
    model::Animation lowering;
    lowering.duration = 2.0F;
    lowering.tracks = {std::nullopt,
                       formats::Gr2Scene::TransformTrack{
                           "hand",
                           formats::Gr2Scene::Curve{
                               1, {0.0F, 1.0F, 2.0F}, {0.5F, 0.25F, 0, 0.5F, -0.25F, 0, 0.5F, 0.25F, 0}},
                           {},
                           {}}};

    Scene scene(*graphics);
    CHECK(scene.renderer.add(body) == 0);
    CHECK(scene.renderer.add(square(0, 255)) == 1);
    const auto draw = [&scene](const std::vector<ModelRenderer::Instance>& instances) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, flat_view(), instances);
            },
            blue);
    };
    CHECK(scene.renderer.pose(0).bones.size() == 2);
    CHECK(scene.renderer.pose(1).bones.empty());

    ModelRenderer::Instance standing{0, glm::mat4(1.0F)};
    SUBCASE("at the bone's transform in the body's pose") {
        const auto held = scene.renderer.attached(standing, 1, 1, 1.0F);
        CHECK(held.model == 1);
        CHECK(held.pose == nullptr);
        CHECK(held.transform == glm::translate(glm::mat4(1.0F), {0.5F, 0.25F, 0.0F}));
        auto drawn = draw({standing, held});
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.25F, green);
        check_colour(drawn, 0.5F, -0.25F, background);
        CHECK(scene.renderer.attached(standing, 1, 0, 1.0F).transform == glm::mat4(1.0F));

        scene.renderer.set_pose(body.pose(&lowering, 1.0F));
        drawn = draw({standing, scene.renderer.attached(standing, 1, 1, 1.0F)});
        check_colour(drawn, 0.5F, 0.25F, background);
        check_colour(drawn, 0.5F, -0.25F, green);
    }
    SUBCASE("or in the body instance's own pose") {
        const auto lowered = body.pose(&lowering, 1.0F);
        standing.pose = &lowered;
        const auto held = scene.renderer.attached(standing, 1, 1, 1.0F);
        CHECK(held.pose == nullptr);
        const auto drawn = draw({standing, held});
        check_colour(drawn, 0.5F, 0.25F, background);
        check_colour(drawn, 0.5F, -0.25F, green);
    }
    SUBCASE("through the body's world transform, and scaled relative to the body by the factor given") {
        const ModelRenderer::Instance instance{
            0, glm::scale(glm::translate(glm::mat4(1.0F), {-0.3F, 0.1F, 0.0F}), glm::vec3(2.0F))};
        auto drawn = draw({instance, scene.renderer.attached(instance, 1, 1, 0.5F)});
        check_colour(drawn, -0.3F, 0.1F, red);
        check_colour(drawn, 0.7F, 0.6F, green);
        check_colour(drawn, 0.85F, 0.6F, background);
        check_colour(drawn, 0.7F, 0.75F, background);
        drawn = draw({instance, scene.renderer.attached(instance, 1, 1, 1.0F)});
        check_colour(drawn, 0.85F, 0.6F, green);
        check_colour(drawn, 0.7F, 0.75F, green);
    }
    SUBCASE("on the other side of a mirrored body, with its front faces showing") {
        const ModelRenderer::Instance turned_round{0, glm::scale(glm::mat4(1.0F), {-1.0F, 1.0F, 1.0F})};
        const auto held = scene.renderer.attached(turned_round, 1, 1, 1.0F);
        CHECK(glm::determinant(glm::mat3(held.transform)) < 0.0F);
        const auto drawn = draw({turned_round, held});
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, -0.5F, 0.25F, green);
        check_colour(drawn, 0.5F, 0.25F, background);
    }
    SUBCASE("with the body's lighting") {
        render::Lighting dim;
        dim.ambient = glm::vec3(0.5F);
        standing.lighting = dim;
        const auto held = scene.renderer.attached(standing, 1, 1, 1.0F);
        REQUIRE(held.lighting.has_value());
        const auto drawn = draw({standing, held});
        check_colour(drawn, 0.0F, 0.0F, {128, 0, 0});
        check_colour(drawn, 0.5F, 0.25F, {0, 128, 0});
    }
    SUBCASE("and not at a bone that the body does not have, nor on a body that is not loaded") {
        CHECK_THROWS_WITH_AS(scene.renderer.attached(standing, 1, 2, 1.0F), "a bone that the body does not have",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.attached({1, glm::mat4(1.0F)}, 0, 0, 1.0F),
                             "a bone that the body does not have", render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.attached({2, glm::mat4(1.0F)}, 1, 0, 1.0F), "a model that is not loaded",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.pose(2), "a model that is not loaded", render::RenderError);
    }
}

TEST_CASE("the alpha-blended batches of the farther of two instances are drawn first, whichever is listed first") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const auto pane = [](std::uint8_t r, std::uint8_t g) {
        model::Mesh mesh;
        add_quad(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
        return one_mesh({texture("glass", TextureTraits::AlphaBlended, image(1, 1, {r, g, 0, 128}))}, mesh);
    };
    Scene scene(*graphics);
    scene.renderer.add(pane(255, 0));
    scene.renderer.add(pane(0, 255));
    const ModelRenderer::Instance near_red{0, glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 1.0F})};
    const ModelRenderer::Instance far_green{1, glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 3.0F})};
    for (const auto& instances : {std::vector{near_red, far_green}, std::vector{far_green, near_red}}) {
        const auto drawn = scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, flat_view(), instances);
            },
            blue);
        check_colour(drawn, 0.0F, 0.0F, {128, 64, 64});
    }
    // Two instances of the same pane: each has its own triangles in the sorted pass.
    const std::vector twice{far_green, ModelRenderer::Instance{1, glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 2.0F})}};
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, flat_view(), twice); }, blue);
    check_colour(drawn, 0.0F, 0.0F, {0, 191, 64});
}

namespace {

// One white wall covering the whole frame, facing the camera, with the lighting given.
formats::Image draw_lit(Scene& scene, const render::Lighting& lighting,
                        const glm::mat4& placement = glm::mat4(1.0F)) {
    if (scene.renderer.count() == 0) {
        model::Mesh mesh;
        add_quad(mesh, -2.0F, -2.0F, 2.0F, 2.0F, 0.0F, 0);
        scene.renderer.add(one_mesh({texture("chalk", 0, image(1, 1, {255, 255, 255, 255}))}, mesh));
    }
    const ModelRenderer::Instance instance{0, placement, lighting};
    return scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            scene.renderer.draw(commands, extent, flat_view(), std::span(&instance, 1));
        },
        blue);
}

} // namespace

TEST_CASE("a light on a model attenuates linearly to zero at its range and is scaled by the cosine of incidence") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    // One unit in front of the wall, over the centre of the pixel that is read at the origin.
    const glm::vec3 place{to_pixel_centre, -to_pixel_centre, -1.0F};

    SUBCASE("half its intensity is left halfway to its range") {
        const std::vector<render::Light> lights{{place, 2.0F, {1.0F, 0.5F, 0.25F}}};
        const auto drawn = draw_lit(scene, {lights, {}, {}});
        check_colour(drawn, 0.0F, 0.0F, {128, 64, 32});
        // 1.25 away, so three eighths are left, at a cosine of incidence of 0.8.
        check_colour(drawn, 0.75F, 0.0F, {77, 38, 19});
        check_colour(drawn, 0.0F, -0.75F, {77, 38, 19});
        check_colour(drawn, -0.75F, 0.0F, {77, 38, 19});
    }
    SUBCASE("nothing is left beyond its range") {
        const std::vector<render::Light> lights{{place, 1.2F, {1.0F, 1.0F, 1.0F}}};
        const auto drawn = draw_lit(scene, {lights, {}, {}});
        check_colour(drawn, 0.0F, 0.0F, {43, 43, 43});
        check_colour(drawn, 0.75F, 0.0F, {0, 0, 0});
    }
    SUBCASE("a light's position is in world space, whatever the instance's world transform") {
        const std::vector<render::Light> lights{{place, 2.0F, {1.0F, 0.5F, 0.25F}}};
        const auto drawn = draw_lit(scene, {lights, {}, {}}, glm::translate(glm::mat4(1.0F), {0.5F, 0.25F, 0.0F}));
        check_colour(drawn, 0.0F, 0.0F, {128, 64, 32});
        check_colour(drawn, 0.75F, 0.0F, {77, 38, 19});
    }
    SUBCASE("a light behind a surface does not light it") {
        const std::vector<render::Light> lights{{{0.0F, 0.0F, 1.0F}, 4.0F, {1.0F, 1.0F, 1.0F}}};
        check_colour(draw_lit(scene, {lights, {}, {}}), 0.0F, 0.0F, {0, 0, 0});
    }
    SUBCASE("a directional light is unattenuated, and shines from the direction given as its position") {
        const std::vector<render::Light> lights{{{0.0F, 3.0F, -4.0F}, 0.0F, {1.0F, 0.5F, 0.25F}}};
        const auto drawn = draw_lit(scene, {lights, {}, {}});
        check_colour(drawn, 0.0F, 0.0F, {204, 102, 51});
        check_colour(drawn, 0.9F, -0.9F, {204, 102, 51});
    }
}

TEST_CASE("the lights on a model are summed as the game sums them") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto directional_light = [](float brightness, const glm::vec3& towards = straight_at_the_wall) {
        return render::Light{towards, 0.0F, glm::vec3(brightness)};
    };
    const glm::vec3 slanted{0.0F, 0.6F, -0.8F};
    const auto lit_by = [&](const std::vector<render::Light>& lights, const glm::vec3& ambient = glm::vec3(0.0F)) {
        return colour_at(draw_lit(scene, {lights, ambient, {}}), 0.0F, 0.0F);
    };
    const auto check = [](const Rgb& drawn, const Rgb& expected) {
        CAPTURE(drawn[0]);
        CAPTURE(drawn[1]);
        CAPTURE(drawn[2]);
        for (std::size_t i = 0; i < 3; ++i) {
            CHECK(std::abs(drawn[i] - expected[i]) <= slack);
        }
    };

    SUBCASE("a model no light reaches is black") {
        check(lit_by({}), {0, 0, 0});
    }
    SUBCASE("the ambient light is added whatever the surface normal") {
        check(lit_by({}, {0.25F, 0.5F, 0.125F}), {64, 128, 32});
        check(lit_by({directional_light(0.5F)}, {0.25F, 0.5F, 0.125F}), {191, 255, 159});
    }
    SUBCASE("the main light is clamped to full intensity before the cosine of incidence scales it") {
        check(lit_by({directional_light(3.0F, slanted)}), {204, 204, 204});
    }
    SUBCASE("the other lights are clamped only as a sum with the ambient light") {
        check(lit_by({directional_light(0.0F), directional_light(3.0F, slanted)}), {255, 255, 255});
        check(lit_by({directional_light(0.0F), directional_light(0.5F, slanted), directional_light(0.25F, slanted)}),
              {153, 153, 153});
        // The sum of the others is clamped to full intensity, and so is the total.
        check(lit_by({directional_light(0.5F, slanted), directional_light(3.0F), directional_light(3.0F)}),
              {255, 255, 255});
    }
    SUBCASE("a model takes as many lights as it is given") {
        const std::vector<render::Light> seven(7, directional_light(0.125F));
        check(lit_by(seven), {223, 223, 223});
    }
}

TEST_CASE("the main light of a model adds a specular highlight where the surface reflects it towards the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto shine_of = [&](const glm::vec3& towards_main, const glm::vec3& towards_second = straight_at_the_wall) {
        const std::vector<render::Light> lights{{towards_main, 0.0F, glm::vec3(0.0F)},
                                                {towards_second, 0.0F, glm::vec3(0.0F)}};
        return colour_at(draw_lit(scene, {lights, {}, {1.0F, 0.5F, 0.25F}}), 0.0F, 0.0F);
    };
    const auto check = [](const Rgb& drawn, const Rgb& expected) {
        CAPTURE(drawn[0]);
        for (std::size_t i = 0; i < 3; ++i) {
            CHECK(std::abs(drawn[i] - expected[i]) <= slack);
        }
    };
    // The camera looks straight at the wall, so a light straight in front is reflected into it.
    check(shine_of(straight_at_the_wall), {255, 128, 64});
    // The normal's dot product with the vector halfway between this light and the camera is 0.9;
    // that is sharpened to 0.72, then to 0.3168, and squared.
    check(shine_of({0.0F, 0.6F, -0.8F}), {26, 13, 6});
    check(shine_of({0.0F, 0.8F, -0.6F}), {0, 0, 0});
    // Only the main light has a highlight.
    check(shine_of({0.0F, 0.8F, -0.6F}, straight_at_the_wall), {0, 0, 0});
    check(shine_of(straight_at_the_wall, {0.0F, 0.8F, -0.6F}), {255, 128, 64});
}

TEST_CASE("each instance is drawn with its own lighting, and one without any with the view's lighting") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -0.25F, -0.25F, 0.25F, 0.25F, 0.0F, 0);
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({texture("paint", 0, image(1, 1, {200, 100, 50, 255}))}, mesh));
    const auto at = [](float x, float y, std::optional<render::Lighting> lighting) {
        return ModelRenderer::Instance{0, glm::translate(glm::mat4(1.0F), {x, y, 0.0F}), lighting};
    };
    const std::vector<render::Light> dim{{straight_at_the_wall, 0.0F, glm::vec3(0.5F)}};
    const std::vector<render::Light> red_light{{straight_at_the_wall, 0.0F, {1.0F, 0.0F, 0.0F}}};
    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    view.light_direction = straight_at_the_wall;
    const auto draw = [&](const std::vector<ModelRenderer::Instance>& instances) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, view, instances);
            }, blue);
    };

    const auto drawn = draw({at(-0.5F, 0.5F, render::Lighting{dim, {}, {}}), at(0.5F, 0.5F, std::nullopt),
                             at(-0.5F, -0.5F, render::Lighting{red_light, {}, {}}), at(0.5F, -0.5F, render::Lighting{}),
                             at(0.0F, 0.0F, std::nullopt)});
    check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.5F, {150, 75, 38});
    check_colour(drawn, -0.5F, -0.5F, {200, 0, 0});
    check_colour(drawn, 0.5F, -0.5F, {0, 0, 0});
    check_colour(drawn, 0.0F, 0.0F, {150, 75, 38});

    SUBCASE("many more instances and lights than before are accepted in the next frame") {
        std::vector<ModelRenderer::Instance> crowd;
        const std::vector<render::Light> three(3, render::Light{straight_at_the_wall, 0.0F, glm::vec3(0.125F)});
        for (int i = 0; i < 500; ++i) {
            crowd.push_back(at(-0.5F, 0.5F, render::Lighting{three, {}, {}}));
        }
        crowd.push_back(at(0.5F, -0.5F, render::Lighting{red_light, {}, {}}));
        const auto crowded = draw(crowd);
        check_colour(crowded, -0.5F, 0.5F, {75, 38, 19});
        check_colour(crowded, 0.5F, -0.5F, {200, 0, 0});
        check_colour(draw({at(0.0F, 0.0F, render::Lighting{dim, {}, {}})}), 0.0F, 0.0F, {100, 50, 25});
    }
}

TEST_CASE("instances in sunlight each get their own light from the sun, by their bounding sphere and their shade") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -0.25F, -0.25F, 0.25F, 0.25F, 0.0F, 0);
    const auto painted = texture("paint", 0, image(1, 1, {200, 100, 50, 255}));
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({painted}, mesh));
    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    view.light_direction = straight_at_the_wall;
    // An instance's light is in front of the centre of its bounding sphere, one unit plus the
    // sphere's radius away, with a range of four radii.
    const glm::vec3 toward_the_camera{0.0F, 0.0F, -1.0F};
    view.sun = render::Sun{toward_the_camera, toward_the_camera, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F, 0.0F};
    const auto draw = [&](const std::vector<ModelRenderer::Instance>& instances) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, view, instances);
            },
            blue);
    };
    // Over the centre of the pixel that is read at the instance's position.
    const auto at = [](float x, float y, float radius, float shade) {
        ModelRenderer::Instance copy{0, glm::translate(glm::mat4(1.0F), {x, y, 0.0F})};
        copy.sunlit = {{x + to_pixel_centre, y - to_pixel_centre, 0.0F}, radius, shade};
        return copy;
    };

    // Two of four units are left of the first's light, three of eight of the second's, and the
    // third gets half the light of the first.
    const std::vector<ModelRenderer::Instance> copies{at(-0.5F, 0.5F, 1.0F, 1.0F), at(0.5F, 0.5F, 2.0F, 1.0F),
                                                      at(-0.5F, -0.5F, 1.0F, 0.5F), at(0.5F, -0.5F, 1.0F, 0.0F)};
    auto drawn = draw(copies);
    CHECK(scene.renderer.drawn() == 4);
    check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.5F, {125, 63, 31});
    check_colour(drawn, -0.5F, -0.5F, {50, 25, 13});
    check_colour(drawn, 0.5F, -0.5F, {0, 0, 0});

    SUBCASE("the light attenuates from its position, and is scaled by the cosine of incidence") {
        // Half a unit to the side of the sphere's centre.
        auto aside = at(0.0F, 0.0F, 1.0F, 1.0F);
        aside.sunlit->centre.x += 0.5F;
        // 2.0616 units from the light, which leaves 0.4846 of it, at a cosine of incidence of 0.9701.
        check_colour(draw({aside}), 0.0F, 0.0F, {94, 47, 24});
    }
    SUBCASE("the sun's ambient light dims with the shade, and its ambient boost grows with the light") {
        view.sun->colour = glm::vec3(0.0F);
        view.sun->ambient = {0.5F, 0.25F, 0.0F};
        drawn = draw(copies);
        check_colour(drawn, -0.5F, 0.5F, {100, 25, 0});
        check_colour(drawn, -0.5F, -0.5F, {50, 13, 0});
        view.sun->ambient_boost_in_shade = 0.125F;
        view.sun->ambient_boost_by_light = 0.25F;
        drawn = draw(copies);
        check_colour(drawn, -0.5F, 0.5F, {175, 63, 19});
        check_colour(drawn, -0.5F, -0.5F, {100, 38, 13});
        check_colour(drawn, 0.5F, -0.5F, {25, 13, 6});
        // The boost is clamped to 1, and the sum to full intensity.
        view.sun->ambient_boost_in_shade = 3.0F;
        check_colour(draw(copies), 0.5F, -0.5F, {200, 100, 50});
    }
    SUBCASE("the light of a small bounding sphere still has a range of one unit") {
        view.sun->offset = glm::vec3(0.0F);
        check_colour(draw({at(0.0F, 0.0F, 0.125F, 1.0F)}), 0.0F, 0.0F, {175, 88, 44});
    }
    SUBCASE("an instance in sunlight matches one lit explicitly by the light the sun makes for it") {
        view.sun->colour = {1.0F, 0.75F, 0.5F};
        view.sun->ambient = {0.25F, 0.125F, 0.0F};
        view.sun->ambient_boost_in_shade = 0.0625F;
        auto sunlit = at(-0.5F, 0.0F, 1.5F, 0.75F);
        sunlit.sunlit->centre += glm::vec3(0.25F, -0.125F, 0.0F);
        // A unit to the right, and its light as much.
        const std::vector<render::Light> made{
            {sunlit.sunlit->centre + glm::vec3(1.0F, 0.0F, -2.5F), 6.0F, {0.75F, 0.5625F, 0.375F}}};
        ModelRenderer::Instance lit{0, glm::translate(glm::mat4(1.0F), {0.5F, 0.0F, 0.0F})};
        lit.lighting = render::Lighting{made, {0.25F, 0.15625F, 0.0625F}, {}};
        drawn = draw({sunlit, lit});
        for (const auto& [x, y] : {std::pair{-0.5F, 0.0F}, std::pair{-0.7F, 0.2F}, std::pair{-0.3F, -0.2F}}) {
            const auto own = colour_at(drawn, x, y);
            CHECK(own != background);
            check_colour(drawn, x + 1.0F, y, own);
        }
    }
    SUBCASE("an instance with its own lighting keeps it, and one not in sunlight gets the view's lighting") {
        const std::vector<render::Light> red_light{{straight_at_the_wall, 0.0F, {1.0F, 0.0F, 0.0F}}};
        auto with_its_own = at(0.5F, 0.5F, 1.0F, 1.0F);
        with_its_own.lighting = render::Lighting{red_light, {}, {}};
        const ModelRenderer::Instance in_the_view{0, glm::translate(glm::mat4(1.0F), {0.5F, -0.5F, 0.0F})};
        drawn = draw({at(-0.5F, 0.5F, 1.0F, 1.0F), with_its_own, in_the_view, at(-0.5F, -0.5F, 1.0F, 0.5F)});
        check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
        check_colour(drawn, 0.5F, 0.5F, {200, 0, 0});
        check_colour(drawn, 0.5F, -0.5F, {150, 75, 38});
        check_colour(drawn, -0.5F, -0.5F, {50, 25, 13});
    }
    SUBCASE("in a view without a sun every instance gets the view's lighting") {
        view.sun.reset();
        drawn = draw(copies);
        for (const auto& [x, y] : {std::pair{-0.5F, 0.5F}, std::pair{0.5F, 0.5F}, std::pair{0.5F, -0.5F}}) {
            check_colour(drawn, x, y, {150, 75, 38});
        }
    }
    SUBCASE("many instances in sunlight are each drawn with their own light") {
        std::vector<ModelRenderer::Instance> crowd;
        for (int i = 0; i < 2000; ++i) {
            crowd.push_back(at(-0.5F, 0.5F, 1.0F, 0.25F));
        }
        crowd.push_back(at(0.5F, 0.5F, 2.0F, 1.0F));
        crowd.push_back(at(0.5F, -0.5F, 1.0F, 1.0F));
        drawn = draw(crowd);
        CHECK(scene.renderer.drawn() == 2002);
        check_colour(drawn, -0.5F, 0.5F, {25, 13, 6});
        check_colour(drawn, 0.5F, 0.5F, {125, 63, 31});
        check_colour(drawn, 0.5F, -0.5F, {100, 50, 25});
    }
    SUBCASE("a skinned mesh, an instance with its own pose and an alpha-blended mesh are lit by it as well") {
        auto skinned = one_mesh({painted}, mesh);
        with_bones(skinned, 2, true);
        auto rigid = one_mesh({painted}, mesh);
        with_bones(rigid, 2, false);
        const auto moved_right = [&](const model::Drawable& drawable) {
            auto pose = drawable.initial_pose();
            for (auto& matrix : pose.skin_matrices) {
                matrix = shifted(1.0F);
            }
            return pose;
        };
        const auto rigid_pose = moved_right(rigid);
        const auto pane = texture("glass", TextureTraits::AlphaBlended, image(1, 1, {200, 100, 50, 255}));
        const auto glass = one_mesh({pane}, mesh);
        const auto of = [&](std::size_t model, float x, float y, float radius, float shade) {
            auto copy = at(x, y, radius, shade);
            copy.model = model;
            return copy;
        };
        const auto skinned_model = scene.renderer.add(skinned);
        const auto rigid_model = scene.renderer.add(rigid);
        const auto glass_model = scene.renderer.add(glass);

        // The instance with its own pose is placed one unit to the left of where the pose draws it.
        auto posed = of(rigid_model, -0.5F, -0.5F, 1.0F, 0.5F);
        posed.transform = glm::translate(glm::mat4(1.0F), {-1.5F, -0.5F, 0.0F});
        posed.pose = &rigid_pose;
        // One more instance in that pose, which is not in sunlight.
        ModelRenderer::Instance out_of_the_sun{rigid_model, glm::translate(glm::mat4(1.0F), {-1.0F, 0.75F, 0.0F})};
        out_of_the_sun.pose = &rigid_pose;
        drawn = draw({of(skinned_model, -0.5F, 0.5F, 1.0F, 1.0F), of(skinned_model, 0.5F, 0.5F, 2.0F, 0.5F),
                      posed, of(glass_model, 0.5F, -0.5F, 2.0F, 0.5F), of(glass_model, 0.0F, 0.0F, 1.0F, 1.0F),
                      out_of_the_sun});
        check_colour(drawn, 0.0F, 0.75F, {150, 75, 38});
        check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
        check_colour(drawn, 0.5F, 0.5F, {63, 31, 16});
        check_colour(drawn, -0.5F, -0.5F, {50, 25, 13});
        check_colour(drawn, 0.5F, -0.5F, {63, 31, 16});
        check_colour(drawn, 0.0F, 0.0F, {100, 50, 25});
    }
}

TEST_CASE("an instance in sunlight is lit by what lights it besides the sun as well") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_quad(mesh, -0.25F, -0.25F, 0.25F, 0.25F, 0.0F, 0);
    const auto painted = texture("paint", 0, image(1, 1, {200, 100, 50, 255}));
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({painted}, mesh));
    auto view = flat_view();
    const glm::vec3 toward_the_camera{0.0F, 0.0F, -1.0F};
    view.sun = render::Sun{toward_the_camera, toward_the_camera, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F, 0.0F};
    const auto draw = [&](const std::vector<ModelRenderer::Instance>& instances) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, view, instances);
            },
            blue);
    };
    // Half of the sun's light reaches each.
    const auto at = [](float x, float y, std::size_t model = 0) {
        ModelRenderer::Instance copy{model, glm::translate(glm::mat4(1.0F), {x, y, 0.0F})};
        copy.sunlit = {{x + to_pixel_centre, y - to_pixel_centre, 0.0F}, 1.0F, 1.0F};
        return copy;
    };

    const std::vector<render::Light> a_light{{straight_at_the_wall, 0.0F, {0.3F, 0.3F, 0.1F}}};
    const render::Lighting beside{a_light, {0.1F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F}};
    auto lit = at(-0.5F, 0.5F);
    lit.sunlit->beside = &beside;
    // The light and the ambient light are added to the sun's, and there is no specular highlight.
    auto drawn = draw({lit, at(0.5F, 0.5F)});
    CHECK(scene.renderer.drawn() == 2);
    check_colour(drawn, -0.5F, 0.5F, {180, 80, 30});
    check_colour(drawn, 0.5F, 0.5F, {100, 50, 25});

    // Draws one instance lit by the sun with its additions, and again with `all_of_it` as its own lighting. Both must
    // look the same.
    const auto check_same = [&](const ModelRenderer::Instance& in_the_sun, const render::Lighting& all_of_it) {
        auto with_its_own = in_the_sun;
        with_its_own.sunlit.reset();
        with_its_own.lighting = all_of_it;
        const auto by_the_sun = draw({in_the_sun});
        const auto by_its_own = draw({with_its_own});
        const glm::vec2 centre(in_the_sun.transform[3]);
        for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{-0.2F, 0.2F}, std::pair{0.2F, -0.2F}}) {
            const auto colour = colour_at(by_the_sun, centre.x + x, centre.y + y);
            CHECK(colour != background);
            check_colour(by_its_own, centre.x + x, centre.y + y, colour);
        }
        return colour_at(by_the_sun, centre.x, centre.y);
    };
    // The light that the sun makes for an instance, and its ambient light.
    const auto sun_of = [&](const ModelRenderer::Instance& instance) {
        const auto& sunlit = *instance.sunlit;
        return render::Light{sunlit.centre + toward_the_camera * (sunlit.radius + 1.0F), 4.0F * sunlit.radius,
                             view.sun->colour * sunlit.shade};
    };
    const auto ambient_of = [&](const ModelRenderer::Instance& instance) {
        const float shade = instance.sunlit->shade;
        return view.sun->ambient * shade +
               std::clamp(view.sun->ambient_boost_in_shade + view.sun->ambient_boost_by_light * shade, 0.0F, 1.0F);
    };
    view.sun->colour = {1.5F, 0.75F, 0.5F};
    view.sun->ambient = {0.2F, 0.1F, 0.0F};
    view.sun->ambient_boost_in_shade = 0.0625F;
    auto among = at(0.25F, -0.25F);
    among.sunlit->radius = 1.5F;
    among.sunlit->shade = 0.75F;
    // One light near the instance and to its side, brighter than a surface can show, and a dim one from afar.
    const std::vector<render::Light> two{
        {among.sunlit->centre + glm::vec3(0.6F, 0.2F, -1.0F), 3.0F, {0.4F, 0.8F, 1.6F}},
        {glm::normalize(glm::vec3(0.3F, 0.0F, -0.954F)), 0.0F, {0.1F, 0.2F, 0.05F}}};
    const render::Lighting both{two, {0.05F, 0.1F, 0.15F}, {0.3F, 0.2F, 0.1F}};
    among.sunlit->beside = &both;

    SUBCASE("the sun is the main light, and the lights beside it are summed with the ambient light") {
        const std::vector<render::Light> all{sun_of(among), two[0], two[1]};
        check_same(among, {all, ambient_of(among) + both.ambient, glm::vec3(0.0F)});
    }
    SUBCASE("or the first of them is the main light, with its specular highlight, and the sun is summed with the "
            "rest") {
        among.sunlit->beside_is_main = true;
        const std::vector<render::Light> all{two[0], sun_of(among), two[1]};
        const auto with_highlight = check_same(among, {all, ambient_of(among) + both.ambient, both.specular});

        auto dull = both;
        dull.specular = glm::vec3(0.0F);
        among.sunlit->beside = &dull;
        const auto without = check_same(among, {all, ambient_of(among) + both.ambient, glm::vec3(0.0F)});
        CHECK(with_highlight[0] > without[0] + 10);
    }
    SUBCASE("the sum of what is not the main light is limited to full intensity, and so is the whole") {
        const std::vector<render::Light> glaring{{straight_at_the_wall, 0.0F, {3.0F, 0.75F, 0.25F}}};
        const render::Lighting much{glaring, {}, {}};
        lit.sunlit->beside = &much;
        // Of blue, a quarter from the sun, a sixteenth of ambient light and a quarter from the light.
        check_colour(draw({lit}), -0.5F, 0.5F, {200, 100, 28});
    }
    SUBCASE("a skinned mesh, an instance with its own pose and an alpha-blended mesh are lit by it as well") {
        auto skinned = one_mesh({painted}, mesh);
        with_bones(skinned, 2, true);
        auto rigid = one_mesh({painted}, mesh);
        with_bones(rigid, 2, false);
        const auto pane = texture("glass", TextureTraits::AlphaBlended, image(1, 1, {200, 100, 50, 255}));
        const auto skinned_model = scene.renderer.add(skinned);
        const auto rigid_model = scene.renderer.add(rigid);
        const auto glass_model = scene.renderer.add(one_mesh({pane}, mesh));
        const auto own_pose = rigid.initial_pose();
        among.sunlit->beside_is_main = true;
        const std::vector<render::Light> all{two[0], sun_of(among), two[1]};
        const render::Lighting all_of_it{all, ambient_of(among) + both.ambient, both.specular};
        const auto usual = check_same(among, all_of_it);
        for (const auto model : {skinned_model, rigid_model, glass_model}) {
            CAPTURE(model);
            among.model = model;
            among.pose = model == rigid_model ? &own_pose : nullptr;
            CHECK(check_same(among, all_of_it) == usual);
        }
    }
    SUBCASE("among many instances in sunlight each has the lights that are beside it, and the others none") {
        view.sun->colour = glm::vec3(1.0F);
        view.sun->ambient = glm::vec3(0.0F);
        view.sun->ambient_boost_in_shade = 0.0F;
        const std::vector<render::Light> a_red_light{{straight_at_the_wall, 0.0F, {0.5F, 0.0F, 0.0F}}};
        const render::Lighting red_beside{a_red_light, {}, {}};
        std::vector<ModelRenderer::Instance> crowd;
        for (int i = 0; i < 500; ++i) {
            crowd.push_back(at(0.5F, 0.5F));
        }
        crowd.push_back(lit);
        auto in_red = at(-0.5F, -0.5F);
        in_red.sunlit->beside = &red_beside;
        crowd.push_back(in_red);
        for (int i = 0; i < 500; ++i) {
            crowd.push_back(at(0.5F, -0.5F));
        }
        drawn = draw(crowd);
        CHECK(scene.renderer.drawn() == 1002);
        check_colour(drawn, 0.5F, 0.5F, {100, 50, 25});
        check_colour(drawn, -0.5F, 0.5F, {180, 80, 30});
        check_colour(drawn, -0.5F, -0.5F, {200, 50, 25});
        check_colour(drawn, 0.5F, -0.5F, {100, 50, 25});
    }
    SUBCASE("in a view without a sun what is beside it lights nothing") {
        view.sun.reset();
        view.ambient = glm::vec3(0.5F);
        check_colour(draw({lit}), -0.5F, 0.5F, {100, 50, 25});
    }
}
