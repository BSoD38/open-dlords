#include "mip_levels.h"
#include "odl/level/fog.h"
#include "odl/level/moving_light.h"
#include "odl/level/water.h"
#include "odl/render/device.h"
#include "odl/render/level_renderer.h"
#include "odl/render/model_renderer.h"
#include "odl/render/targets.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

using namespace odl;
using data::TextureTraits;
using render::ModelRenderer;
using Source = model::Texture::Source;

// Mesa's drivers keep a little memory that they take once, or on threads of their own. They are
// unloaded before the leak check of a sanitizer build runs, which then cannot see that the
// memory was still in use. Nothing here starts a thread.
extern "C" const char* __lsan_default_suppressions() {
    return "leak:pthread_once\nleak:asan_thread_start\n";
}

namespace {

constexpr VkExtent2D frame_size{64, 64};
constexpr render::Colour blue{0.0F, 0.0F, 1.0F, 1.0F};
constexpr int slack = 2;

using Rgb = std::array<int, 3>;

// The device named by ODL_RENDER_TEST_DEVICE, or the one the renderer would choose. None on a
// machine without Vulkan, where these tests have nothing to check.
const render::Device* device() {
    static const std::unique_ptr<render::Device> made = [] {
        render::DeviceOptions options;
        options.validate = true;
        if (const char* name = std::getenv("ODL_RENDER_TEST_DEVICE"); name != nullptr) {
            options.device_name = name;
        }
        try {
            auto graphics = std::make_unique<render::Device>(options);
            if (!graphics->validating()) {
                MESSAGE("no validation layer, so the calls to Vulkan go unchecked");
            }
            return graphics;
        } catch (const render::RenderError& error) {
            MESSAGE("no graphics device, so nothing is drawn: " << error.what());
            return std::unique_ptr<render::Device>();
        }
    }();
    return made.get();
}

formats::Picture picture(std::uint32_t width, std::uint32_t height, std::initializer_list<std::uint8_t> rgba) {
    formats::Picture made{width, height, true, {}};
    for (const auto value : rgba) {
        made.rgba.push_back(std::byte{value});
    }
    return made;
}

model::Texture texture(std::string name, std::uint8_t flags, formats::Picture pixels, Source source = Source::File) {
    return {std::move(name), source, TextureTraits{flags, 0, 0}, std::move(pixels)};
}

// A rectangle facing the camera at depth z, as one batch. Its texture coordinates run from
// `from` at the upper left to `to` at the lower right.
void add_rectangle(model::Mesh& mesh, float left, float bottom, float right, float top, float z,
                   std::optional<std::size_t> texture_index, bool clockwise = true, std::array<float, 2> from = {0, 0},
                   std::array<float, 2> to = {1, 1}) {
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    const formats::Vec3 towards_camera{0, 0, -1};
    mesh.vertices.push_back({{left, bottom, z}, towards_camera, {from[0], to[1]}});
    mesh.vertices.push_back({{left, top, z}, towards_camera, {from[0], from[1]}});
    mesh.vertices.push_back({{right, top, z}, towards_camera, {to[0], from[1]}});
    mesh.vertices.push_back({{right, bottom, z}, towards_camera, {to[0], to[1]}});
    const auto first_index = static_cast<std::uint32_t>(mesh.indices.size());
    for (const std::uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) {
        mesh.indices.push_back(first + corner);
    }
    if (!clockwise) {
        std::swap(mesh.indices[first_index + 1], mesh.indices[first_index + 2]);
        std::swap(mesh.indices[first_index + 4], mesh.indices[first_index + 5]);
    }
    mesh.batches.push_back({first_index, 6, texture_index});
}

// Looks along +z from in front of the origin, x to the right and y up, with one unit from the
// middle of the picture to each edge and no perspective.
render::View flat_view() {
    render::View view;
    view.eye = {0.0F, 0.0F, -5.0F};
    view.camera = glm::lookAtLH(view.eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    view.projection = glm::orthoLH_ZO(-1.0F, 1.0F, -1.0F, 1.0F, 0.1F, 20.0F);
    view.projection[1][1] = -view.projection[1][1];
    view.light_colour = glm::vec3(0.0F);
    view.ambient = glm::vec3(1.0F);
    return view;
}

Rgb colour_at(const formats::Picture& drawn, float x, float y) {
    const auto column = static_cast<std::size_t>((x + 1.0F) / 2.0F * static_cast<float>(drawn.width));
    const auto row = static_cast<std::size_t>((1.0F - y) / 2.0F * static_cast<float>(drawn.height));
    const std::size_t at = (row * drawn.width + column) * 4;
    return {std::to_integer<int>(drawn.rgba[at]), std::to_integer<int>(drawn.rgba[at + 1]),
            std::to_integer<int>(drawn.rgba[at + 2])};
}

void check_colour(const formats::Picture& drawn, float x, float y, const Rgb& expected) {
    CAPTURE(x);
    CAPTURE(y);
    const auto colour = colour_at(drawn, x, y);
    CAPTURE(colour[0]);
    CAPTURE(colour[1]);
    CAPTURE(colour[2]);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(std::abs(colour[i] - expected[i]) <= slack);
    }
}

constexpr Rgb background{0, 0, 255};
constexpr Rgb white{255, 255, 255};
constexpr Rgb red{255, 0, 0};
constexpr Rgb green{0, 255, 0};

struct Scene {
    explicit Scene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {}
    ~Scene() { CHECK(device_.complaints() == 0); }

    formats::Picture draw(const render::View& view) {
        return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, view); },
                             blue);
    }
    formats::Picture draw(model::Drawable drawable, const render::View& view = flat_view()) {
        renderer.load(std::move(drawable));
        return draw(view);
    }

    render::PictureTarget target;
    ModelRenderer renderer;

private:
    const render::Device& device_;
};

model::Drawable one_mesh(std::vector<model::Texture> textures, model::Mesh mesh) {
    model::Drawable drawable;
    drawable.textures = std::move(textures);
    drawable.meshes.push_back(std::move(mesh));
    return drawable;
}

using LevelTexture = std::vector<formats::Picture>;

formats::Picture plain(std::uint32_t side, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    formats::Picture made{side, side, false, {}};
    for (std::uint32_t i = 0; i < side * side; ++i) {
        made.rgba.insert(made.rgba.end(), {std::byte{r}, std::byte{g}, std::byte{b}, std::byte{255}});
    }
    return made;
}

// A wall facing the camera at depth z, as one batch, its triangles turning clockwise unless it
// is turned away. Its texture coordinates run from 0 at the upper left to `repeats` at the lower
// right. It is in full light: a level without a lightmap gets a white one.
void add_wall(level::LevelMesh& mesh, float left, float bottom, float right, float top, float z, std::uint32_t texture,
              float repeats = 1.0F, bool turned_away = false) {
    if (mesh.lightmap.rgba.empty()) {
        mesh.lightmap = plain(2, 255, 255, 255);
    }
    const std::array<float, 2> in_the_light{1.0F, 1.0F};
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({{left, bottom, z}, {0, repeats}, in_the_light});
    mesh.vertices.push_back({{left, top, z}, {0, 0}, in_the_light});
    mesh.vertices.push_back({{right, top, z}, {repeats, 0}, in_the_light});
    mesh.vertices.push_back({{right, bottom, z}, {repeats, repeats}, in_the_light});
    const auto first_index = static_cast<std::uint32_t>(mesh.indices.size());
    for (const std::uint32_t corner : turned_away ? std::array{0U, 2U, 1U, 0U, 3U, 2U} : std::array{0U, 1U, 2U, 0U, 2U, 3U}) {
        mesh.indices.push_back(first + corner);
    }
    mesh.batches.push_back({0, texture, first_index, 6});
}

// Lays the wall added last on its level's lightmap: its upper left corner at `from` and its
// lower right one at `to`, both in texels.
void lay_on_lightmap(level::LevelMesh& mesh, std::array<float, 2> from, std::array<float, 2> to) {
    const auto corners = std::span(mesh.vertices).last(4);
    corners[0].lightmap_coordinates = {from[0], to[1]};
    corners[1].lightmap_coordinates = from;
    corners[2].lightmap_coordinates = {to[0], from[1]};
    corners[3].lightmap_coordinates = to;
}

// Water facing the camera at depth z, after the walls of its level, in full light. All of it has
// one place in the wave picture.
void add_water(level::LevelMesh& mesh, float left, float bottom, float right, float top, float z,
               std::array<float, 2> in_the_waves = {0.5F, 0.5F}, bool turned_away = false) {
    if (mesh.lightmap.rgba.empty()) {
        mesh.lightmap = plain(2, 255, 255, 255);
    }
    const std::array<float, 2> in_the_light{1.0F, 1.0F};
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({{left, bottom, z}, in_the_waves, in_the_light});
    mesh.vertices.push_back({{left, top, z}, in_the_waves, in_the_light});
    mesh.vertices.push_back({{right, top, z}, in_the_waves, in_the_light});
    mesh.vertices.push_back({{right, bottom, z}, in_the_waves, in_the_light});
    if (mesh.water_index_count == 0) {
        mesh.first_water_index = static_cast<std::uint32_t>(mesh.indices.size());
    }
    const auto corners = turned_away ? std::array{0U, 2U, 1U, 0U, 3U, 2U} : std::array{0U, 1U, 2U, 0U, 2U, 3U};
    for (const std::uint32_t corner : corners) {
        mesh.indices.push_back(first + corner);
    }
    mesh.water_index_count += 6;
}

const level::WavePicture level_waves{1, 1, {0, 0}};

level::WavePicture waves_of_one_slope(std::int8_t to_the_right, std::int8_t downwards) {
    return {1, 1, {to_the_right, downwards}};
}

// So far away that the way to it is the same from everywhere in the picture.
glm::vec3 far_towards(glm::vec3 direction) {
    return glm::normalize(direction) * 1.0e6F;
}

struct LevelScene {
    explicit LevelScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {}
    ~LevelScene() { CHECK(device_.complaints() == 0); }

    // The walls, then the water as it is seen from `eye`.
    formats::Picture draw_with_water(const glm::vec3& eye, const level::WaterMotion& motion = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, to_clip, model_places);
                renderer.draw_water(commands, extent, to_clip, eye, motion);
            },
            blue);
    }

    formats::Picture draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, to_clip, model_places); },
            blue);
    }
    formats::Picture draw(const level::LevelMesh& mesh, const std::vector<LevelTexture>& textures) {
        renderer.load(mesh, textures);
        return draw();
    }

    render::PictureTarget target;
    render::LevelRenderer renderer;
    std::vector<glm::mat4> model_places;
    glm::mat4 to_clip = flat_view().projection * flat_view().camera;

private:
    const render::Device& device_;
};

// Two pixels of each, so that a point well inside a half has one colour whatever the filter.
const formats::Picture red_and_green =
    picture(4, 1, {255, 0, 0, 255, 255, 0, 0, 255, 0, 255, 0, 255, 0, 255, 0, 255});

} // namespace

TEST_CASE("mip_levels halves a picture down to one pixel") {
    const auto levels = render::mip_levels(picture(4, 2, {0,   0,  0, 255, 100, 10, 0, 255, 40, 0, 0, 0,   40, 0, 0, 0,
                                                          200, 20, 1, 255, 100, 10, 2, 255, 40, 0, 0, 255, 41, 0, 0, 255}));
    REQUIRE(levels.size() == 3);
    CHECK(levels[0].width == 4);
    CHECK(levels[1] == picture(2, 1, {100, 10, 1, 255, 40, 0, 0, 128}));
    CHECK(levels[2] == picture(1, 1, {70, 5, 1, 192}));

    const auto uneven = render::mip_levels(picture(1, 3, {10, 0, 0, 255, 20, 0, 0, 255, 90, 0, 0, 255}));
    REQUIRE(uneven.size() == 2);
    CHECK(uneven[1].width == 1);
    CHECK(uneven[1].height == 1);
    CHECK(render::mip_levels(picture(1, 1, {1, 2, 3, 4})).size() == 1);
}

TEST_CASE("the game's axes: models stand up, and what is higher is drawn higher") {
    const auto upright = ModelRenderer::upright();
    const auto turned = upright * glm::vec4(1.0F, 2.0F, 3.0F, 1.0F);
    CHECK(turned.x == doctest::Approx(1.0F));
    CHECK(turned.y == doctest::Approx(3.0F));
    CHECK(turned.z == doctest::Approx(-2.0F).epsilon(1e-5));

    const auto projection = ModelRenderer::perspective(1.0F, 2.0F, 1.0F, 100.0F);
    const auto above_and_right = projection * glm::vec4(1.0F, 1.0F, 10.0F, 1.0F);
    CHECK(above_and_right.x > 0.0F);
    CHECK(above_and_right.y < 0.0F);
    const auto nearest = projection * glm::vec4(0.0F, 0.0F, 1.0F, 1.0F);
    const auto farthest = projection * glm::vec4(0.0F, 0.0F, 100.0F, 1.0F);
    CHECK(nearest.z / nearest.w == doctest::Approx(0.0F));
    CHECK(farthest.z / farthest.w == doctest::Approx(1.0F));
}

TEST_CASE("a frame without a model is the background") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto empty = scene.draw(flat_view());
    CHECK(empty.width == frame_size.width);
    CHECK(empty.height == frame_size.height);
    REQUIRE(empty.rgba.size() == frame_size.width * frame_size.height * 4);
    check_colour(empty, 0.0F, 0.0F, background);
    CHECK(empty.rgba[3] == std::byte{255});
    check_colour(scene.draw(model::Drawable{}), -0.9F, 0.9F, background);
}

TEST_CASE("faces that turn clockwise on the screen are drawn, the others only when two-sided") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, 0.2F, 0.2F, 0.8F, 0.8F, 0.0F, std::nullopt, true);
    add_rectangle(mesh, -0.8F, 0.2F, -0.2F, 0.8F, 0.0F, std::nullopt, false);
    add_rectangle(mesh, -0.8F, -0.8F, -0.2F, -0.2F, 0.0F, 0, false);
    add_rectangle(mesh, 0.2F, -0.8F, 0.8F, -0.2F, 0.0F, 0, true);
    Scene scene(*graphics);

    SUBCASE("without perspective") {
        const auto drawn = scene.draw(
            one_mesh({texture("cape", TextureTraits::TwoSided, picture(1, 1, {255, 0, 0, 255}))}, mesh));
        check_colour(drawn, 0.5F, 0.5F, white);
        check_colour(drawn, -0.5F, 0.5F, background);
        check_colour(drawn, -0.5F, -0.5F, red);
        check_colour(drawn, 0.5F, -0.5F, red);
        check_colour(drawn, 0.0F, 0.0F, background);
    }
    SUBCASE("with the viewer's perspective") {
        auto view = flat_view();
        view.eye = {0.0F, 0.0F, -2.0F};
        view.camera = glm::lookAtLH(view.eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
        // One unit to each edge at the distance of the model.
        view.projection = ModelRenderer::perspective(2.0F * std::atan(0.5F), 1.0F, 0.1F, 20.0F);
        const auto drawn = scene.draw(
            one_mesh({texture("cape", TextureTraits::TwoSided, picture(1, 1, {255, 0, 0, 255}))}, mesh), view);
        check_colour(drawn, 0.5F, 0.5F, white);
        check_colour(drawn, -0.5F, 0.5F, background);
        check_colour(drawn, -0.5F, -0.5F, red);
        check_colour(drawn, 0.5F, -0.5F, red);
    }
}

TEST_CASE("a texture lies on a face with its first row at the top") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    // Red and green above white and black, each two pixels wide and high.
    formats::Picture quarters{4, 4, false, {}};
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

TEST_CASE("the nearer of two faces hides the other, whichever is drawn first") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, 0);
    add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 2.0F, std::nullopt);
    add_rectangle(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0);
    Scene scene(*graphics);
    const auto drawn = scene.draw(one_mesh({texture("red", 0, picture(1, 1, {255, 0, 0, 255}))}, mesh));
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, red);
}

TEST_CASE("only the textures named for it are drawn by their alpha") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Four pixels side by side: red of alpha 0, 39, 40 and 128.
    const auto steps = picture(4, 1, {255, 0, 0, 0, 255, 0, 0, 39, 255, 0, 0, 40, 255, 0, 0, 128});
    const auto strip = [](std::size_t texture_index) {
        model::Mesh mesh;
        for (int i = 0; i < 4; ++i) {
            const float left = -1.0F + 0.5F * static_cast<float>(i);
            const float u = (static_cast<float>(i) + 0.5F) / 4.0F;
            add_rectangle(mesh, left, -1.0F, left + 0.5F, 1.0F, 0.0F, texture_index, true, {u, 0.5F}, {u, 0.5F});
        }
        return mesh;
    };
    Scene scene(*graphics);

    SUBCASE("a plain texture covers whatever its alpha") {
        const auto drawn = scene.draw(one_mesh({texture("plain", 0, steps)}, strip(0)));
        for (const float x : {-0.75F, -0.25F, 0.25F, 0.75F}) {
            check_colour(drawn, x, 0.0F, red);
        }
    }
    SUBCASE("a masked texture leaves out the pixels of an alpha below 40 of 255 and covers with the rest") {
        const auto drawn = scene.draw(one_mesh({texture("masked", TextureTraits::Masked, steps)}, strip(0)));
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, -0.25F, 0.0F, background);
        check_colour(drawn, 0.25F, 0.0F, red);
        check_colour(drawn, 0.75F, 0.0F, red);
    }
    SUBCASE("a blended texture is mixed with what is behind it by its alpha, and left out only at none") {
        const auto drawn = scene.draw(one_mesh({texture("blended", TextureTraits::Blended, steps)}, strip(0)));
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, -0.25F, 0.0F, {39, 0, 216});
        check_colour(drawn, 0.25F, 0.0F, {40, 0, 215});
        check_colour(drawn, 0.75F, 0.0F, {128, 0, 127});
    }
    SUBCASE("a file's picture without alpha is drawn whole, or not at all when asked") {
        auto opaque = picture(1, 1, {255, 0, 0, 255});
        opaque.has_alpha = false;
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
        add_rectangle(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.0F, 1);
        const auto drawable = one_mesh({texture("masked", TextureTraits::Masked, opaque),
                                        texture("blended", TextureTraits::Blended, opaque)}, mesh);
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

TEST_CASE("blended faces are drawn after the others and do not hide what is behind them") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Red on the left and green on the right, both of alpha 128.
    const auto halves = picture(2, 1, {255, 0, 0, 128, 0, 255, 0, 128});
    const std::array<float, 2> in_red{0.25F, 0.5F};
    const std::array<float, 2> in_green{0.75F, 0.5F};
    Scene scene(*graphics);

    SUBCASE("a face in front of a blended one hides it, and one behind shows through") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 2.0F, 0, true, in_red, in_red);
        add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 1.0F, std::nullopt);
        add_rectangle(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 3.0F, std::nullopt);
        const auto drawn = scene.draw(one_mesh({texture("glass", TextureTraits::Blended, halves)}, mesh));
        check_colour(drawn, -0.5F, 0.0F, white);
        check_colour(drawn, 0.5F, 0.0F, {255, 127, 127});
    }
    SUBCASE("the triangles of a batch go nearest first, as the game sorts them") {
        model::Mesh mesh;
        mesh.vertices = {{{-1, -1, 3}, {0, 0, -1}, in_green}, {{-1, 1, 3}, {0, 0, -1}, in_green},
                         {{1, 1, 3}, {0, 0, -1}, in_green},   {{-1, -1, 1}, {0, 0, -1}, in_red},
                         {{-1, 1, 1}, {0, 0, -1}, in_red},    {{1, 1, 1}, {0, 0, -1}, in_red}};
        mesh.indices = {0, 1, 2, 3, 4, 5};
        mesh.batches = {{0, 6, 0}};
        scene.renderer.load(one_mesh({texture("glass", TextureTraits::Blended, halves)}, mesh));
        // The far green goes over the near red.
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, {64, 128, 64});
        scene.renderer.triangle_order = ModelRenderer::TriangleOrder::FarthestFirst;
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, {128, 64, 64});
    }
    SUBCASE("the batches of the farther model go first") {
        model::Drawable drawable;
        drawable.textures = {texture("glass", TextureTraits::Blended, halves)};
        model::Mesh near_mesh;
        near_mesh.model = 0;
        add_rectangle(near_mesh, -1.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0, true, in_red, in_red);
        model::Mesh far_mesh;
        far_mesh.model = 1;
        add_rectangle(far_mesh, -1.0F, -1.0F, 1.0F, 1.0F, 3.0F, 0, true, in_green, in_green);
        drawable.meshes = {near_mesh, far_mesh};
        check_colour(scene.draw(drawable), 0.0F, 0.0F, {128, 64, 64});
        std::swap(drawable.meshes[0], drawable.meshes[1]);
        check_colour(scene.draw(drawable), 0.0F, 0.0F, {128, 64, 64});
    }
}

TEST_CASE("an unlit texture keeps its brightness and the others take the light") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
    add_rectangle(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.0F, 1);
    Scene scene(*graphics);
    scene.renderer.load(one_mesh({texture("lit", 0, picture(1, 1, {200, 100, 50, 255})),
                                  texture("unlit", TextureTraits::Unlit, picture(1, 1, {200, 100, 50, 255}))}, mesh));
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

TEST_CASE("a scrolling texture moves the coordinates of its whole mesh") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, -1.0F, 0.0F, 1.0F, 1.0F, 0.0F, 0);
    add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 0.0F, 0.0F, 1);
    auto moving = texture("moving", 0, red_and_green);
    moving.traits.scroll_u = 5;
    auto drawable = one_mesh({moving, texture("carried along", 0, red_and_green)}, mesh);
    Scene scene(*graphics);

    SUBCASE("one texture a second for five units, in frames of a tenth of a second at most") {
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
        // A tenth of a texture on: just inside the green half, where thirty whole textures would not be.
        check_colour(scene.draw(flat_view()), 0.1F, 0.5F, green);
        check_colour(scene.draw(flat_view()), -0.9F, 0.5F, red);
    }
    SUBCASE("a mesh that follows several bones does not scroll") {
        drawable.meshes[0].rigid = false;
        scene.renderer.load(drawable);
        for (int frame = 0; frame < 5; ++frame) {
            scene.renderer.advance(0.1F);
        }
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, red);
    }
    SUBCASE("loading a model starts it afresh") {
        scene.renderer.load(drawable);
        for (int frame = 0; frame < 5; ++frame) {
            scene.renderer.advance(0.1F);
        }
        scene.renderer.load(drawable);
        check_colour(scene.draw(flat_view()), -0.5F, 0.5F, red);
    }
}

TEST_CASE("a loose picture is drawn from smaller levels when it is far, a file's from its one level") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Stripes four pixels wide. Drawn at an eighth of its size, every pixel of the frame falls in
    // the middle of a black stripe of the picture itself, and on grey in its smaller levels.
    formats::Picture stripes{64, 64, false, {}};
    for (std::uint32_t y = 0; y < 64; ++y) {
        for (std::uint32_t x = 0; x < 64; ++x) {
            const auto value = (x + 2) / 4 % 2 == 0 ? std::byte{255} : std::byte{0};
            stripes.rgba.insert(stripes.rgba.end(), {value, value, value, std::byte{255}});
        }
    }
    model::Mesh mesh;
    add_rectangle(mesh, -0.125F, -0.125F, 0.125F, 0.125F, 0.0F, 0);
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

TEST_CASE("a posture puts each mesh where its bones have it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto red_texture = texture("red", 0, picture(1, 1, {255, 0, 0, 255}));

    SUBCASE("a rigid mesh goes with its bone through an animation") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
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

        scene.renderer.pose(drawable.posture(&slide, 1.0F));
        drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.0F, background);
        check_colour(drawn, 0.5F, 0.0F, red);

        scene.renderer.pose(drawable.posture(&slide, 2.5F));
        drawn = scene.draw(flat_view());
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.75F, 0.0F, background);
    }
    SUBCASE("the vertices that bones move are drawn where the posture has them") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
        mesh.rigid = false;
        const auto drawable = one_mesh({red_texture}, mesh);
        check_colour(scene.draw(drawable), 0.5F, 0.0F, background);

        auto posture = drawable.first_posture();
        REQUIRE(posture.deformed.at(0).size() == 4);
        posture.deformed[0][2].position.x = 1.0F;
        posture.deformed[0][3].position.x = 1.0F;
        scene.renderer.pose(posture);
        auto drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.0F, red);

        scene.renderer.pose(drawable.first_posture());
        check_colour(scene.draw(flat_view()), 0.5F, 0.0F, background);
    }
    SUBCASE("the light falls on a face as its bone has turned it") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
        const auto drawable = one_mesh({texture("grey", TextureTraits::TwoSided, picture(1, 1, {200, 200, 200, 255}))}, mesh);
        scene.renderer.load(drawable);
        auto view = flat_view();
        view.ambient = glm::vec3(0.5F);
        view.light_colour = glm::vec3(0.5F);
        view.light_direction = {0.0F, 0.0F, -1.0F};
        check_colour(scene.draw(view), 0.0F, 0.0F, {200, 200, 200});

        auto posture = drawable.first_posture();
        // Half a turn about y: the face shows its back to the light.
        posture.placements.at(0) = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};
        scene.renderer.pose(posture);
        check_colour(scene.draw(view), 0.0F, 0.0F, {100, 100, 100});
    }
    SUBCASE("blended triangles are ordered by where the posture has them") {
        const auto halves = picture(2, 1, {255, 0, 0, 128, 0, 255, 0, 128});
        const std::array<float, 2> in_red{0.25F, 0.5F};
        const std::array<float, 2> in_green{0.75F, 0.5F};
        model::Mesh mesh;
        // Stored with their backs to the camera, the red one nearer.
        mesh.vertices = {{{-1, -1, 1}, {0, 0, 1}, in_red},   {{1, 1, 1}, {0, 0, 1}, in_red},
                         {{-1, 1, 1}, {0, 0, 1}, in_red},    {{-1, -1, 3}, {0, 0, 1}, in_green},
                         {{1, 1, 3}, {0, 0, 1}, in_green},   {{-1, 1, 3}, {0, 0, 1}, in_green}};
        mesh.indices = {0, 1, 2, 3, 4, 5};
        mesh.batches = {{0, 6, 0}};
        const auto drawable = one_mesh({texture("glass", TextureTraits::Blended, halves)}, mesh);
        check_colour(scene.draw(drawable), -0.5F, 0.5F, background);

        SUBCASE("a rigid mesh by its placement") {
            auto posture = drawable.first_posture();
            // Half a turn about y brings the green one nearer, so that the red goes over it.
            posture.placements.at(0) = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};
            scene.renderer.pose(posture);
            check_colour(scene.draw(flat_view()), 0.5F, 0.5F, {128, 64, 64});
        }
        SUBCASE("a mesh that bones move by its moved vertices") {
            auto skinned = drawable;
            skinned.meshes[0].rigid = false;
            scene.renderer.load(skinned);
            auto posture = skinned.first_posture();
            for (auto& vertex : posture.deformed.at(0)) {
                vertex.position.x = -vertex.position.x;
                vertex.position.z = -vertex.position.z;
            }
            scene.renderer.pose(posture);
            check_colour(scene.draw(flat_view()), 0.5F, 0.5F, {128, 64, 64});
        }
    }
    SUBCASE("a posture of another model is refused, and the model stays as it was") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
        mesh.rigid = false;
        const auto drawable = one_mesh({red_texture}, mesh);
        scene.renderer.load(drawable);
        const auto refused = [&](const model::Posture& posture) {
            CHECK_THROWS_AS(scene.renderer.pose(posture), render::RenderError);
            check_colour(scene.draw(flat_view()), 0.0F, 0.0F, red);
        };
        refused({});
        auto posture = drawable.first_posture();
        posture.deformed[0].pop_back();
        refused(posture);
        posture = drawable.first_posture();
        posture.placements.push_back(model::identity);
        refused(posture);
    }
}

TEST_CASE("a renderer takes one model after another") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    for (int round = 0; round < 3; ++round) {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, round == 1 ? std::optional<std::size_t>() : 0);
        const auto drawn = scene.draw(one_mesh({texture("red", 0, picture(1, 1, {255, 0, 0, 255})),
                                                texture("never drawn", 0, picture(3, 5, {}))}, mesh));
        check_colour(drawn, 0.0F, 0.0F, round == 1 ? white : red);
        CHECK(scene.renderer.drawable().meshes.size() == 1);
    }
    check_colour(scene.draw(model::Drawable{}), 0.0F, 0.0F, background);
}

TEST_CASE("several models are drawn, each wherever it is placed and as often as it is placed") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const auto square = [](std::uint8_t r, std::uint8_t g) {
        model::Mesh mesh;
        add_rectangle(mesh, -0.25F, -0.25F, 0.25F, 0.25F, 0.0F, 0);
        return one_mesh({texture("paint", 0, picture(1, 1, {r, g, 0, 255}))}, mesh);
    };
    const auto at = [](std::size_t model, float x, float y, float size = 1.0F) {
        return ModelRenderer::Placed{model, glm::scale(glm::translate(glm::mat4(1.0F), {x, y, 0.0F}), glm::vec3(size))};
    };
    Scene scene(*graphics);
    const auto draw = [&scene](const std::vector<ModelRenderer::Placed>& placed) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, flat_view(), placed); },
            blue);
    };
    CHECK(scene.renderer.add(square(255, 0)) == 0);
    CHECK(scene.renderer.add(square(0, 255)) == 1);
    CHECK(scene.renderer.count() == 2);

    const auto drawn = draw({at(0, -0.5F, 0.5F), at(1, 0.5F, 0.5F), at(0, 0.5F, -0.5F), at(1, -0.5F, -0.5F, 2.0F)});
    check_colour(drawn, -0.5F, 0.5F, red);
    check_colour(drawn, 0.5F, 0.5F, green);
    check_colour(drawn, 0.5F, -0.5F, red);
    check_colour(drawn, 0.0F, 0.5F, background);
    check_colour(drawn, 0.9F, 0.9F, background);
    // The one placed at twice its size reaches the corner.
    check_colour(drawn, -0.9F, -0.9F, green);

    SUBCASE("without a list, the first model is drawn where the view has the world") {
        const auto first = scene.draw(flat_view());
        check_colour(first, 0.0F, 0.0F, red);
        check_colour(first, 0.5F, 0.5F, background);
    }
    SUBCASE("an empty list draws nothing") {
        check_colour(draw({}), 0.0F, 0.0F, background);
    }
    SUBCASE("a posture goes to the model it is given for") {
        auto posture = scene.renderer.drawable(1).first_posture();
        posture.placements.at(0) = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0.5F, 0, 0, 1};
        scene.renderer.pose(std::move(posture), 1);
        const auto moved = draw({at(0, 0.0F, 0.0F), at(1, 0.0F, 0.0F)});
        check_colour(moved, -0.15F, 0.0F, red);
        check_colour(moved, 0.6F, 0.0F, green);
        CHECK_THROWS_AS(scene.renderer.pose(scene.renderer.drawable(1).first_posture(), 2), render::RenderError);
    }
    SUBCASE("a model that is not loaded is refused before anything is drawn") {
        const std::vector<ModelRenderer::Placed> placed{at(0, 0.0F, 0.0F), at(2, 0.0F, 0.0F)};
        CHECK_THROWS_AS(scene.renderer.draw(VK_NULL_HANDLE, frame_size, flat_view(), placed), render::RenderError);
    }
    SUBCASE("a renderer that is cleared has nothing left to draw") {
        scene.renderer.clear();
        CHECK(scene.renderer.count() == 0);
        check_colour(scene.draw(flat_view()), 0.0F, 0.0F, background);
        CHECK(scene.renderer.add(square(0, 255)) == 0);
        check_colour(draw({at(0, 0.0F, 0.0F)}), 0.0F, 0.0F, green);
    }
}

TEST_CASE("the blended batches of the farther of two placed models go first, whichever is listed first") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const auto pane = [](std::uint8_t r, std::uint8_t g) {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
        return one_mesh({texture("glass", TextureTraits::Blended, picture(1, 1, {r, g, 0, 128}))}, mesh);
    };
    Scene scene(*graphics);
    scene.renderer.add(pane(255, 0));
    scene.renderer.add(pane(0, 255));
    const ModelRenderer::Placed near_red{0, glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 1.0F})};
    const ModelRenderer::Placed far_green{1, glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 3.0F})};
    for (const auto& placed : {std::vector{near_red, far_green}, std::vector{far_green, near_red}}) {
        const auto drawn = scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, flat_view(), placed); },
            blue);
        check_colour(drawn, 0.0F, 0.0F, {128, 64, 64});
    }
    // The same pane twice: each has its own triangles in the order of the pass.
    const std::vector twice{far_green, ModelRenderer::Placed{1, glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 2.0F})}};
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, flat_view(), twice); }, blue);
    check_colour(drawn, 0.0F, 0.0F, {0, 191, 64});
}

namespace {

// One white wall across the whole picture, facing the camera, in the lighting given.
formats::Picture draw_lit(Scene& scene, const render::Lighting& lighting,
                          const glm::mat4& placement = glm::mat4(1.0F)) {
    if (scene.renderer.count() == 0) {
        model::Mesh mesh;
        add_rectangle(mesh, -2.0F, -2.0F, 2.0F, 2.0F, 0.0F, 0);
        scene.renderer.add(one_mesh({texture("chalk", 0, picture(1, 1, {255, 255, 255, 255}))}, mesh));
    }
    const ModelRenderer::Placed placed{0, placement, lighting};
    return scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            scene.renderer.draw(commands, extent, flat_view(), std::span(&placed, 1));
        },
        blue);
}

// `check_colour` reads the pixel whose middle is this far right of and below the place asked for.
constexpr float to_pixel_middle = 1.0F / 64.0F;
constexpr glm::vec3 straight_at_the_wall{0.0F, 0.0F, -1.0F};

} // namespace

TEST_CASE("a light on a model falls off evenly to nothing at its range, and lights a face by how it faces it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    // One unit in front of the wall, over the middle of the pixel that is read at the origin.
    const glm::vec3 place{to_pixel_middle, -to_pixel_middle, -1.0F};

    SUBCASE("half its strength is left halfway to its range") {
        const std::vector<render::Light> lights{{place, 2.0F, {1.0F, 0.5F, 0.25F}}};
        const auto drawn = draw_lit(scene, {lights, {}, {}});
        check_colour(drawn, 0.0F, 0.0F, {128, 64, 32});
        // 1.25 away, so three eighths are left, and seen at a slant of 0.8.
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
    SUBCASE("a light stays where it is in the world when the model is placed elsewhere") {
        const std::vector<render::Light> lights{{place, 2.0F, {1.0F, 0.5F, 0.25F}}};
        const auto drawn = draw_lit(scene, {lights, {}, {}}, glm::translate(glm::mat4(1.0F), {0.5F, 0.25F, 0.0F}));
        check_colour(drawn, 0.0F, 0.0F, {128, 64, 32});
        check_colour(drawn, 0.75F, 0.0F, {77, 38, 19});
    }
    SUBCASE("a light behind a face does not light it") {
        const std::vector<render::Light> lights{{{0.0F, 0.0F, 1.0F}, 4.0F, {1.0F, 1.0F, 1.0F}}};
        check_colour(draw_lit(scene, {lights, {}, {}}), 0.0F, 0.0F, {0, 0, 0});
    }
    SUBCASE("a far light is as strong everywhere, from the way it is given") {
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
    const auto far_light = [](float brightness, const glm::vec3& towards = straight_at_the_wall) {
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
    SUBCASE("the ambient light is added whatever way a face looks") {
        check(lit_by({}, {0.25F, 0.5F, 0.125F}), {64, 128, 32});
        check(lit_by({far_light(0.5F)}, {0.25F, 0.5F, 0.125F}), {191, 255, 159});
    }
    SUBCASE("the main light is cut off at full strength before the slant of the face dims it") {
        check(lit_by({far_light(3.0F, slanted)}), {204, 204, 204});
    }
    SUBCASE("the other lights are cut off only together with the ambient light") {
        check(lit_by({far_light(0.0F), far_light(3.0F, slanted)}), {255, 255, 255});
        check(lit_by({far_light(0.0F), far_light(0.5F, slanted), far_light(0.25F, slanted)}), {153, 153, 153});
        // What the others give is cut off at full strength, and so is the whole.
        check(lit_by({far_light(0.5F, slanted), far_light(3.0F), far_light(3.0F)}), {255, 255, 255});
    }
    SUBCASE("a model takes as many lights as it is given") {
        const std::vector<render::Light> seven(7, far_light(0.125F));
        check(lit_by(seven), {223, 223, 223});
    }
}

TEST_CASE("the main light of a model adds a highlight where the face mirrors it towards the eye") {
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
    // The eye looks straight at the wall, so a light straight in front is mirrored into it.
    check(shine_of(straight_at_the_wall), {255, 128, 64});
    // Halfway between this light and the eye the face is seen at 0.9; that is sharpened to
    // 0.72, then to 0.3168, and squared.
    check(shine_of({0.0F, 0.6F, -0.8F}), {26, 13, 6});
    check(shine_of({0.0F, 0.8F, -0.6F}), {0, 0, 0});
    // Only the main light has one.
    check(shine_of({0.0F, 0.8F, -0.6F}, straight_at_the_wall), {0, 0, 0});
    check(shine_of(straight_at_the_wall, {0.0F, 0.8F, -0.6F}), {255, 128, 64});
}

TEST_CASE("each placed model is drawn in its own lighting, and one without in the light of the view") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, -0.25F, -0.25F, 0.25F, 0.25F, 0.0F, 0);
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({texture("paint", 0, picture(1, 1, {200, 100, 50, 255}))}, mesh));
    const auto at = [](float x, float y, std::optional<render::Lighting> lighting) {
        return ModelRenderer::Placed{0, glm::translate(glm::mat4(1.0F), {x, y, 0.0F}), lighting};
    };
    const std::vector<render::Light> dim{{straight_at_the_wall, 0.0F, glm::vec3(0.5F)}};
    const std::vector<render::Light> red{{straight_at_the_wall, 0.0F, {1.0F, 0.0F, 0.0F}}};
    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    view.light_direction = straight_at_the_wall;
    const auto draw = [&](const std::vector<ModelRenderer::Placed>& placed) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, placed); }, blue);
    };

    const auto drawn = draw({at(-0.5F, 0.5F, render::Lighting{dim, {}, {}}), at(0.5F, 0.5F, std::nullopt),
                             at(-0.5F, -0.5F, render::Lighting{red, {}, {}}), at(0.5F, -0.5F, render::Lighting{}),
                             at(0.0F, 0.0F, std::nullopt)});
    check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.5F, {150, 75, 38});
    check_colour(drawn, -0.5F, -0.5F, {200, 0, 0});
    check_colour(drawn, 0.5F, -0.5F, {0, 0, 0});
    check_colour(drawn, 0.0F, 0.0F, {150, 75, 38});

    SUBCASE("many more models and lights than before are taken in the next frame") {
        std::vector<ModelRenderer::Placed> crowd;
        const std::vector<render::Light> three(3, render::Light{straight_at_the_wall, 0.0F, glm::vec3(0.125F)});
        for (int i = 0; i < 500; ++i) {
            crowd.push_back(at(-0.5F, 0.5F, render::Lighting{three, {}, {}}));
        }
        crowd.push_back(at(0.5F, -0.5F, render::Lighting{red, {}, {}}));
        const auto crowded = draw(crowd);
        check_colour(crowded, -0.5F, 0.5F, {75, 38, 19});
        check_colour(crowded, 0.5F, -0.5F, {200, 0, 0});
        check_colour(draw({at(0.0F, 0.0F, render::Lighting{dim, {}, {}})}), 0.0F, 0.0F, {100, 50, 25});
    }
}

TEST_CASE("a renderer refuses a model whose parts do not fit together and keeps the one it has") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh sound;
    add_rectangle(sound, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    const auto good = one_mesh({texture("red", 0, picture(1, 1, {255, 0, 0, 255}))}, sound);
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
    bad.textures[0].picture.width = 2;
    refused(bad);
    bad = good;
    bad.textures[0].picture = formats::Picture{0, 1, true, {std::byte{1}}};
    refused(bad);
}

TEST_CASE("a level's walls are drawn with their textures where their triangles turn clockwise") {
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

    // Texture 1 is drawn by no batch and needs no picture.
    const auto drawn = scene.draw(mesh, {{plain(1, 255, 0, 0)}, {}, {red_and_green}});

    check_colour(drawn, -0.75F, -0.5F, red);
    check_colour(drawn, -0.25F, -0.5F, green);
    check_colour(drawn, 0.5F, -0.5F, red);
    check_colour(drawn, -0.5F, 0.5F, background);
    // Behind the wall that is turned away, which hides nothing.
    check_colour(drawn, 0.5F, 0.5F, red);
}

TEST_CASE("a level's models are drawn where they are placed, and one without a place as the file has it") {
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

    scene.model_places = {glm::mat4(1.0F), glm::translate(glm::mat4(1.0F), {0.0F, 1.0F, 0.0F})};
    const auto moved = scene.draw();
    check_colour(moved, -0.5F, -0.5F, red);
    check_colour(moved, 0.5F, -0.5F, background);
    check_colour(moved, 0.5F, 0.5F, green);
    check_colour(moved, -0.5F, 0.5F, {255, 255, 255});
}

TEST_CASE("a level's texture repeats, and is drawn from the smaller levels it comes with when far") {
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
    // The frame is 64 pixels wide: a texel of the largest level on each, then two, then four.
    filled_with(16.0F, red);
    filled_with(32.0F, green);
    filled_with(64.0F, white);
}

TEST_CASE("a level's walls are drawn with their textures times the light laid on them") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
    add_wall(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    // One sample on each quarter of the lightmap, and each wall on the middle of one of them.
    mesh.lightmap = picture(2, 2, {128, 255, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 255, 128, 64, 255});
    lay_on_lightmap(mesh, {0.5F, 0.5F}, {0.5F, 0.5F});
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

TEST_CASE("a level's light passes smoothly from one sample to the next, and moves by the shift it is given") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    // Two rows alike, so that only the place along them counts: dark, light, dark, dark.
    mesh.lightmap = picture(4, 2, {0, 0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255,
                                   0, 0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255});
    constexpr float from = 1.25F;
    constexpr float to = 1.75F;
    lay_on_lightmap(mesh, {from, 1.0F}, {to, 1.0F});
    LevelScene scene(*graphics);
    scene.draw(mesh, {{plain(1, 255, 255, 255)}});

    // The light sample is all there is in the middle of its texel, 1.5 texels from the left, and
    // half of what there is on either edge of it.
    const auto shade_at = [&](float x, float shift) {
        const float pixel = std::floor((x + 1.0F) / 2.0F * static_cast<float>(frame_size.width)) + 0.5F;
        const float texels = from + (to - from) * pixel / static_cast<float>(frame_size.width) + shift;
        return static_cast<int>(std::lround(255.0F * std::max(0.0F, 1.0F - std::abs(texels - 1.5F))));
    };
    for (const float shift : {0.0F, level::lightmap_correction, 0.5F, -1.0F}) {
        CAPTURE(shift);
        scene.renderer.lightmap_shift = shift;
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

TEST_CASE("a level renderer takes one level after another, and none") {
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

TEST_CASE("a level renderer refuses a level whose parts do not fit together and keeps the one it has") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh good;
    add_wall(good, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    const std::vector<LevelTexture> pictures{{plain(2, 255, 0, 0), plain(1, 255, 0, 0)}};
    LevelScene scene(*graphics);
    scene.renderer.load(good, pictures);

    const auto refused = [&](const level::LevelMesh& mesh, const std::vector<LevelTexture>& textures) {
        CHECK_THROWS_AS(scene.renderer.load(mesh, textures), render::RenderError);
        check_colour(scene.draw(), 0.0F, 0.0F, red);
    };
    auto bad = good;
    bad.indices[4] = 4;
    refused(bad, pictures);
    bad = good;
    bad.batches[0].texture = 1;
    refused(bad, pictures);
    bad = good;
    bad.batches[0].index_count = 9;
    refused(bad, pictures);
    bad = good;
    bad.batches[0].first_index = 3;
    refused(bad, pictures);
    bad = good;
    bad.batches[0].index_count = 4;
    refused(bad, pictures);

    bad = good;
    bad.lightmap = {};
    refused(bad, pictures);
    bad = good;
    bad.lightmap.rgba.pop_back();
    refused(bad, pictures);

    refused(good, {});
    refused(good, {{}});
    refused(good, {{plain(2, 255, 0, 0), plain(2, 255, 0, 0)}});
    refused(good, {{plain(1, 255, 0, 0), plain(1, 255, 0, 0)}});
    auto short_of_pixels = pictures;
    short_of_pixels[0][0].rgba.pop_back();
    refused(good, short_of_pixels);
    refused(good, {{formats::Picture{0, 0, false, {}}}});
}

TEST_CASE("a level's water looked down on glints by the alpha of what it mirrors and lets a quarter through") {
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

    level::WaterPictures water{picture(1, 1, {40, 80, 120, 255}), level_waves};
    scene.renderer.load(mesh, textures, &water);
    auto drawn = scene.draw_with_water(from_above);
    check_colour(drawn, -0.5F, 0.0F, {159, 86, 67});
    check_colour(drawn, 0.5F, 0.0F, red);

    water.mirrored = picture(1, 1, {40, 80, 120, 102});
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(from_above), -0.5F, 0.0F, {102, 34, 27});

    water.mirrored = picture(1, 1, {40, 80, 120, 0});
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(from_above), -0.5F, 0.0F, {64, 0, 0});
}

TEST_CASE("a level's water mirrors more the lower it is looked at from, and is not seen through from low down") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_wall(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 1.0F, 0);
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    const std::vector<LevelTexture> textures{{plain(1, 255, 0, 0)}};
    LevelScene scene(*graphics);

    level::WaterPictures water{picture(1, 1, {40, 80, 120, 0}), level_waves};
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.0F, -1.0F})), 0.0F, 0.0F, {40, 80, 120});
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.6F, -0.8F})), 0.0F, 0.0F, {16, 32, 48});
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.8F, -0.6F})), 0.0F, 0.0F, {33, 14, 22});
    // From under the water.
    check_colour(scene.draw_with_water(far_towards({0.0F, -1.0F, 0.0F})), 0.0F, 0.0F, {40, 80, 120});

    water.mirrored = picture(1, 1, {40, 80, 120, 255});
    scene.renderer.load(mesh, textures, &water);
    check_colour(scene.draw_with_water(far_towards({0.0F, 0.0F, -1.0F})), 0.0F, 0.0F, {168, 195, 209});
}

TEST_CASE("which part of its picture a level's water mirrors goes by the way to the eye across the ground") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    LevelScene scene(*graphics);

    // Red on the left and green on the right.
    level::WaterPictures water{picture(4, 1, {255, 0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0}), level_waves};
    scene.renderer.load(mesh, {}, &water);
    check_colour(scene.draw_with_water(far_towards({0.3F, 0.0F, -0.954F})), 0.0F, 0.0F, red);
    check_colour(scene.draw_with_water(far_towards({-0.3F, 0.0F, -0.954F})), 0.0F, 0.0F, green);
    check_colour(scene.draw_with_water(far_towards({0.3F, 0.0F, 0.954F})), 0.0F, 0.0F, red);

    // Red at the top and green at the bottom.
    water.mirrored = picture(1, 4, {255, 0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0});
    scene.renderer.load(mesh, {}, &water);
    check_colour(scene.draw_with_water(far_towards({0.954F, 0.0F, 0.3F})), 0.0F, 0.0F, red);
    check_colour(scene.draw_with_water(far_towards({0.954F, 0.0F, -0.3F})), 0.0F, 0.0F, green);
}

TEST_CASE("the wave picture bends what a level's water mirrors, turned and slid by the water's motion") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F, {0.25F, 0.5F});
    LevelScene scene(*graphics);

    // Black, then 64 more red with each of four pixels, then red: 0.04 of the picture's width
    // makes 51 of red where it rises.
    formats::Picture rising{20, 1, true, {}};
    for (int column = 0; column < 20; ++column) {
        const auto redness = static_cast<std::uint8_t>(std::clamp((column - 8) * 64, 0, 255));
        rising.rgba.insert(rising.rgba.end(), {std::byte{redness}, std::byte{0}, std::byte{0}, std::byte{0}});
    }
    // Mirrors 0.46 of the way across the picture, between the pixel that is black and the first that is not.
    const auto eye = far_towards({0.04F, 0.0F, -1.0F});
    const level::WaterMotion still;
    const level::WaterMotion quarter_turn{{0.0F, 0.0F}, {0.0F, 1.0F}};
    const auto redness_with = [&](const level::WavePicture& waves, const level::WaterMotion& motion) {
        const level::WaterPictures water{rising, waves};
        scene.renderer.load(mesh, {}, &water);
        const auto colour = colour_at(scene.draw_with_water(eye, motion), 0.0F, 0.0F);
        CHECK(colour[1] == 0);
        CHECK(colour[2] == 0);
        return colour[0];
    };
    const int unbent = 45;
    const int bent_right = 96;

    CHECK(std::abs(redness_with(level_waves, still) - unbent) <= slack);
    CHECK(std::abs(redness_with(waves_of_one_slope(127, 0), still) - bent_right) <= slack);
    CHECK(redness_with(waves_of_one_slope(-127, 0), still) == 0);
    CHECK(redness_with(waves_of_one_slope(-128, 0), still) == 0);
    // A slope downwards bends the picture downwards, which this one does not show.
    CHECK(std::abs(redness_with(waves_of_one_slope(0, 127), still) - unbent) <= slack);

    CHECK(std::abs(redness_with(waves_of_one_slope(127, 0), quarter_turn) - unbent) <= slack);
    CHECK(std::abs(redness_with(waves_of_one_slope(0, 127), quarter_turn) - bent_right) <= slack);
    CHECK(redness_with(waves_of_one_slope(0, -127), quarter_turn) == 0);

    // The water is at a quarter of a picture that slopes one way on its left half and the other on its right.
    const level::WavePicture two_slopes{2, 1, {127, 0, -127, 0}};
    CHECK(std::abs(redness_with(two_slopes, still) - bent_right) <= slack);
    CHECK(redness_with(two_slopes, {{0.5F, 0.0F}, {1.0F, 0.0F}}) == 0);
    CHECK(std::abs(redness_with(two_slopes, {{0.25F, 0.0F}, {1.0F, 0.0F}}) - unbent) <= slack);
    CHECK(std::abs(redness_with(two_slopes, {{0.0F, 0.75F}, {1.0F, 0.0F}}) - bent_right) <= slack);
}

TEST_CASE("a level's water faces the eye a little more where its waves lean to it, and never less") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    LevelScene scene(*graphics);
    const auto brightness = [&](const level::WavePicture& waves, glm::vec3 towards, const level::WaterMotion& motion) {
        const level::WaterPictures water{picture(1, 1, {255, 255, 255, 0}), waves};
        scene.renderer.load(mesh, {}, &water);
        return colour_at(scene.draw_with_water(far_towards(towards), motion), 0.0F, 0.0F)[0];
    };
    const level::WaterMotion still;
    const level::WaterMotion quarter_turn{{0.0F, 0.0F}, {0.0F, 1.0F}};
    const int leaning = 250; // a fiftieth less of what it mirrors

    CHECK(brightness(level_waves, {1.0F, 0.0F, 0.0F}, still) == 255);
    CHECK(std::abs(brightness(waves_of_one_slope(127, 0), {1.0F, 0.0F, 0.0F}, still) - leaning) <= 1);
    CHECK(brightness(waves_of_one_slope(-127, 0), {1.0F, 0.0F, 0.0F}, still) == 255);
    CHECK(brightness(waves_of_one_slope(127, 0), {-1.0F, 0.0F, 0.0F}, still) == 255);
    CHECK(brightness(waves_of_one_slope(127, 0), {0.0F, 0.0F, 1.0F}, still) == 255);
    CHECK(std::abs(brightness(waves_of_one_slope(0, 127), {0.0F, 0.0F, 1.0F}, still) - leaning) <= 1);

    CHECK(std::abs(brightness(waves_of_one_slope(127, 0), {0.0F, 0.0F, 1.0F}, quarter_turn) - leaning) <= 1);
    CHECK(brightness(waves_of_one_slope(127, 0), {1.0F, 0.0F, 0.0F}, quarter_turn) == 255);
    CHECK(std::abs(brightness(waves_of_one_slope(0, -127), {1.0F, 0.0F, 0.0F}, quarter_turn) - leaning) <= 1);
}

TEST_CASE("a level's water takes the light laid on it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.5F);
    add_water(mesh, 0.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    mesh.lightmap = picture(2, 2, {128, 255, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 255, 128, 64, 255});
    for (auto& corner : std::span(mesh.vertices).first(4)) {
        corner.lightmap_coordinates = {1.5F, 1.5F};
    }
    for (auto& corner : std::span(mesh.vertices).last(4)) {
        corner.lightmap_coordinates = {0.5F, 0.5F};
    }
    const level::WaterPictures water{picture(1, 1, {200, 100, 50, 0}), level_waves};
    const auto eye = far_towards({0.0F, 0.0F, -1.0F});
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, {}, &water);

    auto drawn = scene.draw_with_water(eye);
    check_colour(drawn, -0.5F, 0.0F, {200, 50, 13});
    check_colour(drawn, 0.5F, 0.0F, {100, 100, 0});

    scene.renderer.lit = false;
    drawn = scene.draw_with_water(eye);
    check_colour(drawn, -0.5F, 0.0F, {200, 100, 50});
    check_colour(drawn, 0.5F, 0.0F, {200, 100, 50});

    // The light of the water moves with that of the walls: half a sample towards the black one.
    scene.renderer.lit = true;
    scene.renderer.lightmap_shift = -0.5F;
    for (auto& corner : std::span(mesh.vertices).first(4)) {
        corner.lightmap_coordinates = {1.0F, 2.0F};
    }
    scene.renderer.load(mesh, {}, &water);
    check_colour(scene.draw_with_water(eye), -0.5F, 0.0F, {0, 0, 0});
}

TEST_CASE("a level's water is seen from both sides, and hides what is drawn after it") {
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
    const level::WaterPictures water{picture(1, 1, {0, 0, 0, 255}), level_waves};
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

TEST_CASE("a level renderer draws the water it has pictures for, of a level with walls or without") {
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
    const level::WaterPictures water{picture(1, 1, {40, 80, 120, 0}), level_waves};
    const auto eye = far_towards({0.0F, 0.0F, -1.0F});
    const Rgb mirrored{40, 80, 120};
    LevelScene scene(*graphics);

    check_colour(scene.draw_with_water(eye), 0.0F, 0.0F, background);

    scene.renderer.load(mesh, textures);
    auto drawn = scene.draw_with_water(eye);
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, background);

    scene.renderer.load(mesh, textures, &water);
    drawn = scene.draw_with_water(eye);
    check_colour(drawn, -0.5F, 0.0F, mirrored);
    check_colour(drawn, 0.5F, 0.0F, mirrored);
    // Only what is asked for is drawn.
    check_colour(scene.draw(), 0.5F, 0.0F, background);

    scene.renderer.load(water_alone, {}, &water);
    drawn = scene.draw_with_water(eye);
    check_colour(drawn, -0.5F, 0.0F, background);
    check_colour(drawn, 0.5F, 0.0F, mirrored);

    scene.renderer.load(water_alone, {});
    check_colour(scene.draw_with_water(eye), 0.5F, 0.0F, background);

    scene.renderer.load(mesh, textures, &water);
    scene.renderer.load(dry, textures, &water);
    drawn = scene.draw_with_water(eye);
    check_colour(drawn, -0.5F, 0.0F, red);
    check_colour(drawn, 0.5F, 0.0F, background);
}

TEST_CASE("a level renderer refuses water whose parts do not fit together and keeps the level it has") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh good;
    add_water(good, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    const level::WaterPictures water{picture(1, 1, {40, 80, 120, 0}), level_waves};
    const auto eye = far_towards({0.0F, 0.0F, -1.0F});
    LevelScene scene(*graphics);
    scene.renderer.load(good, {}, &water);

    const auto refused = [&](const level::LevelMesh& mesh, const level::WaterPictures* pictures) {
        CHECK_THROWS_AS(scene.renderer.load(mesh, {}, pictures), render::RenderError);
        check_colour(scene.draw_with_water(eye), 0.0F, 0.0F, {40, 80, 120});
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

    auto pictures = water;
    pictures.waves.slopes.pop_back();
    refused(good, &pictures);
    pictures = water;
    pictures.waves = {0, 1, {}};
    refused(good, &pictures);
    pictures = water;
    pictures.waves = {2, 1, {0, 0}};
    refused(good, &pictures);
    pictures = water;
    pictures.mirrored.rgba.pop_back();
    refused(good, &pictures);
    pictures = water;
    pictures.mirrored = {};
    refused(good, &pictures);
}

namespace {

// Says that the four corners added last are of a face that looks along z, whose lightmap runs
// along x and y.
void face_along_z(level::LevelMesh& mesh) {
    for (auto& corner : std::span(mesh.vertices).last(4)) {
        corner.normal = {0, 0, -1};
        corner.lightmap_axes = {0, 1};
    }
}

Rgb as_drawn(const level::Colour& colour) {
    const auto part = [](float share) { return static_cast<int>(std::lround(std::clamp(share, 0.0F, 1.0F) * 255.0F)); };
    return {part(colour[0]), part(colour[1]), part(colour[2])};
}

level::Colour mixed(const level::Colour& fog, const level::Colour& own, float left) {
    return {fog[0] + (own[0] - fog[0]) * left, fog[1] + (own[1] - fog[1]) * left, fog[2] + (own[2] - fog[2]) * left};
}

// Where the pixel that `check_colour` reads at x and y has its middle.
glm::vec2 middle_of_pixel(float x, float y) {
    return {x + to_pixel_middle, y - to_pixel_middle};
}

// From the origin along +z, as deep as wide and high: a face one unit deep fills the picture
// from -1 to 1.
glm::mat4 quarter_turn_wide() {
    return ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 0.1F, 100.0F) *
           glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}

constexpr level::Colour warm{1.0F, 0.5F, 0.25F};

} // namespace

TEST_CASE("a moving light is shown on a level's wall wherever it gives more than the wall's own light") {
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
    const auto over = middle_of_pixel(0.0F, 0.0F);

    check_colour(scene.draw(), 0.0F, 0.0F, {0, 0, 0});

    scene.renderer.lights = {{{over.x, over.y, 0.0F}, 2.0F, 0.0F, warm}};
    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {255, 128, 64});
    check_colour(drawn, 0.75F, 0.0F, {159, 80, 40});
    check_colour(drawn, 0.0F, -0.75F, {159, 80, 40});
    // The longer step and half the shorter: 0.625 of 2.
    check_colour(drawn, 0.5F, 0.25F, {175, 88, 44});
    check_colour(drawn, -0.25F, 0.5F, {175, 88, 44});

    SUBCASE("as the level library has it, everywhere") {
        const level::MovingLight light{{0.3F, -0.2F, -0.4F}, 1.5F, 0.25F, warm};
        scene.renderer.lights = {light};
        drawn = scene.draw();
        const formats::LevelBsp::Plane plane{{0, 0, -1}, 0.0F, 2};
        for (const float x : {-0.875F, -0.5F, 0.0F, 0.25F, 0.5F, 0.875F}) {
            for (const float y : {-0.875F, -0.25F, 0.0F, 0.5F, 0.875F}) {
                const auto at = middle_of_pixel(x, y);
                check_colour(drawn, x, y, as_drawn(light.on(plane, {0, 1}, {at.x, at.y, 0.0F})));
            }
        }
    }
    SUBCASE("a light away from the wall reaches less far, less what its extra gives back") {
        scene.renderer.lights = {{{over.x, over.y, -1.0F}, 2.0F, 0.5F, warm}};
        drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, {191, 96, 48});
        check_colour(drawn, 0.75F, 0.0F, {96, 48, 24});

        scene.renderer.lights = {{{over.x, over.y, 1.0F}, 2.0F, 0.5F, warm}};
        check_colour(scene.draw(), 0.0F, 0.0F, {191, 96, 48});
    }
    SUBCASE("each of red, green and blue is the more of the wall's light and the moving light's") {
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
    SUBCASE("the wall's texture is drawn times it") {
        scene.renderer.load(mesh, std::vector<LevelTexture>{{plain(1, 200, 100, 255)}});
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 50, 64});
    }
    SUBCASE("walls without their light take none of it") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.75F, 0.0F, white);
    }
    SUBCASE("no more lights than the game keeps are shown") {
        const level::MovingLight dark{{0, 0, 5}, 1.0F, 0.0F, {}};
        std::vector<level::MovingLight> lights(level::most_moving_lights, dark);
        lights.push_back(scene.renderer.lights.front());
        scene.renderer.lights = lights;
        check_colour(scene.draw(), 0.0F, 0.0F, {0, 0, 0});

        std::swap(scene.renderer.lights.front(), scene.renderer.lights.back());
        check_colour(scene.draw(), 0.0F, 0.0F, {255, 128, 64});
    }
}

TEST_CASE("a moving light falls on a model of a level where the model stands") {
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
    const auto over = middle_of_pixel(0.5F, 0.5F);
    scene.renderer.lights = {{{over.x, over.y, 0.0F}, 1.0F, 0.0F, warm}};

    check_colour(scene.draw(), -0.5F, -0.5F, {0, 0, 0});

    scene.model_places = {glm::mat4(1.0F), glm::translate(glm::mat4(1.0F), {1.0F, 1.0F, 0.0F})};
    auto drawn = scene.draw();
    check_colour(drawn, 0.5F, 0.5F, {255, 128, 64});
    check_colour(drawn, 0.75F, 0.5F, {191, 96, 48});

    // A quarter turn about x lays the model flat, seen from above: x to the right and z up the
    // picture. The light is a quarter of a unit over it.
    const float height = 0.5F;
    scene.model_places[1] = glm::translate(glm::mat4(1.0F), {1.0F, height, 0.5F}) *
                            glm::rotate(glm::mat4(1.0F), glm::half_pi<float>(), {1.0F, 0.0F, 0.0F});
    scene.to_clip = flat_view().projection *
                    glm::lookAtLH(glm::vec3(0.0F, 5.0F, 0.0F), glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    const auto under = middle_of_pixel(0.5F, 0.0F);
    scene.renderer.lights = {{{under.x, height + 0.25F, under.y}, 2.0F, 0.0F, warm}};
    drawn = scene.draw();
    check_colour(drawn, 0.5F, 0.0F, {223, 112, 56});
    check_colour(drawn, 0.5F, 0.25F, {191, 96, 48});
    check_colour(drawn, 0.25F, 0.0F, {191, 96, 48});
    check_colour(drawn, 0.5F, 0.75F, background);
}

TEST_CASE("a level's water takes a moving light as its walls do") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    level::LevelMesh mesh;
    add_water(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.5F);
    face_along_z(mesh);
    mesh.lightmap = plain(2, 0, 0, 0);
    const level::WaterPictures water{picture(1, 1, {200, 100, 50, 0}), level_waves};
    const auto eye = far_towards({0.0F, 0.0F, -1.0F});
    LevelScene scene(*graphics);
    scene.renderer.load(mesh, {}, &water);
    const auto over = middle_of_pixel(0.0F, 0.0F);

    check_colour(scene.draw_with_water(eye), 0.0F, 0.0F, {0, 0, 0});

    scene.renderer.lights = {{{over.x, over.y, 0.5F}, 2.0F, 0.0F, warm}};
    auto drawn = scene.draw_with_water(eye);
    check_colour(drawn, 0.0F, 0.0F, {200, 50, 13});
    check_colour(drawn, 0.75F, 0.0F, {125, 31, 8});

    scene.renderer.lit = false;
    check_colour(scene.draw_with_water(eye), 0.75F, 0.0F, {200, 100, 50});
}

TEST_CASE("fog hides a level's walls by how deep into the view they lie, and its water by how far it is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    const std::vector<LevelTexture> textures{{plain(1, 255, 255, 255)}};
    LevelScene scene(*graphics);
    scene.to_clip = quarter_turn_wide();

    SUBCASE("a wall across the view is as deep in the fog everywhere") {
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
        // The game's sum leaves everything clear when the fog ends before it starts.
        scene.renderer.fog = level::Fog{haze, 2.0F, 1.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.5F, 0.5F, white);

        scene.renderer.fog.reset();
        check_colour(scene.draw(), 0.9F, -0.9F, white);
    }
    SUBCASE("the fog goes over the light and the texture of a wall") {
        level::LevelMesh mesh;
        add_wall(mesh, -3.0F, -3.0F, 3.0F, 3.0F, 3.0F, 0);
        mesh.lightmap = plain(2, 128, 128, 128);
        scene.renderer.load(mesh, std::vector<LevelTexture>{{plain(1, 255, 0, 0)}});
        scene.renderer.fog = level::Fog{haze, 2.0F, 4.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 64, 0});
    }
    SUBCASE("water is deeper in the fog the farther from the eye it is") {
        level::LevelMesh mesh;
        add_water(mesh, -3.0F, -3.0F, 3.0F, 3.0F, 3.0F);
        const level::WaterPictures water{picture(1, 1, {200, 100, 50, 0}), level_waves};
        scene.renderer.load(mesh, {}, &water);
        const glm::vec3 eye{0.0F};
        const auto clear = scene.draw_with_water(eye);
        const auto own = [&](float x, float y) {
            const auto colour = colour_at(clear, x, y);
            return level::Colour{static_cast<float>(colour[0]) / 255.0F, static_cast<float>(colour[1]) / 255.0F,
                                 static_cast<float>(colour[2]) / 255.0F};
        };

        // Its fog goes by the second pair of numbers.
        const level::Fog fog{haze, 0.0F, 0.1F, 3.0F, 4.5F};
        scene.renderer.fog = fog;
        const auto drawn = scene.draw_with_water(eye);
        for (const float x : {0.0F, 0.5F, 0.75F, 0.875F}) {
            const float y = 0.0F;
            const auto at = middle_of_pixel(x, y) * 3.0F;
            const float left = level::Fog::left(fog.start, fog.end, glm::length(glm::vec3(at, 3.0F)));
            check_colour(drawn, x, y, as_drawn(mixed(haze, own(x, y), left)));
        }
        CHECK(colour_at(drawn, 0.875F, 0.0F) != colour_at(clear, 0.875F, 0.0F));
    }
}

TEST_CASE("fog hides a model by how far from the eye it is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    model::Mesh mesh;
    add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
    const auto drawable = one_mesh({texture("wall", 0, plain(1, 255, 255, 255))}, mesh);
    auto view = flat_view();
    check_colour(scene.draw(drawable, view), 0.0F, 0.0F, white);

    // The eye is five units before the model.
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 4.0F, 6.0F};
    auto drawn = scene.draw(view);
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.875F, 0.0F}, std::pair{-0.875F, 0.875F}}) {
        const auto at = middle_of_pixel(x, y);
        const float left = level::Fog::left(4.0F, 6.0F, glm::length(glm::vec3(at, 5.0F)));
        check_colour(drawn, x, y, as_drawn(mixed(haze, {1.0F, 1.0F, 1.0F}, left)));
    }
    check_colour(drawn, 0.0F, 0.0F, {128, 191, 128});

    view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 1.0F, 4.5F};
    check_colour(scene.draw(view), 0.0F, 0.0F, {0, 128, 0});
    view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 5.5F, 9.0F};
    check_colour(scene.draw(view), 0.0F, 0.0F, white);
}
