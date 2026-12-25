#include "engine/level/fog.h"
#include "engine/level/moving_light.h"
#include "engine/level/water.h"
#include "engine/model/placement.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/level_renderer.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/sight.h"
#include "engine/render/sky_renderer.h"
#include "engine/render/targets.h"
#include "engine/render/terrain_renderer.h"
#include "engine/sky/sky.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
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

TEST_CASE("a sphere is out of sight when all of it lies beyond one side of the view") {
    SUBCASE("with perspective") {
        // From the origin along z, as wide and as high at a depth as twice the depth, from 10 to 1000 deep.
        const render::Frustum frustum(
            ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 10.0F, 1000.0F) *
            glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F)));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, 100.0F}, 10.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, 100.0F}, 0.0F));
        CHECK(frustum.excludes({0.0F, 0.0F, -100.0F}, 10.0F));
        CHECK(frustum.excludes({-300.0F, 0.0F, 100.0F}, 10.0F));
        CHECK(frustum.excludes({300.0F, 0.0F, 100.0F}, 10.0F));
        CHECK(frustum.excludes({0.0F, -300.0F, 100.0F}, 10.0F));
        CHECK(frustum.excludes({0.0F, 300.0F, 100.0F}, 10.0F));
        CHECK(frustum.excludes({0.0F, 0.0F, 2000.0F}, 10.0F));
        CHECK(frustum.excludes({0.0F, 0.0F, 4.0F}, 2.0F));

        // The side of the view leans by half a right angle: a sphere touches it from 14.1 away.
        CHECK_FALSE(frustum.excludes({-113.0F, 0.0F, 100.0F}, 10.0F));
        CHECK(frustum.excludes({-115.0F, 0.0F, 100.0F}, 10.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 113.0F, 100.0F}, 10.0F));
        CHECK(frustum.excludes({0.0F, 115.0F, 100.0F}, 10.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, 1009.0F}, 10.0F));
        CHECK(frustum.excludes({0.0F, 0.0F, 1011.0F}, 10.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, 6.0F}, 5.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, 0.0F}, 50.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, -4000.0F}, 5000.0F));
    }
    SUBCASE("without perspective") {
        const render::Frustum frustum(glm::orthoLH_ZO(-50.0F, 50.0F, -20.0F, 20.0F, 1.0F, 100.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, 50.0F}, 5.0F));
        CHECK_FALSE(frustum.excludes({54.0F, 0.0F, 50.0F}, 5.0F));
        CHECK(frustum.excludes({56.0F, 0.0F, 50.0F}, 5.0F));
        CHECK(frustum.excludes({0.0F, -26.0F, 50.0F}, 5.0F));
        CHECK_FALSE(frustum.excludes({0.0F, -24.0F, 50.0F}, 5.0F));
        CHECK(frustum.excludes({0.0F, 0.0F, 106.0F}, 5.0F));
        CHECK(frustum.excludes({0.0F, 0.0F, -5.0F}, 5.0F));
        CHECK_FALSE(frustum.excludes({0.0F, 0.0F, -3.0F}, 5.0F));
    }
    SUBCASE("a matrix that shows nothing has no sides to lie beyond") {
        CHECK_FALSE(render::Frustum(glm::mat4(0.0F)).excludes({1000.0F, 0.0F, 0.0F}, 1.0F));
    }
}

TEST_CASE("depths are sorted into slices from near to far, thinner the nearer") {
    using render::DepthSlices;
    SUBCASE("each slice is as many times as deep as the one before it") {
        // Eight doublings from the nearest to the farthest: four slices to a doubling.
        const std::vector<float> depths{2560.0F, 10.0F, 40.0F};
        const DepthSlices slices(depths);
        CHECK(slices.of(10.0F) == 0);
        CHECK(slices.of(11.8F) == 0);
        CHECK(slices.of(12.0F) == 1);
        CHECK(slices.of(20.0F) == 4);
        CHECK(slices.of(40.0F) == 8);
        CHECK(slices.of(1280.0F) == 28);
        CHECK(slices.of(2500.0F) == 31);
        CHECK(slices.of(2560.0F) == 31);
        std::uint32_t before = 0;
        for (float depth = 5.0F; depth < 3000.0F; depth *= 1.01F) {
            const auto slice = slices.of(depth);
            CHECK(slice >= before);
            CHECK(slice < DepthSlices::count);
            before = slice;
        }
    }
    SUBCASE("what lies outside the depths it was made from goes to the first or the last") {
        const std::vector<float> depths{10.0F, 2560.0F};
        const DepthSlices slices(depths);
        CHECK(slices.of(1.0F) == 0);
        CHECK(slices.of(0.0F) == 0);
        CHECK(slices.of(-50.0F) == 0);
        CHECK(slices.of(1.0e30F) == 31);
        CHECK(slices.of(std::numeric_limits<float>::infinity()) == 31);
        CHECK(slices.of(std::numeric_limits<float>::quiet_NaN()) == 0);
    }
    SUBCASE("what is behind the eye or very near shares the first slice") {
        const std::vector<float> depths{-300.0F, 0.0F, 0.5F, 4096.0F};
        const DepthSlices slices(depths);
        CHECK(slices.of(-300.0F) == 0);
        CHECK(slices.of(0.5F) == 0);
        CHECK(slices.of(1.0F) == 0);
        // Twelve doublings from a 4096th of the farthest.
        CHECK(slices.of(3.0F) == 4);
        CHECK(slices.of(2048.0F) == 29);
        CHECK(slices.of(4096.0F) == 31);
    }
    SUBCASE("depths that are all alike, all behind the eye or none at all are one slice") {
        const std::vector<float> alike{7.0F, 7.0F, 7.0F};
        const std::vector<float> behind{-7.0F, -1.0F, 0.0F};
        for (const DepthSlices& slices : {DepthSlices(alike), DepthSlices(behind), DepthSlices({})}) {
            for (const float depth : {-10.0F, 0.0F, 1.0F, 7.0F, 100.0F}) {
                CHECK(slices.of(depth) == 0);
            }
        }
    }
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
constexpr Rgb black{0, 0, 0};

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

// Gives the drawable a model of that many bones, each holding what follows it where it is
// stored, and has its mesh follow them: as a whole the first, or with every vertex on the first.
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

// About y.
constexpr model::Matrix half_turn{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};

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

TEST_CASE("a frame drawn without reading it back is drawn once, at the picture's size, and timed") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    int drawn = 0;
    const auto times = scene.target.draw(
        [&](VkCommandBuffer, VkExtent2D extent) {
            ++drawn;
            CHECK(extent.width == frame_size.width);
            CHECK(extent.height == frame_size.height);
        },
        blue);
    CHECK(drawn == 1);
    CHECK(times.recording > 0.0);
    CHECK(times.on_the_device.has_value() == graphics->nanoseconds_between(0, 0).has_value());
    CHECK(times.on_the_device.value_or(0.0) >= 0.0);
    CHECK(times.on_the_device.value_or(0.0) < 10'000.0);
    check_colour(scene.draw(flat_view()), 0.0F, 0.0F, background);
}

TEST_CASE("a buffer on the device holds what it was given, and the program cannot reach it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const std::array<std::uint32_t, 3> numbers{0x01234567, 0x89ABCDEF, 0x0F1E2D3C};
    const auto kept = render::on_device(*graphics, std::as_bytes(std::span(numbers)),
                                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    CHECK(kept.data() == nullptr);
    REQUIRE(kept.size() == sizeof(numbers));

    const render::Buffer read(*graphics, kept.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              render::Buffer::Memory::mapped_to_read);
    REQUIRE(read.data() != nullptr);
    graphics->run([&](VkCommandBuffer commands) {
        const VkBufferCopy all{0, 0, kept.size()};
        vkCmdCopyBuffer(commands, kept.handle(), read.handle(), 1, &all);
    });
    CHECK(std::memcmp(read.data(), numbers.data(), sizeof(numbers)) == 0);

    const auto empty = render::on_device(*graphics, {}, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    CHECK(empty.handle() != VK_NULL_HANDLE);
    CHECK(graphics->complaints() == 0);
}

TEST_CASE("what is recorded reaches the device ahead of what is run next, with the buffers it reads") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    graphics->wait_idle();
    const auto before = graphics->memory_use();
    const std::array<std::uint32_t, 3> numbers{0x01234567, 0x89ABCDEF, 0x0F1E2D3C};
    const VkBufferCopy all{0, 0, sizeof(numbers)};
    {
        const render::Buffer kept(*graphics, sizeof(numbers),
                                  VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                  render::Buffer::Memory::on_the_device);
        {
            const render::Buffer staged(*graphics, sizeof(numbers), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
            std::memcpy(staged.data(), numbers.data(), sizeof(numbers));
            graphics->record([&](VkCommandBuffer commands) {
                vkCmdCopyBuffer(commands, staged.handle(), kept.handle(), 1, &all);
            });
        }
        CHECK(graphics->memory_use().parts == before.parts + 2);

        CHECK_THROWS_AS(graphics->record([](VkCommandBuffer) { throw std::runtime_error("nothing to record"); }),
                        std::runtime_error);

        const render::Buffer read(*graphics, sizeof(numbers), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                  render::Buffer::Memory::mapped_to_read);
        graphics->run(
            [&](VkCommandBuffer commands) { vkCmdCopyBuffer(commands, kept.handle(), read.handle(), 1, &all); });
        CHECK(std::memcmp(read.data(), numbers.data(), sizeof(numbers)) == 0);
        CHECK(graphics->memory_use().parts == before.parts + 2);

        SUBCASE("what the commands that are run record on their way goes ahead of them too") {
            const std::array<std::uint32_t, 3> others{0x11111111, 0x22222222, 0x33333333};
            std::optional<render::Buffer> late;
            graphics->run([&](VkCommandBuffer commands) {
                late = render::on_device(*graphics, std::as_bytes(std::span(others)), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
                vkCmdCopyBuffer(commands, late->handle(), read.handle(), 1, &all);
            });
            CHECK(std::memcmp(read.data(), others.data(), sizeof(others)) == 0);
        }
    }
    CHECK(graphics->memory_use().parts == before.parts);
    CHECK(graphics->complaints() == 0);
}

TEST_CASE("a frame goes behind what was recorded, and what it reads lives until it is done") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    graphics->wait_idle();
    const auto before = graphics->memory_use();
    const std::array<std::uint32_t, 3> numbers{0x01234567, 0x89ABCDEF, 0x0F1E2D3C};
    const VkBufferCopy all{0, 0, sizeof(numbers)};
    const render::Buffer read(*graphics, sizeof(numbers), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              render::Buffer::Memory::mapped_to_read);

    VkCommandBufferAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate.commandPool = graphics->command_pool();
    allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate.commandBufferCount = 1;
    VkCommandBuffer frame = VK_NULL_HANDLE;
    REQUIRE(vkAllocateCommandBuffers(graphics->handle(), &allocate, &frame) == VK_SUCCESS);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &frame;
    {
        // Given to the device by what is recorded, read by the frame, and let go before either is done.
        const auto kept = render::on_device(*graphics, std::as_bytes(std::span(numbers)),
                                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        REQUIRE(vkBeginCommandBuffer(frame, &begin) == VK_SUCCESS);
        vkCmdCopyBuffer(frame, kept.handle(), read.handle(), 1, &all);
        REQUIRE(vkEndCommandBuffer(frame) == VK_SUCCESS);
        graphics->submit_frame(submit);
    }
    // The buffer, what it was filled from, and the one read into.
    CHECK(graphics->memory_use().parts == before.parts + 3);
    graphics->await_frame();
    CHECK(graphics->memory_use().parts == before.parts + 1);
    CHECK(std::memcmp(read.data(), numbers.data(), sizeof(numbers)) == 0);

    SUBCASE("and so does what is let go while the frame after it is on its way") {
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        REQUIRE(vkBeginCommandBuffer(frame, &begin) == VK_SUCCESS);
        REQUIRE(vkEndCommandBuffer(frame) == VK_SUCCESS);
        {
            const render::Buffer unused(*graphics, 64, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            graphics->submit_frame(submit);
        }
        CHECK(graphics->memory_use().parts == before.parts + 2);
        graphics->await_frame();
        CHECK(graphics->memory_use().parts == before.parts + 1);
    }
    graphics->wait_idle();
    vkFreeCommandBuffers(graphics->handle(), graphics->command_pool(), 1, &frame);
    CHECK(graphics->complaints() == 0);
}

TEST_CASE("buffers and images are parts of a few blocks of the device's memory, and give them back") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    graphics->wait_idle();
    const auto before = graphics->memory_use();
    {
        constexpr std::uint32_t of_each = 100;
        constexpr VkDeviceSize bytes = 4096;
        std::vector<render::Buffer> buffers;
        std::vector<render::Image> images;
        for (std::uint32_t i = 0; i < of_each; ++i) {
            buffers.emplace_back(*graphics, bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            buffers.emplace_back(*graphics, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 render::Buffer::Memory::on_the_device);
            images.emplace_back(*graphics, VkExtent2D{16, 16}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT);
        }
        const auto held = graphics->memory_use();
        CHECK(held.parts == before.parts + 3 * of_each);
        // One more at most for each of the three kinds of memory asked for.
        CHECK(held.blocks <= before.blocks + 3);
        CHECK(held.used >= before.used + 2 * of_each * bytes);
        CHECK(held.taken >= held.used);
    }
    const auto after = graphics->memory_use();
    CHECK(after.parts == before.parts);
    CHECK(after.used == before.used);
    CHECK(graphics->complaints() == 0);
}

TEST_CASE("a box is out of sight when all of it lies beyond one edge of the view") {
    const auto cube = [](glm::vec3 middle, float half) { return render::Box{middle - half, middle + half}; };

    SUBCASE("with perspective") {
        // From the origin along z, as wide and as high at a depth as twice the depth, from 10 to 1000 deep.
        const auto to_clip = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 10.0F, 1000.0F) *
                             glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F), glm::vec3(0.0F, 1.0F, 0.0F));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 100.0F}, 0.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, 0.0F, -100.0F}, 10.0F)));
        CHECK(render::out_of_sight(to_clip, cube({-300.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK(render::out_of_sight(to_clip, cube({300.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, -300.0F, 100.0F}, 10.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, 300.0F, 100.0F}, 10.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 2000.0F}, 10.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 4.0F}, 2.0F)));

        CHECK_FALSE(render::out_of_sight(to_clip, cube({-105.0F, 0.0F, 100.0F}, 10.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 105.0F, 100.0F}, 10.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 1000.0F}, 10.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 10.0F}, 5.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 0.0F}, 50.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 0.0F}, 5000.0F)));
        // Every corner is beyond an edge, though not all beyond the same one.
        CHECK_FALSE(render::out_of_sight(to_clip, render::Box{{-5000.0F, -1.0F, 100.0F}, {5000.0F, 1.0F, 101.0F}}));
    }
    SUBCASE("without perspective") {
        const auto to_clip = glm::orthoLH_ZO(-50.0F, 50.0F, -20.0F, 20.0F, 1.0F, 100.0F);
        CHECK_FALSE(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 50.0F}, 5.0F)));
        CHECK_FALSE(render::out_of_sight(to_clip, cube({52.0F, 0.0F, 50.0F}, 5.0F)));
        CHECK(render::out_of_sight(to_clip, cube({60.0F, 0.0F, 50.0F}, 5.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, -30.0F, 50.0F}, 5.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, 0.0F, 110.0F}, 5.0F)));
        CHECK(render::out_of_sight(to_clip, cube({0.0F, 0.0F, -10.0F}, 5.0F)));
    }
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
    SUBCASE("the vertices of a skinned mesh are drawn where their bones have them") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 0.0F, 1.0F, 0.0F, 0);
        auto drawable = one_mesh({red_texture}, mesh);
        with_bones(drawable, 2, true);
        // The right edge follows the second bone.
        drawable.meshes[0].bone_indices = {0, 0, 1, 1};
        check_colour(scene.draw(drawable), 0.5F, 0.0F, background);

        auto posture = drawable.first_posture();
        posture.skin_matrices.at(2) = shifted(1.0F);
        scene.renderer.pose(posture);
        auto drawn = scene.draw(flat_view());
        check_colour(drawn, -0.5F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.0F, red);

        scene.renderer.pose(drawable.first_posture());
        check_colour(scene.draw(flat_view()), 0.5F, 0.0F, background);
    }
    SUBCASE("a vertex goes with each of its bones by the bone's weight, with as many as eight of them") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, -0.5F, 1.0F, 0.0F, 0);
        auto drawable = one_mesh({red_texture}, mesh);
        with_bones(drawable, 10, true);
        auto& skinned = drawable.meshes[0];
        skinned.weights_per_vertex = 9;
        skinned.bone_weights.clear();
        skinned.bone_indices.clear();
        for (std::size_t vertex = 0; vertex < skinned.vertices.size(); ++vertex) {
            // The second bone has no weight and does not count as one of the eight.
            skinned.bone_weights.insert(skinned.bone_weights.end(), {32, 0, 32, 32, 32, 32, 32, 32, 31});
            skinned.bone_indices.insert(skinned.bone_indices.end(), {0, 1, 2, 3, 4, 5, 6, 7, 8});
        }
        check_colour(scene.draw(drawable), -0.75F, 0.0F, red);

        auto posture = drawable.first_posture();
        posture.skin_matrices.at(1 + 1) = shifted(50.0F);
        // The last four weights are 127 of 255 together, which takes the strip all but one unit.
        for (const std::size_t bone : {5U, 6U, 7U, 8U}) {
            posture.skin_matrices.at(1 + bone) = shifted(2.0F);
        }
        scene.renderer.pose(posture);
        const auto drawn = scene.draw(flat_view());
        check_colour(drawn, -0.75F, 0.0F, background);
        check_colour(drawn, -0.1F, 0.0F, background);
        check_colour(drawn, 0.1F, 0.0F, red);
        check_colour(drawn, 0.4F, 0.0F, red);
        check_colour(drawn, 0.6F, 0.0F, background);

        SUBCASE("a vertex that more than eight bones move is refused, and the model before stays") {
            for (std::size_t vertex = 0; vertex < skinned.vertices.size(); ++vertex) {
                skinned.bone_weights[vertex * 9 + 1] = 1;
            }
            CHECK_THROWS_AS(scene.renderer.load(drawable), render::RenderError);
            check_colour(scene.draw(flat_view()), 0.1F, 0.0F, red);
        }
    }
    SUBCASE("the light falls on a face as its bone has turned it") {
        for (const bool skinned : {false, true}) {
            CAPTURE(skinned);
            model::Mesh mesh;
            add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
            auto drawable =
                one_mesh({texture("grey", TextureTraits::TwoSided, picture(1, 1, {200, 200, 200, 255}))}, mesh);
            with_bones(drawable, 1, skinned);
            scene.renderer.load(drawable);
            auto view = flat_view();
            view.ambient = glm::vec3(0.5F);
            view.light_colour = glm::vec3(0.5F);
            view.light_direction = {0.0F, 0.0F, -1.0F};
            check_colour(scene.draw(view), 0.0F, 0.0F, {200, 200, 200});

            auto posture = drawable.first_posture();
            // The face shows its back to the light.
            posture.skin_matrices.at(1) = half_turn;
            scene.renderer.pose(posture);
            check_colour(scene.draw(view), 0.0F, 0.0F, {100, 100, 100});
        }
    }
    SUBCASE("blended triangles are ordered by where the posture has them") {
        const auto halves = picture(2, 1, {255, 0, 0, 128, 0, 255, 0, 128});
        const std::array<float, 2> in_red{0.25F, 0.5F};
        const std::array<float, 2> in_green{0.75F, 0.5F};
        model::Mesh mesh;
        // A plain corner first, so that the blended batch does not start at the first vertex. Then
        // two triangles stored with their backs to the camera, the red one nearer.
        mesh.vertices = {{{0.8F, -1, 2}, {0, 0, 1}, in_red}, {{1, -0.8F, 2}, {0, 0, 1}, in_red},
                         {{1, -1, 2}, {0, 0, 1}, in_red},    {{-1, -1, 1}, {0, 0, 1}, in_red},
                         {{1, 1, 1}, {0, 0, 1}, in_red},     {{-1, 1, 1}, {0, 0, 1}, in_red},
                         {{-1, -1, 3}, {0, 0, 1}, in_green}, {{1, 1, 3}, {0, 0, 1}, in_green},
                         {{-1, 1, 3}, {0, 0, 1}, in_green}};
        mesh.indices = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        mesh.batches = {{0, 3, 1}, {3, 6, 0}};
        auto drawable = one_mesh({texture("glass", TextureTraits::Blended, halves), red_texture}, mesh);
        with_bones(drawable, 1, false);
        check_colour(scene.draw(drawable), -0.5F, 0.5F, background);
        // Half a turn brings the green one nearer, so that the red goes over it.
        auto turned = drawable.first_posture();
        turned.skin_matrices.at(1) = half_turn;
        const auto draw_placed_turned = [&]() {
            const ModelRenderer::Placed placed{0, glm::mat4(1.0F), std::nullopt, &turned};
            return scene.target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.renderer.draw(commands, extent, flat_view(), std::span(&placed, 1));
                },
                blue);
        };

        SUBCASE("a rigid mesh by its placement") {
            check_colour(draw_placed_turned(), 0.5F, 0.5F, {128, 64, 64});
            scene.renderer.pose(turned);
            check_colour(scene.draw(flat_view()), 0.5F, 0.5F, {128, 64, 64});
        }
        SUBCASE("a skinned mesh by its skinned vertices") {
            with_bones(drawable, 1, true);
            scene.renderer.load(drawable);
            check_colour(draw_placed_turned(), 0.5F, 0.5F, {128, 64, 64});
            check_colour(scene.draw(flat_view()), -0.5F, 0.5F, background);
            scene.renderer.pose(turned);
            check_colour(scene.draw(flat_view()), 0.5F, 0.5F, {128, 64, 64});
        }
    }
    SUBCASE("a posture of another model is refused, and the model stays as it was") {
        model::Mesh mesh;
        add_rectangle(mesh, -1.0F, -1.0F, 1.0F, 1.0F, 0.0F, 0);
        auto drawable = one_mesh({red_texture}, mesh);
        with_bones(drawable, 1, true);
        scene.renderer.load(drawable);
        const auto refused = [&](const model::Posture& posture) {
            CHECK_THROWS_AS(scene.renderer.pose(posture), render::RenderError);
            check_colour(scene.draw(flat_view()), 0.0F, 0.0F, red);
        };
        refused({});
        auto posture = drawable.first_posture();
        posture.skin_matrices.pop_back();
        refused(posture);
        posture = drawable.first_posture();
        posture.skin_matrices.push_back(model::identity);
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
    const auto square = [](std::uint8_t r, std::uint8_t g, bool skinned = false, float half = 0.25F) {
        model::Mesh mesh;
        add_rectangle(mesh, -half, -half, half, half, 0.0F, 0);
        auto drawable = one_mesh({texture("paint", 0, picture(1, 1, {r, g, 0, 255}))}, mesh);
        with_bones(drawable, 1, skinned);
        return drawable;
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
    // A rigid one and a skinned one.
    CHECK(scene.renderer.add(square(255, 0)) == 0);
    CHECK(scene.renderer.add(square(0, 255, true)) == 1);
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
        posture.skin_matrices.at(1) = shifted(0.5F);
        scene.renderer.pose(std::move(posture), 1);
        const auto moved = draw({at(0, 0.0F, 0.0F), at(1, 0.0F, 0.0F)});
        check_colour(moved, -0.15F, 0.0F, red);
        check_colour(moved, 0.6F, 0.0F, green);
        CHECK_THROWS_AS(scene.renderer.pose(scene.renderer.drawable(1).first_posture(), 2), render::RenderError);
    }
    SUBCASE("a model placed with a posture stands in it, and its other copies as they stood") {
        for (const bool skinned : {false, true}) {
            CAPTURE(skinned);
            const auto model = scene.renderer.add(square(255, 255, skinned));
            const Rgb yellow{255, 255, 0};
            auto to_the_right = scene.renderer.drawable(model).first_posture();
            to_the_right.skin_matrices.at(1) = shifted(0.5F);
            auto to_the_left = to_the_right;
            to_the_left.skin_matrices.at(1) = shifted(-0.5F);
            auto first = at(model, 0.0F, 0.5F);
            first.posture = &to_the_right;
            auto second = at(model, 0.0F, 0.0F);
            auto third = at(model, 0.0F, -0.5F);
            third.posture = &to_the_left;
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
    SUBCASE("a copy is left out when the sphere around its model is out of sight") {
        // The sphere around a square of half a unit reaches 0.354 from its middle.
        const std::vector<ModelRenderer::Placed> placed{at(0, -0.5F, 0.5F),  at(1, 3.0F, 0.0F),
                                                        at(0, 1.2F, 0.8F),   at(1, 0.0F, -1.4F),
                                                        at(1, 1.9F, -0.6F, 4.0F)};
        const std::vector<bool> expected{true, false, true, false, true};
        CHECK(scene.renderer.in_sight(flat_view(), placed) == expected);
        const auto edge = draw(placed);
        CHECK(scene.renderer.drawn() == 3);
        check_colour(edge, -0.5F, 0.5F, red);
        // What reaches over the edge of the picture is drawn up to it.
        check_colour(edge, 0.97F, 0.8F, red);
        check_colour(edge, 0.9F, 0.8F, background);
        // The one four times its size, whose middle is far outside.
        check_colour(edge, 0.95F, -0.5F, green);
        check_colour(edge, 0.8F, -0.5F, background);

        draw({});
        CHECK(scene.renderer.drawn() == 0);

        SUBCASE("too near or too far as well") {
            auto near = at(0, 0.0F, 0.0F);
            near.placement = glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, -5.5F});
            auto far = at(0, 0.0F, 0.0F);
            far.placement = glm::translate(glm::mat4(1.0F), {0.0F, 0.0F, 16.0F});
            const std::vector<ModelRenderer::Placed> deep{near, at(1, 0.0F, 0.0F), far};
            CHECK(scene.renderer.in_sight(flat_view(), deep) == std::vector<bool>{false, true, false});
            check_colour(draw(deep), 0.0F, 0.0F, green);
            CHECK(scene.renderer.drawn() == 1);
        }
        SUBCASE("by where the model was posed") {
            auto posture = scene.renderer.drawable(1).first_posture();
            posture.skin_matrices.at(1) = shifted(0.5F);
            scene.renderer.pose(std::move(posture), 1);
            const std::vector<ModelRenderer::Placed> posed{at(1, 0.9F, 0.5F), at(1, -1.7F, -0.5F)};
            CHECK(scene.renderer.in_sight(flat_view(), posed) == std::vector<bool>{false, true});
            const auto moved = draw(posed);
            CHECK(scene.renderer.drawn() == 1);
            check_colour(moved, 0.9F, 0.5F, background);
            check_colour(moved, -0.97F, -0.5F, green);
        }
        SUBCASE("but not a copy in a posture of its own, which is drawn wherever it is") {
            auto to_the_left = scene.renderer.drawable(1).first_posture();
            to_the_left.skin_matrices.at(1) = shifted(-2.0F);
            auto own = at(1, 2.5F, 0.0F);
            own.posture = &to_the_left;
            const std::vector<ModelRenderer::Placed> with_its_own{own, at(1, 2.5F, 0.5F)};
            CHECK(scene.renderer.in_sight(flat_view(), with_its_own) == std::vector<bool>{true, false});
            const auto shown = draw(with_its_own);
            CHECK(scene.renderer.drawn() == 1);
            check_colour(shown, 0.5F, 0.0F, green);
            check_colour(shown, 0.5F, 0.5F, background);
        }
    }
    SUBCASE("many copies of two models, each at its own place") {
        constexpr int side = 8;
        const auto middle_of = [](int cell) { return (static_cast<float>(cell) + 0.5F) / side * 2.0F - 1.0F; };
        const auto is_red = [](int row, int column) { return (row + column) % 2 == 0; };
        const auto check_grid = [&](const formats::Picture& grid, const auto& colour_of) {
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    check_colour(grid, middle_of(column), middle_of(row), colour_of(row, column));
                }
            }
        };
        std::vector<ModelRenderer::Placed> grid;
        for (int row = 0; row < side; ++row) {
            for (int column = 0; column < side; ++column) {
                grid.push_back(at(is_red(row, column) ? 0 : 1, middle_of(column), middle_of(row), 0.4F));
                // As deep as it is far to the right, so that the copies of a model are not all about as far.
                grid.back().placement[3][2] = static_cast<float>(column);
            }
        }

        SUBCASE("in the light of the view") {
            check_grid(draw(grid), [&](int row, int column) { return is_red(row, column) ? red : green; });
            CHECK(scene.renderer.drawn() == grid.size());
        }
        SUBCASE("each in a lighting of its own") {
            const auto shade = [](int row, int column) { return static_cast<float>(row * side + column + 1) / 64.0F; };
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    // Every third one stays in the light of the view.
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
        SUBCASE("each in a posture of its own") {
            // Every fifth one stays. Of the others, those in even columns stand a row higher than
            // they are placed and those in odd columns two rows, and nearer than those that stay.
            const auto rows_up = [](int row, int column) {
                return (row * side + column) % 5 == 0 ? 0 : 1 + column % 2;
            };
            std::vector<model::Posture> postures(grid.size());
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    const auto i = static_cast<std::size_t>(row * side + column);
                    postures[i] = scene.renderer.drawable(grid[i].model).first_posture();
                    if (const int up = rows_up(row, column); up != 0) {
                        const float in_the_model = static_cast<float>(up) * 2.0F / side / 0.4F;
                        postures[i].skin_matrices.at(1) =
                            model::Matrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, in_the_model, -0.25F, 1};
                        grid[i].posture = &postures[i];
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
    SUBCASE("copies in postures of their own, more than one draw makes, before copies of a smaller model") {
        const auto small = scene.renderer.add(square(255, 255, false, 0.1F));
        const Rgb yellow{255, 255, 0};
        constexpr int in_a_row = 6;
        const auto x_of = [](int column) { return (static_cast<float>(column) + 0.5F) / in_a_row * 2.0F - 1.0F; };
        std::vector<ModelRenderer::Placed> placed;
        std::vector<model::Posture> postures(11, scene.renderer.drawable(0).first_posture());
        for (int i = 0; i < 11; ++i) {
            placed.push_back(at(0, x_of(i % in_a_row), i < in_a_row ? 0.75F : 0.25F, 0.4F));
            placed.back().posture = &postures[static_cast<std::size_t>(i)];
        }
        for (int i = 0; i < 2 * in_a_row; ++i) {
            placed.push_back(at(small, x_of(i % in_a_row), i < in_a_row ? -0.25F : -0.75F));
        }
        const auto seen = draw(placed);
        for (int i = 0; i < 2 * in_a_row; ++i) {
            CAPTURE(i);
            check_colour(seen, x_of(i % in_a_row), i < in_a_row ? 0.75F : 0.25F, i < 11 ? red : background);
            check_colour(seen, x_of(i % in_a_row), i < in_a_row ? -0.25F : -0.75F, yellow);
            // Beside a small one, where the larger model would reach.
            check_colour(seen, x_of(i % in_a_row) + 0.13F, i < in_a_row ? -0.25F : -0.75F, background);
        }
    }
    SUBCASE("what is nearer covers what is farther, in whichever order they are placed") {
        const auto deep = [&](std::size_t model, float x, float depth) {
            auto copy = at(model, x, 0.0F);
            copy.placement[3][2] = depth;
            return copy;
        };
        // Three that overlap, a red one before a green one before a red one, and beside them the same from behind.
        std::vector<ModelRenderer::Placed> stacked{deep(0, -0.6F, 6.0F), deep(1, -0.5F, 1.0F), deep(0, -0.4F, 0.2F),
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
    SUBCASE("a posture of another model is refused before anything is drawn") {
        model::Posture of_another = scene.renderer.drawable(0).first_posture();
        of_another.skin_matrices.push_back(model::identity);
        auto wrong = at(0, 0.0F, 0.0F);
        wrong.posture = &of_another;
        const std::vector<ModelRenderer::Placed> placed{at(1, 0.0F, 0.0F), wrong};
        CHECK_THROWS_AS(scene.renderer.draw(VK_NULL_HANDLE, frame_size, flat_view(), placed), render::RenderError);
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

TEST_CASE("a copy whose placement mirrors its model shows the faces that the model shows, the other way round") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const std::array<float, 2> in_red{0.25F, 0.5F};
    const Rgb glass_over_the_background{128, 0, 127};
    for (const bool skinned : {false, true}) {
        CAPTURE(skinned);
        // From the top down: a face that is drawn, one that turns the other way, and the same two blended.
        model::Mesh mesh;
        add_rectangle(mesh, 0.2F, 0.5F, 0.8F, 0.9F, 0.0F, 0);
        add_rectangle(mesh, 0.2F, 0.05F, 0.8F, 0.4F, 0.0F, 0, false);
        add_rectangle(mesh, 0.2F, -0.4F, 0.8F, -0.05F, 0.0F, 1, true, in_red, in_red);
        add_rectangle(mesh, 0.2F, -0.9F, 0.8F, -0.5F, 0.0F, 1, false, in_red, in_red);
        auto drawable = one_mesh({texture("red", 0, picture(1, 1, {255, 0, 0, 255})),
                                  texture("glass", TextureTraits::Blended,
                                          picture(2, 1, {255, 0, 0, 128, 0, 255, 0, 128}))}, mesh);
        with_bones(drawable, 1, skinned);
        Scene scene(*graphics);
        scene.renderer.load(std::move(drawable));
        const auto draw = [&scene](const std::vector<ModelRenderer::Placed>& placed) {
            return scene.target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.renderer.draw(commands, extent, flat_view(), placed);
                },
                blue);
        };
        const auto check_side = [&](const formats::Picture& drawn, float x, bool there) {
            check_colour(drawn, x, 0.7F, there ? red : background);
            check_colour(drawn, x, 0.22F, background);
            check_colour(drawn, x, -0.22F, there ? glass_over_the_background : background);
            check_colour(drawn, x, -0.7F, background);
        };
        const ModelRenderer::Placed as_stored{0, glm::mat4(1.0F)};
        const ModelRenderer::Placed turned_round{0, glm::scale(glm::mat4(1.0F), {-1.0F, 1.0F, 1.0F})};

        auto drawn = draw({as_stored});
        check_side(drawn, 0.5F, true);
        check_side(drawn, -0.5F, false);
        drawn = draw({turned_round});
        check_side(drawn, 0.5F, false);
        check_side(drawn, -0.5F, true);
        // Copies of both kinds in one frame, in either order.
        drawn = draw({as_stored, turned_round});
        check_side(drawn, 0.5F, true);
        check_side(drawn, -0.5F, true);
        drawn = draw({turned_round, as_stored});
        check_side(drawn, 0.5F, true);
        check_side(drawn, -0.5F, true);
    }
}

TEST_CASE("a thing that a body holds is drawn at the body's bone, as the body is placed and as it stands") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const auto square = [](std::uint8_t r, std::uint8_t g) {
        model::Mesh mesh;
        add_rectangle(mesh, -0.1F, -0.1F, 0.1F, 0.1F, 0.0F, 0);
        return one_mesh({texture("paint", 0, picture(1, 1, {r, g, 0, 255}))}, mesh);
    };
    // A red body whose hand is right of it and above, comes down in a second and goes back in the next.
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
    const auto draw = [&scene](const std::vector<ModelRenderer::Placed>& placed) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, flat_view(), placed);
            },
            blue);
    };
    CHECK(scene.renderer.posture(0).bones.size() == 2);
    CHECK(scene.renderer.posture(1).bones.empty());

    ModelRenderer::Placed standing{0, glm::mat4(1.0F)};
    SUBCASE("where the bone is in the body's posture") {
        const auto held = scene.renderer.held(standing, 1, 1, 1.0F);
        CHECK(held.model == 1);
        CHECK(held.posture == nullptr);
        CHECK(held.placement == glm::translate(glm::mat4(1.0F), {0.5F, 0.25F, 0.0F}));
        auto drawn = draw({standing, held});
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.5F, 0.25F, green);
        check_colour(drawn, 0.5F, -0.25F, background);
        CHECK(scene.renderer.held(standing, 1, 0, 1.0F).placement == glm::mat4(1.0F));

        scene.renderer.pose(body.posture(&lowering, 1.0F));
        drawn = draw({standing, scene.renderer.held(standing, 1, 1, 1.0F)});
        check_colour(drawn, 0.5F, 0.25F, background);
        check_colour(drawn, 0.5F, -0.25F, green);
    }
    SUBCASE("or in the posture that the copy of the body has of its own") {
        const auto lowered = body.posture(&lowering, 1.0F);
        standing.posture = &lowered;
        const auto held = scene.renderer.held(standing, 1, 1, 1.0F);
        CHECK(held.posture == nullptr);
        const auto drawn = draw({standing, held});
        check_colour(drawn, 0.5F, 0.25F, background);
        check_colour(drawn, 0.5F, -0.25F, green);
    }
    SUBCASE("through the body's placement, and as large against the body as it is said to be") {
        const ModelRenderer::Placed placed{
            0, glm::scale(glm::translate(glm::mat4(1.0F), {-0.3F, 0.1F, 0.0F}), glm::vec3(2.0F))};
        auto drawn = draw({placed, scene.renderer.held(placed, 1, 1, 0.5F)});
        check_colour(drawn, -0.3F, 0.1F, red);
        check_colour(drawn, 0.7F, 0.6F, green);
        check_colour(drawn, 0.85F, 0.6F, background);
        check_colour(drawn, 0.7F, 0.75F, background);
        drawn = draw({placed, scene.renderer.held(placed, 1, 1, 1.0F)});
        check_colour(drawn, 0.85F, 0.6F, green);
        check_colour(drawn, 0.7F, 0.75F, green);
    }
    SUBCASE("on the other side of a body that is mirrored, with the faces it shows") {
        const ModelRenderer::Placed turned_round{0, glm::scale(glm::mat4(1.0F), {-1.0F, 1.0F, 1.0F})};
        const auto held = scene.renderer.held(turned_round, 1, 1, 1.0F);
        CHECK(glm::determinant(glm::mat3(held.placement)) < 0.0F);
        const auto drawn = draw({turned_round, held});
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, -0.5F, 0.25F, green);
        check_colour(drawn, 0.5F, 0.25F, background);
    }
    SUBCASE("in the body's lighting") {
        render::Lighting dim;
        dim.ambient = glm::vec3(0.5F);
        standing.lighting = dim;
        const auto held = scene.renderer.held(standing, 1, 1, 1.0F);
        REQUIRE(held.lighting.has_value());
        const auto drawn = draw({standing, held});
        check_colour(drawn, 0.0F, 0.0F, {128, 0, 0});
        check_colour(drawn, 0.5F, 0.25F, {0, 128, 0});
    }
    SUBCASE("and not at a bone that the body does not have, nor on a body that is not loaded") {
        CHECK_THROWS_WITH_AS(scene.renderer.held(standing, 1, 2, 1.0F), "a bone that the body does not have",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.held({1, glm::mat4(1.0F)}, 0, 0, 1.0F),
                             "a bone that the body does not have", render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.held({2, glm::mat4(1.0F)}, 1, 0, 1.0F), "a model that is not loaded",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.posture(2), "a model that is not loaded", render::RenderError);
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

TEST_CASE("copies in the sun each have a light of their own from it, by their ball and their shade") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    model::Mesh mesh;
    add_rectangle(mesh, -0.25F, -0.25F, 0.25F, 0.25F, 0.0F, 0);
    const auto paint = texture("paint", 0, picture(1, 1, {200, 100, 50, 255}));
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({paint}, mesh));
    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    view.light_direction = straight_at_the_wall;
    // A copy's light stands before the middle of its ball, a unit and the ball's radius from it,
    // and reaches four radii.
    const glm::vec3 toward_the_eye{0.0F, 0.0F, -1.0F};
    view.sun = render::Sun{toward_the_eye, toward_the_eye, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F, 0.0F};
    const auto draw = [&](const std::vector<ModelRenderer::Placed>& placed) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, view, placed);
            },
            blue);
    };
    // Over the middle of the pixel that is read at the copy's place.
    const auto at = [](float x, float y, float radius, float shade) {
        ModelRenderer::Placed copy{0, glm::translate(glm::mat4(1.0F), {x, y, 0.0F})};
        copy.in_the_sun = {{x + to_pixel_middle, y - to_pixel_middle, 0.0F}, radius, shade};
        return copy;
    };

    // Two of four units are left of the first's light, three of eight of the second's, and the
    // third stands in half the light of the first.
    const std::vector<ModelRenderer::Placed> copies{at(-0.5F, 0.5F, 1.0F, 1.0F), at(0.5F, 0.5F, 2.0F, 1.0F),
                                                    at(-0.5F, -0.5F, 1.0F, 0.5F), at(0.5F, -0.5F, 1.0F, 0.0F)};
    auto drawn = draw(copies);
    CHECK(scene.renderer.drawn() == 4);
    check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.5F, {125, 63, 31});
    check_colour(drawn, -0.5F, -0.5F, {50, 25, 13});
    check_colour(drawn, 0.5F, -0.5F, {0, 0, 0});

    SUBCASE("the light falls off from where it stands, and lights a face by how it faces it") {
        // Half a unit to the side of the ball's middle.
        auto aside = at(0.0F, 0.0F, 1.0F, 1.0F);
        aside.in_the_sun->centre.x += 0.5F;
        // 2.0616 units from the light, which leaves 0.4846 of it, at a slant of 0.9701.
        check_colour(draw({aside}), 0.0F, 0.0F, {94, 47, 24});
    }
    SUBCASE("the ambient light of the sun dims with the shade, and what lifts it grows with the light") {
        view.sun->colour = glm::vec3(0.0F);
        view.sun->ambient = {0.5F, 0.25F, 0.0F};
        drawn = draw(copies);
        check_colour(drawn, -0.5F, 0.5F, {100, 25, 0});
        check_colour(drawn, -0.5F, -0.5F, {50, 13, 0});
        view.sun->lift_in_shade = 0.125F;
        view.sun->lift_by_light = 0.25F;
        drawn = draw(copies);
        check_colour(drawn, -0.5F, 0.5F, {175, 63, 19});
        check_colour(drawn, -0.5F, -0.5F, {100, 38, 13});
        check_colour(drawn, 0.5F, -0.5F, {25, 13, 6});
        // No more than all of it is added, and no more than the full light comes of it.
        view.sun->lift_in_shade = 3.0F;
        check_colour(draw(copies), 0.5F, -0.5F, {200, 100, 50});
    }
    SUBCASE("the light of a small ball still reaches one unit") {
        view.sun->raised = glm::vec3(0.0F);
        check_colour(draw({at(0.0F, 0.0F, 0.125F, 1.0F)}), 0.0F, 0.0F, {175, 88, 44});
    }
    SUBCASE("a copy in the sun looks as one whose lighting is the light the sun makes for it") {
        view.sun->colour = {1.0F, 0.75F, 0.5F};
        view.sun->ambient = {0.25F, 0.125F, 0.0F};
        view.sun->lift_in_shade = 0.0625F;
        auto in_the_sun = at(-0.5F, 0.0F, 1.5F, 0.75F);
        in_the_sun.in_the_sun->centre += glm::vec3(0.25F, -0.125F, 0.0F);
        // A unit to the right, and its light as much.
        const std::vector<render::Light> made{
            {in_the_sun.in_the_sun->centre + glm::vec3(1.0F, 0.0F, -2.5F), 6.0F, {0.75F, 0.5625F, 0.375F}}};
        ModelRenderer::Placed lit{0, glm::translate(glm::mat4(1.0F), {0.5F, 0.0F, 0.0F})};
        lit.lighting = render::Lighting{made, {0.25F, 0.15625F, 0.0625F}, {}};
        drawn = draw({in_the_sun, lit});
        for (const auto& [x, y] : {std::pair{-0.5F, 0.0F}, std::pair{-0.7F, 0.2F}, std::pair{-0.3F, -0.2F}}) {
            const auto own = colour_at(drawn, x, y);
            CHECK(own != background);
            check_colour(drawn, x + 1.0F, y, own);
        }
    }
    SUBCASE("a copy with lighting of its own keeps it, and one that is not in the sun has the light of the view") {
        const std::vector<render::Light> red_light{{straight_at_the_wall, 0.0F, {1.0F, 0.0F, 0.0F}}};
        auto with_its_own = at(0.5F, 0.5F, 1.0F, 1.0F);
        with_its_own.lighting = render::Lighting{red_light, {}, {}};
        const ModelRenderer::Placed in_the_view{0, glm::translate(glm::mat4(1.0F), {0.5F, -0.5F, 0.0F})};
        drawn = draw({at(-0.5F, 0.5F, 1.0F, 1.0F), with_its_own, in_the_view, at(-0.5F, -0.5F, 1.0F, 0.5F)});
        check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
        check_colour(drawn, 0.5F, 0.5F, {200, 0, 0});
        check_colour(drawn, 0.5F, -0.5F, {150, 75, 38});
        check_colour(drawn, -0.5F, -0.5F, {50, 25, 13});
    }
    SUBCASE("in a view without a sun every copy has the light of the view") {
        view.sun.reset();
        drawn = draw(copies);
        for (const auto& [x, y] : {std::pair{-0.5F, 0.5F}, std::pair{0.5F, 0.5F}, std::pair{0.5F, -0.5F}}) {
            check_colour(drawn, x, y, {150, 75, 38});
        }
    }
    SUBCASE("many copies in the sun are each drawn in their own") {
        std::vector<ModelRenderer::Placed> crowd;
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
    SUBCASE("a skinned mesh, a mesh in a posture of its own and a blended one are lit by it as well") {
        auto skinned = one_mesh({paint}, mesh);
        with_bones(skinned, 2, true);
        auto rigid = one_mesh({paint}, mesh);
        with_bones(rigid, 2, false);
        const auto moved_right = [&](const model::Drawable& drawable) {
            auto posture = drawable.first_posture();
            for (auto& matrix : posture.skin_matrices) {
                matrix = shifted(1.0F);
            }
            return posture;
        };
        const auto rigid_posture = moved_right(rigid);
        const auto pane = texture("glass", TextureTraits::Blended, picture(1, 1, {200, 100, 50, 255}));
        const auto glass = one_mesh({pane}, mesh);
        const auto of = [&](std::size_t model, float x, float y, float radius, float shade) {
            auto copy = at(x, y, radius, shade);
            copy.model = model;
            return copy;
        };
        const auto skinned_model = scene.renderer.add(skinned);
        const auto rigid_model = scene.renderer.add(rigid);
        const auto glass_model = scene.renderer.add(glass);

        // The one in a posture of its own stands a unit to the left of where the posture shows it.
        auto in_a_posture = of(rigid_model, -0.5F, -0.5F, 1.0F, 0.5F);
        in_a_posture.placement = glm::translate(glm::mat4(1.0F), {-1.5F, -0.5F, 0.0F});
        in_a_posture.posture = &rigid_posture;
        // One more in that posture, which is not in the sun.
        ModelRenderer::Placed out_of_the_sun{rigid_model, glm::translate(glm::mat4(1.0F), {-1.0F, 0.75F, 0.0F})};
        out_of_the_sun.posture = &rigid_posture;
        drawn = draw({of(skinned_model, -0.5F, 0.5F, 1.0F, 1.0F), of(skinned_model, 0.5F, 0.5F, 2.0F, 0.5F),
                      in_a_posture, of(glass_model, 0.5F, -0.5F, 2.0F, 0.5F), of(glass_model, 0.0F, 0.0F, 1.0F, 1.0F),
                      out_of_the_sun});
        check_colour(drawn, 0.0F, 0.75F, {150, 75, 38});
        check_colour(drawn, -0.5F, 0.5F, {100, 50, 25});
        check_colour(drawn, 0.5F, 0.5F, {63, 31, 16});
        check_colour(drawn, -0.5F, -0.5F, {50, 25, 13});
        check_colour(drawn, 0.5F, -0.5F, {63, 31, 16});
        check_colour(drawn, 0.0F, 0.0F, {100, 50, 25});
    }
}

// What is seen at the upper left of a square, at its upper right, its lower left and its lower right.
using Quarters = std::array<Rgb, 4>;
constexpr Quarters upright_quarters{red, green, white, black};
constexpr Quarters rolled_to_the_left{green, black, red, white};
constexpr Quarters rolled_to_the_right{white, red, black, green};

// Red and green above white and black, each two pixels wide and high.
formats::Picture four_quarters() {
    formats::Picture quarters{4, 4, true, {}};
    for (std::size_t y = 0; y < 4; ++y) {
        for (std::size_t x = 0; x < 4; ++x) {
            const Rgb colour = upright_quarters[y / 2 * 2 + x / 2];
            for (const int part : {colour[0], colour[1], colour[2], 255}) {
                quarters.rgba.push_back(static_cast<std::byte>(part));
            }
        }
    }
    return quarters;
}

// A square of that side about `middle` shows the colours in the middles of its quarters, and
// nothing past its sides.
void check_quarters(const formats::Picture& drawn, glm::vec2 middle, float side, const Quarters& colours) {
    const float quarter = side / 4.0F;
    check_colour(drawn, middle.x - quarter, middle.y + quarter, colours[0]);
    check_colour(drawn, middle.x + quarter, middle.y + quarter, colours[1]);
    check_colour(drawn, middle.x - quarter, middle.y - quarter, colours[2]);
    check_colour(drawn, middle.x + quarter, middle.y - quarter, colours[3]);
    const float past = side / 2.0F + 0.05F;
    check_colour(drawn, middle.x - past, middle.y, background);
    check_colour(drawn, middle.x + past, middle.y, background);
    check_colour(drawn, middle.x, middle.y + past, background);
    check_colour(drawn, middle.x, middle.y - past, background);
}

constexpr model::Matrix moved_to(float x, float y, float z) {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
}

// A model of bones that are stored at `places`, with a leaf of that side and picture at each,
// none of them ahead of the wind.
model::Drawable leafy(std::initializer_list<glm::vec3> places, float side, formats::Picture leaf) {
    model::Drawable drawable;
    drawable.models = {{"tree", {}}};
    for (const auto& place : places) {
        formats::Gr2Transform there;
        there.position = {place.x, place.y, place.z};
        drawable.models[0].bones.push_back({"LeafBase" + std::to_string(drawable.models[0].bones.size()), std::nullopt,
                                            there, moved_to(-place.x, -place.y, -place.z)});
    }
    drawable.add_leaves({"leaf", std::move(leaf), side});
    for (auto& made : drawable.leaves) {
        made.lead = 0.0F;
    }
    return drawable;
}

// As `flat_view`, from `eye` towards the origin, with `up` towards the top of the picture.
render::View flat_view_from(glm::vec3 eye, glm::vec3 up = {0.0F, 1.0F, 0.0F}) {
    auto view = flat_view();
    view.eye = eye;
    view.camera = glm::lookAtLH(eye, glm::vec3(0.0F), up);
    return view;
}

TEST_CASE("a leaf is a square that shows its picture upright to the eye, where its bone is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    const auto draw = [&](const std::vector<ModelRenderer::Placed>& placed, const render::View& view = flat_view()) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, placed); },
            blue);
    };

    SUBCASE("of the side it is given, with the first row of its picture at the top") {
        const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        check_quarters(drawn, {0.0F, 0.0F}, 1.0F, upright_quarters);
        check_colour(drawn, -0.36F, 0.36F, red);
        check_colour(drawn, 0.36F, -0.36F, black);
    }
    SUBCASE("where its bone is stored, and where a posture has the bone") {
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

        scene.renderer.pose(drawable.posture(&rise, 1.0F));
        drawn = scene.draw(flat_view());
        check_quarters(drawn, {-0.5F, 0.5F}, 0.5F, upright_quarters);
        check_quarters(drawn, {0.5F, 0.5F}, 0.5F, upright_quarters);
        check_colour(drawn, 0.5F, -0.5F, background);
    }
    SUBCASE("however its model is turned, and as large as its model is placed") {
        scene.renderer.load(leafy({{-1.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        const auto half_as_large = glm::scale(glm::mat4(1.0F), glm::vec3(0.5F));
        check_quarters(draw({{0, half_as_large}}), {-0.5F, 0.0F}, 0.5F, upright_quarters);
        const auto turned_round = glm::rotate(glm::mat4(1.0F), std::numbers::pi_v<float>, glm::vec3(0.0F, 1.0F, 0.0F));
        check_quarters(draw({{0, turned_round * half_as_large}}), {0.5F, 0.0F}, 0.5F, upright_quarters);
        const auto moved = glm::translate(glm::mat4(1.0F), {1.0F, 0.5F, 0.0F});
        check_quarters(draw({{0, moved * half_as_large}}), {0.5F, 0.5F}, 0.5F, upright_quarters);
    }
    SUBCASE("in the game's axes, where what a file has along z is up") {
        auto view = flat_view();
        view.world = ModelRenderer::upright();
        const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.5F}}, 0.5F, four_quarters()), view);
        check_quarters(drawn, {0.0F, 0.5F}, 0.5F, upright_quarters);
    }
    SUBCASE("from wherever it is seen that is not nearly above or below it") {
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        const glm::vec3 from_the_right{5.0F, 0.0F, 0.0F};
        const glm::vec3 from_behind{0.0F, 0.0F, 5.0F};
        const glm::vec3 from_above_to_the_left{-3.0F, 3.0F, 3.0F};
        for (const glm::vec3 eye : {from_the_right, from_behind, from_above_to_the_left}) {
            CAPTURE(eye.x);
            CAPTURE(eye.z);
            const auto drawn = scene.draw(flat_view_from(eye));
            check_quarters(drawn, {0.0F, 0.0F}, 1.0F, upright_quarters);
            // As wide and as high as from the front: it is turned to the eye, not only about the upright.
            check_colour(drawn, -0.36F, 0.36F, red);
            check_colour(drawn, 0.36F, -0.36F, black);
        }
    }
    SUBCASE("from nearly above or below, its top is to the north, and its right is to the right of that") {
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        const glm::vec3 north{0.0F, 0.0F, 1.0F};
        // Seen with the north at the top of the picture, from this far east of the way straight
        // down, as a part of the way to the leaf.
        const auto from_above = [&](float east) {
            return flat_view_from(5.0F * glm::vec3(-east, std::sqrt(1.0F - east * east), 0.0F), north);
        };
        check_quarters(scene.draw(from_above(0.0F)), {0.0F, 0.0F}, 1.0F, upright_quarters);
        // The game takes the other way of standing it up once the square of that part is 0.1.
        check_quarters(scene.draw(from_above(0.3F)), {0.0F, 0.0F}, 1.0F, upright_quarters);
        check_quarters(scene.draw(from_above(0.33F)), {0.0F, 0.0F}, 1.0F, rolled_to_the_right);
        // From below, the right of the picture is to the left.
        const Quarters upside_down{black, white, green, red};
        check_quarters(scene.draw(flat_view_from({0.0F, -5.0F, 0.0F}, north)), {0.0F, 0.0F}, 1.0F, upside_down);
    }
}

TEST_CASE("the wind rolls a leaf about its middle and slides it along its sides") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    auto view = flat_view();

    SUBCASE("to the left and up and to the right while the sway is one way, and back while it is the other") {
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, four_quarters()));
        // A quarter of the way through the sway, where it is at its height: a slide of 0.05 of
        // the side to the right and of 0.033 up.
        view.leaves = {0.0F, 256.0F};
        check_quarters(scene.draw(view), {0.05F, 0.033F}, 1.0F, upright_quarters);
        // With a roll of a quarter turn.
        view.leaves = {256.0F, 256.0F};
        check_quarters(scene.draw(view), {0.05F, 0.033F}, 1.0F, rolled_to_the_left);
        view.leaves = {256.0F, 768.0F};
        check_quarters(scene.draw(view), {-0.05F, -0.033F}, 1.0F, rolled_to_the_right);
        // Where the sway turns round, the leaf is as it is in no wind.
        view.leaves = {256.0F, 512.0F};
        check_quarters(scene.draw(view), {0.0F, 0.0F}, 1.0F, upright_quarters);
        view.leaves = {256.0F, 1024.0F};
        check_quarters(scene.draw(view), {0.0F, 0.0F}, 1.0F, upright_quarters);
    }
    SUBCASE("by 0.05 of its side along its width and 0.033 along its height") {
        // 1.6 wide and high, so that it slides by 2.6 pixels and by 1.7.
        scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 1.6F, four_quarters()));
        const auto shows = [](const formats::Picture& drawn, float x, float y) {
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
    SUBCASE("a leaf is as far through the sway as the wind is and as it is ahead of the wind") {
        auto drawable = leafy({{-0.5F, 0.0F, 0.0F}, {0.5F, 0.0F, 0.0F}}, 0.5F, four_quarters());
        drawable.leaves[1].lead = 256.0F;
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

TEST_CASE("a leaf is drawn where the alpha of its picture is 40 of 255 or more, and whole there") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Four stripes side by side, each two pixels wide: red of alpha 0, 39, 40 and 128.
    const auto stripes = picture(8, 1, {255, 0, 0, 0,  255, 0, 0, 0,  255, 0, 0, 39,  255, 0, 0, 39,
                                        255, 0, 0, 40, 255, 0, 0, 40, 255, 0, 0, 128, 255, 0, 0, 128});
    Scene scene(*graphics);
    const auto drawn = scene.draw(leafy({{0.0F, 0.0F, 0.0F}}, 1.0F, stripes));
    check_colour(drawn, -0.375F, 0.0F, background);
    check_colour(drawn, -0.125F, 0.0F, background);
    check_colour(drawn, 0.125F, 0.0F, red);
    check_colour(drawn, 0.375F, 0.0F, red);
}

TEST_CASE("a small leaf is drawn from levels of its picture that keep how much of it is drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Of every four squares of two pixels by two, three are red and one is green and clear.
    formats::Picture dotted{8, 8, true, {}};
    for (std::size_t y = 0; y < 8; ++y) {
        for (std::size_t x = 0; x < 8; ++x) {
            const bool clear = x / 2 % 2 == 1 && y / 2 % 2 == 1;
            for (const int part : clear ? std::array{0, 255, 0, 0} : std::array{255, 0, 0, 255}) {
                dotted.rgba.push_back(static_cast<std::byte>(part));
            }
        }
    }
    Scene scene(*graphics);
    // Two pixels wide and high: a level of two pixels by two, which is red all over, and not
    // the mean of red and green that the picture comes to there.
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

TEST_CASE("a leaf takes the light as a face that is turned to the eye") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    scene.renderer.load(leafy({{0.0F, 0.0F, 0.0F}}, 0.5F, picture(1, 1, {200, 100, 50, 255})));
    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    const auto draw = [&](const std::vector<ModelRenderer::Placed>& placed) {
        return scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, placed); },
            blue);
    };
    const glm::vec3 from_the_right{1.0F, 0.0F, 0.0F};

    SUBCASE("the light of the view, whichever side the leaf is seen from") {
        view.light_direction = straight_at_the_wall;
        check_colour(scene.draw(view), 0.0F, 0.0F, {150, 75, 38});
        view.light_direction = from_the_right;
        check_colour(scene.draw(view), 0.0F, 0.0F, {50, 25, 13});
        view.eye = {5.0F, 0.0F, 0.0F};
        view.camera = glm::lookAtLH(view.eye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
        check_colour(scene.draw(view), 0.0F, 0.0F, {150, 75, 38});
    }
    SUBCASE("a lighting of its copy's own") {
        // A far light, towards which the leaf is turned by four parts of five.
        const std::array<render::Light, 1> lights{render::Light{{0.6F, 0.0F, -0.8F}, 0.0F, glm::vec3(1.0F)}};
        ModelRenderer::Placed copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{lights, glm::vec3(0.0F), glm::vec3(0.0F)};
        check_colour(draw({copy}), 0.0F, 0.0F, {160, 80, 40});
        copy.lighting = render::Lighting{{}, glm::vec3(0.5F), glm::vec3(0.0F)};
        check_colour(draw({copy}), 0.0F, 0.0F, {100, 50, 25});
    }
    SUBCASE("the sun, by the ball and the shade of its copy") {
        // The light of a ball of one is 2 in front of the leaf's middle and reaches 4. The leaf is
        // lit at its corners, 2.031 from the light and turned from it by as much: 0.4847 of it.
        const glm::vec3 toward_the_eye{0.0F, 0.0F, -1.0F};
        view.sun = render::Sun{toward_the_eye, toward_the_eye, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F, 0.0F};
        ModelRenderer::Placed copy{0, glm::mat4(1.0F)};
        copy.in_the_sun = {{0.0F, 0.0F, 0.0F}, 1.0F, 1.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {97, 48, 24});
        copy.in_the_sun->shade = 0.5F;
        check_colour(draw({copy}), 0.0F, 0.0F, {48, 24, 12});
        // Of a ball of two, 3 in front and reaching 8: 0.6181 at the corners.
        copy.in_the_sun = {{0.0F, 0.0F, 0.0F}, 2.0F, 1.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {124, 62, 31});
    }
    SUBCASE("with the highlight of its main light") {
        // A far light behind the eye, which the leaf mirrors back at it: 0.978 of the highlight at
        // the corners, which are a little aside of the eye's line.
        const std::array<render::Light, 1> lights{render::Light{{0.0F, 0.0F, -1.0F}, 0.0F, glm::vec3(0.5F)}};
        ModelRenderer::Placed copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{lights, glm::vec3(0.0F), glm::vec3(0.25F)};
        check_colour(draw({copy}), 0.0F, 0.0F, {162, 112, 87});
    }
    SUBCASE("and is in the fog as far as its corners are") {
        ModelRenderer::Placed copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{{}, glm::vec3(1.0F), glm::vec3(0.0F)};
        // The corners are 5.0125 from the eye.
        view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 4.0F, 6.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {99, 114, 25});
        view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 1.0F, 4.5F};
        check_colour(draw({copy}), 0.0F, 0.0F, {0, 128, 0});
        view.fog = render::Fog{{0.0F, 0.5F, 0.0F}, 5.5F, 9.0F};
        check_colour(draw({copy}), 0.0F, 0.0F, {200, 100, 50});
    }
    SUBCASE("at its corners, with the mean of theirs between them") {
        // A light close before the middle of the leaf, which does not reach its corners.
        const std::array<render::Light, 1> lights{render::Light{{0.0F, 0.0F, -0.1F}, 0.3F, glm::vec3(1.0F)}};
        ModelRenderer::Placed copy{0, glm::mat4(1.0F)};
        copy.lighting = render::Lighting{lights, glm::vec3(0.5F), glm::vec3(0.0F)};
        const auto drawn = draw({copy});
        check_colour(drawn, 0.0F, 0.0F, {100, 50, 25});
        check_colour(drawn, 0.2F, -0.2F, {100, 50, 25});
    }
}

TEST_CASE("the leaves of every copy of a model are drawn, each copy's in its light and its posture") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    // A trunk in the middle of the model, and a leaf above it.
    model::Mesh trunk;
    add_rectangle(trunk, -0.0625F, -0.25F, 0.0625F, 0.0F, 0.0F, 0);
    auto tree = leafy({{0.0F, 0.125F, 0.0F}}, 0.25F, picture(1, 1, {200, 100, 50, 255}));
    tree.textures.insert(tree.textures.begin(), texture("bark", 0, picture(1, 1, {100, 200, 100, 255})));
    tree.leaves[0].texture = 1;
    tree.meshes.push_back(trunk);
    const std::size_t tree_model = scene.renderer.add(tree);
    const auto bush = leafy({{0.0F, 0.0F, 0.0F}}, 0.25F, picture(1, 1, {0, 100, 200, 255}));
    const std::size_t bush_model = scene.renderer.add(bush);

    auto view = flat_view();
    view.ambient = glm::vec3(0.25F);
    view.light_colour = glm::vec3(0.5F);
    view.light_direction = straight_at_the_wall;
    const glm::vec3 toward_the_eye{0.0F, 0.0F, -1.0F};
    view.sun = render::Sun{toward_the_eye, toward_the_eye, 4.0F, glm::vec3(1.0F), glm::vec3(0.0F), 0.0F, 0.0F};
    const auto at = [&](std::size_t model, float x, float y) {
        return ModelRenderer::Placed{model, glm::translate(glm::mat4(1.0F), {x, y, 0.0F})};
    };
    const auto in_the_sun = [&](std::size_t model, float x, float y, float leaf_height, float shade) {
        auto copy = at(model, x, y);
        copy.in_the_sun = {{x + to_pixel_middle, y + leaf_height - to_pixel_middle, 0.0F}, 1.0F, shade};
        return copy;
    };
    auto dim = at(tree_model, 0.0F, 0.5F);
    dim.lighting = render::Lighting{{}, glm::vec3(0.5F), glm::vec3(0.0F)};
    auto raised = scene.renderer.drawable(tree_model).first_posture();
    raised.skin_matrices.at(1) = moved_to(0.0F, 0.25F, 0.0F);
    auto in_a_posture = at(tree_model, 0.0F, -0.5F);
    in_a_posture.posture = &raised;
    auto in_the_sun_in_a_posture = in_the_sun(tree_model, 0.8125F, 0.0F, 0.375F, 1.0F);
    in_the_sun_in_a_posture.posture = &raised;

    const std::vector<ModelRenderer::Placed> copies{
        at(tree_model, -0.5F, 0.5F),
        at(tree_model, 0.5F, 0.5F),
        at(bush_model, -0.75F, 0.0F),
        dim,
        in_the_sun(tree_model, -0.5F, -0.5F, 0.125F, 1.0F),
        in_the_sun(tree_model, 0.5F, -0.5F, 0.125F, 0.5F),
        in_the_sun(bush_model, -0.75F, -0.75F, 0.0F, 1.0F),
        in_a_posture,
        in_the_sun_in_a_posture,
    };
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, copies); },
        blue);
    CHECK(scene.renderer.drawn() == copies.size());
    const Rgb leaf_in_the_light{150, 75, 38};
    const Rgb bark_in_the_light{75, 150, 75};
    // Two in the light of the view, which are drawn together.
    check_colour(drawn, -0.5F, 0.625F, leaf_in_the_light);
    check_colour(drawn, -0.5F, 0.375F, bark_in_the_light);
    check_colour(drawn, 0.5F, 0.625F, leaf_in_the_light);
    check_colour(drawn, 0.5F, 0.375F, bark_in_the_light);
    check_colour(drawn, -0.75F, 0.0F, {0, 75, 150});
    // One in a lighting of its own.
    check_colour(drawn, 0.0F, 0.625F, {100, 50, 25});
    check_colour(drawn, 0.0F, 0.375F, {50, 100, 50});
    // Three in the sun, one of them in half its light. Half the light of the sun reaches a leaf,
    // which faces the eye and so is turned a little from the light before it.
    check_colour(drawn, -0.5F, -0.375F, {99, 50, 25});
    check_colour(drawn, -0.5F, -0.625F, {50, 100, 50});
    check_colour(drawn, 0.5F, -0.375F, {50, 25, 12});
    check_colour(drawn, -0.75F, -0.75F, {0, 49, 98});
    // Two in a posture that has the leaf a quarter higher, where the trunk does not follow.
    check_colour(drawn, 0.0F, -0.125F, leaf_in_the_light);
    check_colour(drawn, 0.0F, -0.375F, background);
    check_colour(drawn, 0.0F, -0.625F, bark_in_the_light);
    check_colour(drawn, 0.8125F, 0.375F, {98, 49, 25});
    check_colour(drawn, 0.8125F, 0.125F, background);
}

TEST_CASE("a model is in sight while its leaves are, and is measured with them") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Scene scene(*graphics);
    model::Mesh trunk;
    add_rectangle(trunk, -0.05F, -0.05F, 0.05F, 0.05F, 0.0F, std::nullopt);
    auto tree = leafy({{0.8F, 0.0F, 0.0F}}, 0.25F, picture(1, 1, {255, 0, 0, 255}));
    tree.meshes.push_back(trunk);
    scene.renderer.load(tree);

    // A leaf stays within 0.77 of its side from its bone, whatever the wind.
    const auto bound = scene.renderer.bound();
    CHECK(bound.centre.x == doctest::Approx(0.47125));
    CHECK(bound.centre.y == doctest::Approx(0.0).scale(1.0));
    CHECK(bound.radius == doctest::Approx(0.58806).epsilon(1e-4));
    CHECK(scene.renderer.bound(7).radius == 0.0F);

    const auto at = [](float x) { return ModelRenderer::Placed{0, glm::translate(glm::mat4(1.0F), {x, 0.0F, 0.0F})}; };
    const std::vector<ModelRenderer::Placed> copies{at(-1.4F), at(-3.0F), at(0.9F), at(1.7F)};
    CHECK(scene.renderer.in_sight(flat_view(), copies) == std::vector<bool>{true, false, true, false});
    const auto view = flat_view();
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { scene.renderer.draw(commands, extent, view, copies); },
        blue);
    CHECK(scene.renderer.drawn() == 2);
    // The leaf of the first, whose trunk is out of the picture, and the trunk of the third.
    check_colour(drawn, -0.6F, 0.0F, red);
    check_colour(drawn, 0.9F, 0.0F, white);

    model::Drawable bare;
    bare.meshes.push_back(trunk);
    scene.renderer.load(bare);
    CHECK(scene.renderer.bound().radius == doctest::Approx(0.070711).epsilon(1e-4));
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
    // A leaf of a model, of a bone or with a picture that it does not have.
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

    SUBCASE("as the level module has it, everywhere") {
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

namespace {

using formats::Terrain;
using formats::TerrainGrid;
using formats::TerrainQuadtree;

constexpr std::size_t tiles_per_side = TerrainQuadtree::tiles_per_side;
constexpr double tile_size = 2048.0;
constexpr double cell_size = 1024.0;
constexpr std::uint16_t red565 = 0xF800;
constexpr std::uint16_t green565 = 0x07E0;
constexpr std::uint16_t blue565 = 0x001F;
constexpr std::uint16_t white565 = 0xFFFF;
constexpr std::uint16_t black565 = 0;

// Leaves every point of the ground its shade.
const formats::IndexedPicture no_noise{1, 1, {128}};

TerrainGrid level_ground(std::uint8_t shade = 255, float height = 0.0F, float water_height = 0.0F) {
    TerrainGrid grid;
    grid.points.assign(Terrain::points_per_side * Terrain::points_per_side, {height, water_height, shade});
    return grid;
}

TerrainQuadtree tiles_of_one_texture() {
    TerrainQuadtree tree;
    tree.tiles.resize(tiles_per_side * tiles_per_side);
    return tree;
}

TerrainQuadtree::Tile& tile_at(TerrainQuadtree& tree, std::size_t x, std::size_t z) {
    return tree.tiles[z * tiles_per_side + x];
}

struct TerrainScene {
    explicit TerrainScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        renderer.texture_inset = terrain::collectors_rules.texture_inset;
    }
    ~TerrainScene() { CHECK(device_.complaints() == 0); }

    // Textures of four pixels, each of one colour.
    void load(std::initializer_list<std::uint16_t> colours, std::span<const formats::Picture> roads = {},
              const level::WaterPictures* water = nullptr) {
        renderer.load({static_cast<std::uint32_t>(colours.size()), 2, roads, water});
        std::uint32_t number = 0;
        for (const auto colour : colours) {
            renderer.set_texture(number++, std::vector<std::uint16_t>(4, colour));
        }
    }

    void set_block(const TerrainGrid& grid, const TerrainQuadtree& tree, const glm::dvec3& origin = glm::dvec3(0.0),
                   const formats::IndexedPicture& noise = no_noise) {
        renderer.set_block(0, origin, terrain::build_ground(grid, tree, noise));
    }

    // Without perspective and from far away, x to the right and z up the picture, which shows
    // `half` world units from its middle to each edge. From below, x is to the left.
    void look_straight_at(double x, double z, float half, bool from_below = false) {
        constexpr double away = 1.0e6;
        eye = {x, from_below ? -away : away, z};
        auto projection = glm::orthoLH_ZO(-half, half, -half, half, 1.0F, static_cast<float>(2.0 * away));
        projection[1][1] = -projection[1][1];
        eye_to_clip = projection * glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, from_below ? 1.0F : -1.0F, 0.0F),
                                                 glm::vec3(0.0F, 0.0F, 1.0F));
    }

    // With a view as wide and as high as the eye is over what it looks down on.
    void look_down_from(double x, double height, double z) {
        eye = {x, height, z};
        eye_to_clip = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    formats::Picture draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, eye_to_clip, eye); },
            blue);
    }

    formats::Picture draw_with_water(const level::WaterMotion& motion = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, eye_to_clip, eye);
                renderer.draw_water(commands, extent, eye_to_clip, eye, motion);
            },
            blue);
    }

    render::PictureTarget target;
    render::TerrainRenderer renderer;
    glm::mat4 eye_to_clip{1.0F};
    glm::dvec3 eye{0.0};

private:
    const render::Device& device_;
};

// Four pixels a side, each quarter of one colour: `colours` are those of the upper left, the upper
// right, the lower left and the lower right.
template <typename Pixel>
std::vector<Pixel> in_quarters(const std::array<Pixel, 4>& colours) {
    std::vector<Pixel> pixels;
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            pixels.push_back(colours[row / 2 * 2 + column / 2]);
        }
    }
    return pixels;
}

// Red and green over blue and white.
const std::vector<std::uint16_t> four_colours565 = in_quarters<std::uint16_t>({red565, green565, blue565, white565});

formats::Picture four_colours() {
    formats::Picture made{4, 4, true, {}};
    for (const auto pixel : in_quarters<std::uint32_t>({0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF})) {
        for (const int shift : {24, 16, 8, 0}) {
            made.rgba.push_back(static_cast<std::byte>(pixel >> shift & 0xFF));
        }
    }
    return made;
}
constexpr Rgb blue_of_picture{0, 0, 255};

// The colours in the middles of the four quarters of the picture: upper left, upper right, lower
// left, lower right.
void check_quarters(const formats::Picture& drawn, const std::array<Rgb, 4>& expected) {
    check_colour(drawn, -0.5F, 0.5F, expected[0]);
    check_colour(drawn, 0.5F, 0.5F, expected[1]);
    check_colour(drawn, -0.5F, -0.5F, expected[2]);
    check_colour(drawn, 0.5F, -0.5F, expected[3]);
}

} // namespace

TEST_CASE("each tile of the overworld's ground shows the texture of its number") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    CHECK(scene.draw() == scene.target.render([](VkCommandBuffer, VkExtent2D) {}, blue));

    scene.renderer.load({3, 2, {}, nullptr});
    CHECK_FALSE(scene.renderer.has_texture(0));
    scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565));
    CHECK(scene.renderer.has_texture(0));
    CHECK_FALSE(scene.renderer.has_texture(1));
    CHECK_FALSE(scene.renderer.has_texture(3));
    scene.renderer.set_texture(2, std::vector<std::uint16_t>(4, white565));
    scene.renderer.set_texture(1, std::vector<std::uint16_t>(4, green565));

    auto tree = tiles_of_one_texture();
    tile_at(tree, 1, 0).texture = 1;
    tile_at(tree, 0, 1).texture = 2;
    scene.set_block(level_ground(), tree);
    CHECK(scene.renderer.has_block(0));
    CHECK(scene.renderer.block_count() == 1);
    const std::array<Rgb, 4> by_tile{white, red, red, green};
    check_quarters(scene.draw(), by_tile);

    SUBCASE("a texture given again takes the place of the one before") {
        scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, black565));
        check_quarters(scene.draw(), {white, black, black, green});
    }
    SUBCASE("a block that is dropped is no longer drawn") {
        scene.renderer.drop_block(7);
        check_quarters(scene.draw(), by_tile);
        scene.renderer.drop_block(0);
        CHECK_FALSE(scene.renderer.has_block(0));
        check_quarters(scene.draw(), {background, background, background, background});
    }
    SUBCASE("loading again leaves neither the blocks nor the textures") {
        scene.renderer.load({1, 2, {}, nullptr});
        CHECK(scene.renderer.block_count() == 0);
        CHECK_FALSE(scene.renderer.has_texture(0));
        check_quarters(scene.draw(), {background, background, background, background});
    }
    SUBCASE("a block is drawn from where the eye is, however far from the world's origin both are") {
        const glm::dvec3 far_off{3.0e9 + 100.0, 0.0, 5.0e9 + 100.0};
        scene.set_block(level_ground(), tree, far_off);
        // Two world units to a pixel, over the corner where the four tiles meet.
        scene.look_straight_at(far_off.x + tile_size, far_off.z + tile_size, 64.0F);
        check_quarters(scene.draw(), by_tile);
        scene.set_block(level_ground(), tree);
        scene.look_straight_at(tile_size, tile_size, 64.0F);
        check_quarters(scene.draw(), by_tile);
    }
    SUBCASE("blocks are drawn each at its own place") {
        auto other = tiles_of_one_texture();
        for (auto& tile : other.tiles) {
            tile.texture = 1;
        }
        scene.renderer.set_block(1, {Terrain::block_size, 0.0, 0.0},
                                 terrain::build_ground(level_ground(), other, no_noise));
        CHECK(scene.renderer.block_count() == 2);
        scene.look_straight_at(Terrain::block_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw(), {red, green, red, green});
    }
}

TEST_CASE("blocks of terrain that are out of sight are left out, by their heights too") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565, green565});
    CHECK(scene.renderer.blocks_in_sight() == 0);
    scene.set_block(level_ground(), tiles_of_one_texture());
    auto green_tiles = tiles_of_one_texture();
    for (auto& tile : green_tiles.tiles) {
        tile.texture = 1;
    }
    const auto beside = [&](float height) {
        scene.renderer.set_block(1, {Terrain::block_size, 0.0, 0.0},
                                 terrain::build_ground(level_ground(255, height), green_tiles, no_noise));
    };
    beside(0.0F);

    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, red, red, red});
    CHECK(scene.renderer.blocks_in_sight() == 1);

    scene.look_straight_at(Terrain::block_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, green, red, green});
    CHECK(scene.renderer.blocks_in_sight() == 2);

    scene.look_straight_at(-1.0e6, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {background, background, background, background});
    CHECK(scene.renderer.blocks_in_sight() == 0);

    // Over the middle of the second block, which is all that the view has room for.
    const double middle_x = Terrain::block_size * 1.5;
    const double middle_z = Terrain::block_size * 0.5;
    scene.look_down_from(middle_x, 1000.0, middle_z);
    check_quarters(scene.draw(), {green, green, green, green});
    CHECK(scene.renderer.blocks_in_sight() == 1);

    SUBCASE("ground above the eye is behind it") {
        beside(5000.0F);
        scene.look_down_from(middle_x, 1000.0, middle_z);
        check_quarters(scene.draw(), {background, background, background, background});
        CHECK(scene.renderer.blocks_in_sight() == 0);
        scene.look_down_from(middle_x, 6000.0, middle_z);
        check_quarters(scene.draw(), {green, green, green, green});
        CHECK(scene.renderer.blocks_in_sight() == 1);
    }
    SUBCASE("ground farther down than the view reaches") {
        beside(-2.0e5F);
        scene.look_down_from(middle_x, 1000.0, middle_z);
        check_quarters(scene.draw(), {background, background, background, background});
        CHECK(scene.renderer.blocks_in_sight() == 0);
    }
    SUBCASE("nothing is in sight once nothing is loaded") {
        scene.renderer.load({1, 2, {}, nullptr});
        scene.draw();
        CHECK(scene.renderer.blocks_in_sight() == 0);
    }
}

TEST_CASE("the ground is seen from above and not from below") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565});
    scene.set_block(level_ground(), tiles_of_one_texture());
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, red, red, red});
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size), true);
    check_quarters(scene.draw(), {background, background, background, background});
}

TEST_CASE("a tile's texture is laid on it by the tile's turns, mirrored or not") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    struct Laid {
        std::uint8_t turns;
        bool flipped;
        std::array<Rgb, 4> quarters;
    };
    // Unturned, the picture's left is the tile's lower x and its top the higher z.
    const std::array<Laid, 6> ways{{{0, false, {red, green, blue_of_picture, white}},
                                    {1, false, {blue_of_picture, red, white, green}},
                                    {2, false, {white, blue_of_picture, green, red}},
                                    {3, false, {green, white, red, blue_of_picture}},
                                    {0, true, {green, red, white, blue_of_picture}},
                                    {1, true, {white, green, blue_of_picture, red}}}};
    TerrainScene scene(*graphics);
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, four_colours565);
    // One tile fills the picture.
    scene.look_straight_at(3.5 * tile_size, 6.5 * tile_size, static_cast<float>(cell_size));
    for (const auto& way : ways) {
        CAPTURE(way.turns);
        CAPTURE(way.flipped);
        auto tree = tiles_of_one_texture();
        tile_at(tree, 3, 6).turns = way.turns;
        tile_at(tree, 3, 6).flipped = way.flipped;
        scene.set_block(level_ground(), tree);
        check_quarters(scene.draw(), way.quarters);
    }
}

TEST_CASE("the ground has its shade with the noise over it, in the light of the day") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Red and blue take the one number at even x and the other at odd x, green by z.
    const formats::IndexedPicture noise{2, 1, {0, 255}};
    TerrainScene scene(*graphics);
    scene.load({white565});
    scene.set_block(level_ground(100), tiles_of_one_texture(), glm::dvec3(0.0), noise);
    // The tile at the block's corner: its middle point in the middle of the picture, its corner
    // of lowest x and z at the lower left.
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));
    const float edge = 0.98F;

    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {117, 117, 117});
    check_colour(drawn, 0.0F, -edge, {117, 82, 117});
    check_colour(drawn, -edge, 0.0F, {82, 117, 82});
    check_colour(drawn, -edge, -edge, {82, 82, 82});

    scene.renderer.day.ground = {160.0F, 160.0F, 176.0F};
    drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {73, 73, 81});
    check_colour(drawn, 0.0F, -edge, {73, 51, 81});

    SUBCASE("without its light the ground shows its texture alone, without its texture its light") {
        scene.renderer.day = {};
        scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565));
        check_colour(scene.draw(), 0.0F, 0.0F, {117, 0, 0});
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.0F, 0.0F, red);
        scene.renderer.textured = false;
        check_colour(scene.draw(), 0.0F, 0.0F, white);
        scene.renderer.lit = true;
        check_colour(scene.draw(), 0.0F, 0.0F, {117, 117, 117});
    }
    SUBCASE("the colour stays within a byte") {
        scene.set_block(level_ground(250), tiles_of_one_texture(), glm::dvec3(0.0), noise);
        scene.renderer.day = {};
        check_colour(scene.draw(), 0.0F, 0.0F, white);
        scene.set_block(level_ground(10), tiles_of_one_texture(), glm::dvec3(0.0), noise);
        check_colour(scene.draw(), -edge, -edge, black);
    }
}

TEST_CASE("a tile's piece of road is laid over its ground by the piece's own turns") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    formats::Picture half_blue{4, 4, true, {}};
    formats::Picture nothing{4, 4, true, {}};
    for (std::size_t pixel = 0; pixel < 16; ++pixel) {
        half_blue.rgba.insert(half_blue.rgba.end(), {std::byte{0}, std::byte{0}, std::byte{255}, std::byte{128}});
        nothing.rgba.insert(nothing.rgba.end(), {std::byte{255}, std::byte{0}, std::byte{0}, std::byte{0}});
    }
    const std::vector<formats::Picture> pieces{four_colours(), half_blue, nothing};
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).road = TerrainQuadtree::Road{0, 2, false};
    tile_at(tree, 0, 0).turns = 1;
    tile_at(tree, 1, 0).road = TerrainQuadtree::Road{1, 0, false};
    tile_at(tree, 0, 1).road = TerrainQuadtree::Road{2, 0, false};
    TerrainScene scene(*graphics);
    scene.load({white565}, pieces);
    scene.set_block(level_ground(), tree);

    constexpr Rgb through_half{127, 127, 255};
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    auto drawn = scene.draw();
    check_colour(drawn, 0.5F, -0.5F, through_half);
    check_colour(drawn, -0.5F, 0.5F, white);
    check_colour(drawn, 0.5F, 0.5F, white);

    // The tile with the piece of four colours, which two turns stand on its head.
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));
    check_quarters(scene.draw(), {white, blue_of_picture, green, red});

    SUBCASE("the road takes the light of the ground") {
        scene.set_block(level_ground(128), tree);
        check_quarters(scene.draw(), {Rgb{128, 128, 128}, Rgb{0, 0, 128}, Rgb{0, 128, 0}, Rgb{128, 0, 0}});
    }
    SUBCASE("the roads can be left out") {
        scene.renderer.roads = false;
        check_quarters(scene.draw(), {white, white, white, white});
    }
    SUBCASE("without pictures of its pieces no road is drawn") {
        scene.load({white565});
        scene.set_block(level_ground(), tree);
        check_quarters(scene.draw(), {white, white, white, white});
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw(), {white, white, white, white});
    }
}

TEST_CASE("ground far from the eye shows its texture blurred") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // White in the middle, black all around: a quarter of it is white.
    std::vector<std::uint16_t> framed(16, black565);
    for (const std::size_t pixel : {5U, 6U, 9U, 10U}) {
        framed[pixel] = white565;
    }
    TerrainScene scene(*graphics);
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, framed);
    scene.set_block(level_ground(), tiles_of_one_texture());

    scene.look_straight_at(0.5 * tile_size, 0.5 * tile_size, static_cast<float>(cell_size));
    check_colour(scene.draw(), 0.0F, 0.0F, white);
    // A tile to a pixel, with the middle of the tile in the middle of the pixel.
    scene.look_straight_at(Terrain::block_size / 2.0, Terrain::block_size / 2.0, Terrain::block_size / 2.0F);
    const auto drawn = scene.draw();
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.5F, -0.3F}, std::pair{-0.9F, 0.9F}}) {
        const auto colour = colour_at(drawn, x, y);
        CAPTURE(colour[0]);
        CAPTURE(colour[1]);
        CAPTURE(colour[2]);
        for (const int part : colour) {
            CHECK(std::abs(part - 65) <= 4);
        }
    }
}

TEST_CASE("fog hides the overworld's ground by how deep into the view it lies") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    TerrainScene scene(*graphics);
    scene.load({white565, red565});
    scene.set_block(level_ground(), tiles_of_one_texture());
    scene.look_down_from(2.0 * tile_size, 3000.0, 2.0 * tile_size);
    check_colour(scene.draw(), 0.0F, 0.0F, white);

    scene.renderer.fog = level::Fog{haze, 2000.0F, 4000.0F, 0.0F, 0.0F};
    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {128, 191, 128});
    check_colour(drawn, 0.9F, -0.9F, {128, 191, 128});

    scene.renderer.fog = level::Fog{haze, 3500.0F, 6000.0F, 0.0F, 0.0F};
    check_colour(scene.draw(), 0.5F, 0.5F, white);
    scene.renderer.fog = level::Fog{haze, 1000.0F, 2500.0F, 0.0F, 0.0F};
    check_colour(scene.draw(), 0.5F, 0.5F, {0, 128, 0});
    scene.renderer.fog = level::Fog{haze, 2000.0F, 1000.0F, 0.0F, 0.0F};
    check_colour(scene.draw(), 0.5F, 0.5F, white);

    SUBCASE("the fog goes over the texture and the light of the ground") {
        auto tree = tiles_of_one_texture();
        for (auto& tile : tree.tiles) {
            tile.texture = 1;
        }
        scene.set_block(level_ground(128), tree);
        scene.renderer.fog = level::Fog{haze, 2000.0F, 4000.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 64, 0});
    }
}

TEST_CASE("a tile with water has a sheet of the game's water over it, in its own colour") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    level::WaterPictures water{picture(1, 1, {40, 80, 120, 255}), level_waves};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));

    check_colour(scene.draw(), 0.0F, 0.0F, white);
    // Looked down on it glints by the alpha of what it mirrors and lets a quarter through.
    constexpr Rgb glinting{104, 118, 99};
    check_quarters(scene.draw_with_water(), {glinting, glinting, glinting, glinting});

    SUBCASE("only the tiles with water have a sheet") {
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw_with_water(), {white, white, glinting, white});
    }
    SUBCASE("the water takes the light of the day that is the water's") {
        scene.renderer.day.water = {128.0F, 255.0F, 255.0F};
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, {84, 118, 99});
        scene.renderer.lit = false;
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, {159, 150, 131});
    }
    SUBCASE("it is darker where the ground under it has a darker shade") {
        scene.set_block(level_ground(128, 0.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, {52, 59, 50});
    }
    SUBCASE("it lies at the water's height, under ground that is higher") {
        scene.set_block(level_ground(255, 200.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, white);
    }
    SUBCASE("it is seen from below too, where the ground is not") {
        water.mirrored = picture(1, 1, {40, 80, 120, 0});
        scene.load({white565}, {}, &water);
        scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size), true);
        // From below, lower x is to the right.
        check_quarters(scene.draw_with_water(), {background, background, background, Rgb{17, 51, 64}});
    }
    SUBCASE("without pictures for it no water is drawn") {
        scene.load({white565});
        scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, white);
    }
}

TEST_CASE("the overworld's waves lie 16384 world units to a picture, and slide with the water's motion") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    for (auto& tile : tree.tiles) {
        tile.water = true;
    }
    // Red on the left and green on the right, behind waves that lean one way in the left half of
    // their picture and the other way in the right half.
    const level::WaterPictures water{picture(2, 1, {255, 0, 0, 0, 0, 255, 0, 0}), {2, 1, {127, 0, -127, 0}}};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);

    constexpr Rgb bent_to_green{45, 94, 0};
    constexpr Rgb bent_to_red{63, 68, 0};
    scene.look_straight_at(4096.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, bent_to_green);
    check_colour(scene.draw_with_water({{0.5F, 0.0F}, {1.0F, 0.0F}}), 0.0F, 0.0F, bent_to_red);
    scene.look_straight_at(12288.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, bent_to_red);
    scene.look_straight_at(4096.0 + 16384.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, bent_to_green);
}

TEST_CASE("fog hides the overworld's water by how far from the eye it is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    const level::WaterPictures water{picture(1, 1, {40, 80, 120, 255}), level_waves};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
    scene.look_down_from(cell_size, 3000.0, cell_size);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, {104, 118, 99});

    // The ground's fog is the first pair of numbers, the water's the second.
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    scene.renderer.fog = level::Fog{haze, 1.0e6F, 2.0e6F, 2000.0F, 3800.0F};
    const auto drawn = scene.draw_with_water();
    check_colour(drawn, 0.0F, 0.0F, {84, 139, 81});
    check_colour(drawn, 0.9F, 0.9F, white);
    scene.renderer.fog = level::Fog{haze, 1.0e6F, 2.0e6F, 3000.0F, 4000.0F};
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, {104, 118, 99});
}

TEST_CASE("a terrain renderer refuses what does not fit together and keeps what it has") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    CHECK_THROWS_AS(scene.renderer.load({0, 2, {}, nullptr}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.load({0xFFFFFFFFU, 2, {}, nullptr}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(0, std::vector<std::uint16_t>{}), render::RenderError);

    const std::vector<formats::Picture> uneven{plain(2, 255, 0, 0), plain(1, 255, 0, 0)};
    CHECK_THROWS_AS(scene.renderer.load({1, 2, uneven, nullptr}), render::RenderError);
    CHECK_FALSE(scene.renderer.has_texture(0));
    CHECK_THROWS_AS(scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565)), render::RenderError);

    scene.load({red565, green565});
    CHECK_THROWS_AS(scene.renderer.set_texture(2, std::vector<std::uint16_t>(4, red565)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(1, std::vector<std::uint16_t>(3, red565)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(1, std::vector<std::uint16_t>(16, red565)), render::RenderError);
    using Levels = std::vector<std::vector<std::uint16_t>>;
    CHECK_THROWS_AS(scene.renderer.set_texture(1, Levels{std::vector<std::uint16_t>(4, red565)}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(1, Levels{std::vector<std::uint16_t>(4, red565), {red565, red565}}),
                    render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(2, Levels{std::vector<std::uint16_t>(4, red565), {red565}}),
                    render::RenderError);

    const auto tree = tiles_of_one_texture();
    scene.set_block(level_ground(), tree);
    const std::array<Rgb, 4> as_set{red, red, red, red};
    check_quarters(scene.draw(), as_set);

    auto mesh = terrain::build_ground(level_ground(), tree, no_noise);
    auto& middle_of_a_tile = mesh.points[terrain::GroundMesh::middle_of(4, 0)];
    SUBCASE("a tile of a texture that was not given") {
        middle_of_a_tile.texture = 2;
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
        scene.renderer.load({2, 2, {}, nullptr});
        scene.renderer.set_texture(1, std::vector<std::uint16_t>(4, green565));
        middle_of_a_tile.texture = 0;
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
        CHECK_FALSE(scene.renderer.has_block(0));
        return;
    }
    SUBCASE("only the middle of a tile says what covers it") {
        mesh.points[terrain::GroundMesh::middle_of(4, 0) - 1].texture = 2;
        mesh.points.front().texture = 2;
        CHECK_NOTHROW(scene.renderer.set_block(0, glm::dvec3(0.0), mesh));
    }
    SUBCASE("ground that is less than a block's grid") {
        mesh.points.pop_back();
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    SUBCASE("ground that is more than a block's grid") {
        mesh.points.push_back(mesh.points.front());
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    SUBCASE("water that is not whole sheets") {
        mesh.water.resize(3);
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    CHECK(scene.renderer.block_count() == 1);
    check_quarters(scene.draw(), as_set);
}

TEST_CASE("a block of terrain without ground draws none") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565});
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    scene.set_block(level_ground(), tiles_of_one_texture());
    check_quarters(scene.draw(), {red, red, red, red});

    scene.renderer.set_block(0, glm::dvec3(0.0), terrain::GroundMesh{});
    CHECK(scene.renderer.has_block(0));
    check_quarters(scene.draw_with_water(), {background, background, background, background});
    CHECK(scene.renderer.blocks_in_sight() == 0);
}

TEST_CASE("a tile's picture is cut short of its edges by the inset, the rest spread over the tile") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    // Four pixels a side, the left half red and the right half green.
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, in_quarters<std::uint16_t>({red565, green565, red565, green565}));
    scene.set_block(level_ground(), tiles_of_one_texture());
    // One tile fills the picture.
    scene.look_straight_at(tile_size / 2.0, tile_size / 2.0, static_cast<float>(tile_size / 2.0));

    // Between the middles of the picture's second and third pixels the red turns green.
    const auto expected_at = [](float x, float inset) {
        const auto width = static_cast<float>(frame_size.width);
        const float across = (std::floor((x + 1.0F) / 2.0F * width) + 0.5F) / width;
        const float in_picture = inset + across * (1.0F - 2.0F * inset);
        const float green_share = std::clamp((in_picture - 0.375F) / 0.25F, 0.0F, 1.0F);
        return as_drawn({1.0F - green_share, green_share, 0.0F});
    };
    for (const float inset : {0.0F, 1.0F / 32.0F, 0.25F, 0.375F}) {
        CAPTURE(inset);
        scene.renderer.texture_inset = inset;
        const auto drawn = scene.draw();
        for (const float x : {-0.9F, -0.5F, -0.2F, 0.0F, 0.3F, 0.6F, 0.95F}) {
            check_colour(drawn, x, 0.5F, expected_at(x, inset));
            check_colour(drawn, x, -0.5F, expected_at(x, inset));
        }
    }
    CHECK(expected_at(-0.5F, 0.0F) == red);
    CHECK(expected_at(-0.5F, 0.375F) != red);
}

namespace {

constexpr Rgb paint{200, 100, 50};
// Far enough from the world's corner for a float to count eighths of a world unit there.
constexpr double far_east = 1.9e6;
constexpr double far_north = 1.7e6;

struct SceneryScene {
    explicit SceneryScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        renderer.lit = false;
        renderer.view_distance = 1.0e7F;
    }
    ~SceneryScene() { CHECK(device_.complaints() == 0); }

    // As the terrain's scene looks: x to the right and z up the picture.
    void look_straight_at(double x, double z, float half) {
        constexpr double away = 1.0e6;
        eye = {x, away, z};
        auto projection = glm::orthoLH_ZO(-half, half, -half, half, 1.0F, static_cast<float>(2.0 * away));
        projection[1][1] = -projection[1][1];
        eye_to_clip =
            projection * glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    void look_down_from(double x, double height, double z) {
        eye = {x, height, z};
        eye_to_clip = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    // A quarter of a turn wide and high: what is `deep` ahead of the eye shows `deep` to each side
    // of the middle. Turned from the world's +z towards its +x, and up from the level.
    void look_from(const glm::dvec3& from, float turned = 0.0F, float up = 0.0F) {
        eye = from;
        const glm::vec3 ahead{std::sin(turned) * std::cos(up), std::sin(up), std::cos(turned) * std::cos(up)};
        eye_to_clip = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), ahead, glm::vec3(0.0F, 1.0F, 0.0F));
    }

    formats::Picture draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, eye_to_clip, eye); },
            blue);
    }

    render::PictureTarget target;
    render::SceneryRenderer renderer;
    glm::mat4 eye_to_clip{1.0F};
    glm::dvec3 eye{0.0};

private:
    const render::Device& device_;
};

// A sheet that lies flat on the ground and faces up, `along_x` by `along_z` world units at a
// scale of 1, its middle where a prop of it stands.
model::Drawable sheet(float along_x, float along_z, const Rgb& colour = paint) {
    model::Mesh mesh;
    const formats::Vec3 upwards{0, 0, 1};
    const float x = along_x / 2.0F;
    const float z = along_z / 2.0F;
    // The file's y is the world's z turned back.
    mesh.vertices = {{{-x, z, 0}, upwards, {0, 1}}, {{-x, -z, 0}, upwards, {0, 0}}, {{x, -z, 0}, upwards, {1, 0}},
                     {{x, z, 0}, upwards, {1, 1}}};
    mesh.indices = {0, 1, 2, 0, 2, 3};
    mesh.batches.push_back({0, 6, 0});
    const auto of_255 = [](int part) { return static_cast<std::uint8_t>(part); };
    return one_mesh(
        {texture("paint", 0, picture(1, 1, {of_255(colour[0]), of_255(colour[1]), of_255(colour[2]), 255}))}, mesh);
}

// A square sheet whose animation slides it along the world's x: by its own width in the first
// second, and back in the next.
model::Drawable sliding_sheet(const Rgb& colour) {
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
    prop.placement = model::placement(position, angles, scale);
    prop.centre = position;
    prop.radius = scale;
    prop.shade = 255;
    return prop;
}

formats::Vec3 from_far(float x, float y, float z) {
    return {static_cast<float>(far_east) + x, y, static_cast<float>(far_north) + z};
}

} // namespace

TEST_CASE("a prop of the scenery is drawn where it stands, as finely far from the world's corner as near it") {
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
    CHECK(scene.renderer.props_in_sight() == 1);
    for (const auto& [x, y] : {std::pair{0.3F, -0.2F}, std::pair{0.15F, -0.05F}, std::pair{0.45F, -0.35F}}) {
        check_colour(drawn, x, y, paint);
    }
    for (const auto& [x, y] :
         {std::pair{0.05F, -0.2F}, std::pair{0.55F, -0.2F}, std::pair{0.3F, 0.05F}, std::pair{0.3F, -0.45F}}) {
        check_colour(drawn, x, y, background);
    }

    SUBCASE("a prop is turned and scaled about the place it stands at") {
        // Twice as long as wide; a quarter turn about the upright lays its length along z.
        scene.renderer.set_block(40, {prop_at(3, from_far(-500.0F, 0.0F, 400.0F), 200.0F),
                                      prop_at(3, from_far(500.0F, 0.0F, 400.0F), 200.0F, {0, 256, 0})});
        drawn = scene.draw();
        CHECK(scene.renderer.props_in_sight() == 2);
        check_colour(drawn, -0.65F, 0.4F, paint);
        check_colour(drawn, -0.35F, 0.4F, paint);
        check_colour(drawn, -0.5F, 0.55F, background);
        check_colour(drawn, 0.5F, 0.55F, paint);
        check_colour(drawn, 0.5F, 0.25F, paint);
        check_colour(drawn, 0.65F, 0.4F, background);
    }
    SUBCASE("the eye's place is not rounded to what a float holds so far out") {
        scene.renderer.set_block(40, {prop_at(7, from_far(1.5F, 0.0F, 0.0F))});
        // A pixel is a sixteenth of a world unit, and the sheet starts 0.7 units right of the eye.
        scene.look_straight_at(far_east + 0.3, far_north, 2.0F);
        drawn = scene.draw();
        check_colour(drawn, 0.33F, 0.0F, background);
        check_colour(drawn, 0.36F, 0.0F, paint);
        check_colour(drawn, 0.83F, 0.0F, paint);
        check_colour(drawn, 0.86F, 0.0F, background);
    }
    SUBCASE("a block's props go with the block") {
        scene.renderer.set_block(41, {prop_at(7, from_far(-600.0F, 0.0F, 600.0F), 200.0F)});
        CHECK(scene.renderer.prop_count() == 2);
        drawn = scene.draw();
        check_colour(drawn, 0.3F, -0.2F, paint);
        check_colour(drawn, -0.6F, 0.6F, paint);

        scene.renderer.drop_block(40);
        CHECK_FALSE(scene.renderer.has_block(40));
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.props_in_sight() == 1);
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.6F, 0.6F, paint);

        scene.renderer.set_block(41, {});
        CHECK(scene.renderer.has_block(41));
        check_colour(scene.draw(), -0.6F, 0.6F, background);
        CHECK(scene.renderer.props_in_sight() == 0);
    }
}

TEST_CASE("a prop of the scenery is shown by its ball, wherever in it the prop stands") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // Stands outside the picture and reaches into it.
    auto reaching_in = prop_at(1, from_far(1400.0F, 0.0F, 0.0F), 1000.0F);
    reaching_in.radius = 750.0F;
    scene.renderer.set_block(0, {reaching_in});
    check_colour(scene.draw(), 0.95F, 0.0F, paint);
    CHECK(scene.renderer.props_in_sight() == 1);

    // A block's props are found in sight one by one.
    scene.renderer.set_block(0, {prop_at(1, from_far(5000.0F, 0.0F, 0.0F), 500.0F),
                                 prop_at(1, from_far(-400.0F, 0.0F, 300.0F), 500.0F)});
    scene.renderer.set_block(1, {prop_at(1, from_far(0.0F, 0.0F, 9000.0F), 500.0F)});
    const auto drawn = scene.draw();
    CHECK(scene.renderer.prop_count() == 3);
    CHECK(scene.renderer.props_in_sight() == 1);
    check_colour(drawn, -0.4F, 0.3F, paint);
}

TEST_CASE("a tree of the scenery has its leaves, which reach out of its ball and sway in the wind") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.look_straight_at(far_east, far_north, 1000.0F);

    SUBCASE("a leaf is in the picture while the tree and its ball are out of it") {
        // A leaf half as wide as the tree is large, three times its size to the west of it.
        scene.renderer.set_model(1, leafy({{-3.0F, 0.0F, 0.0F}}, 0.5F, four_quarters()));
        scene.renderer.set_block(0, {prop_at(1, from_far(2500.0F, 0.0F, 0.0F), 800.0F)});
        // Seen from straight above, its top is to the north.
        check_quarters(scene.draw(), {0.1F, 0.0F}, 0.4F, upright_quarters);
        CHECK(scene.renderer.props_in_sight() == 1);
    }
    SUBCASE("the time that goes by is the wind's") {
        scene.renderer.set_model(1, leafy({{0.0F, 0.0F, 0.0F}}, 1.5F, four_quarters()));
        scene.renderer.set_block(0, {prop_at(1, from_far(0.0F, 0.0F, 0.0F), 800.0F)});
        // Just inside two opposite corners of the leaf while it is still. Rolled by 5 degrees or
        // more, it has left the one that its slide takes it away from.
        const auto in_both_corners = [&]() {
            const auto drawn = scene.draw();
            return colour_at(drawn, 0.56F, 0.56F) != background && colour_at(drawn, -0.56F, -0.56F) != background;
        };
        CHECK(in_both_corners());
        scene.renderer.advance(0.0F);
        CHECK(in_both_corners());
        // A moment at which the wind has the leaf rolled by 20 of a turn's 1024 at the least.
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

TEST_CASE("a prop of the scenery is lit by the day, with a light placed by its ball and dimmed by its shade") {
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
    // With a ball of 1024 units the light stands 4096 units off along each axis: 0.57735 of it
    // falls on a face that looks up, from 7094.5 units away of the 32768 it reaches.
    const auto with_shade = [](std::uint8_t shade) {
        auto prop = prop_at(1, from_far(0.0F, 30.0F, 0.0F), 64.0F);
        prop.radius = 1024.0F;
        prop.shade = shade;
        return std::vector{prop};
    };
    scene.renderer.set_block(0, with_shade(255));

    // 0.78349 x 0.57735 from the light, and 0.18775 around.
    check_colour(scene.draw(), 0.0F, 0.0F, {128, 64, 32});

    SUBCASE("the factors weigh the light on a face, which is never more than full, and the ambient light") {
        scene.renderer.factors = {1.33F, 0.5F, 0.5F};
        // 0.57735 and 0.165 + 0.18775.
        check_colour(scene.draw(), 0.0F, 0.0F, {186, 93, 47});
    }
    SUBCASE("the shade of the ground dims it") {
        scene.renderer.set_block(0, with_shade(128));
        // 0.50196 x 0.45235, and 0.12549 around.
        check_colour(scene.draw(), 0.0F, 0.0F, {70, 35, 18});
    }
    SUBCASE("the colour of the day colours it") {
        scene.renderer.day.ground = {128.0F, 255.0F, 255.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {83, 64, 32});
    }
    SUBCASE("the light stands by the middle of the ball, not where the prop stands") {
        auto prop = with_shade(255);
        // The light is then straight above the sheet, 4096 units away.
        prop[0].centre = {prop[0].position.x + 4096.0F, prop[0].position.y, prop[0].position.z + 4096.0F};
        scene.renderer.set_block(0, prop);
        // 0.875 of it, and 0.18775 around.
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
    SUBCASE("without the light of the day a prop stands in the renderer's own") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
    }
}

TEST_CASE("a prop with light factors of its own is lit by them, and the others by the renderer's") {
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

    // The light falls on each as on the scenery's: 0.78349 x 0.57735 of it at full strength, and
    // 0.18775 around.
    const Rgb usual{128, 64, 32};
    const Rgb brightly{186, 93, 47};
    // Half of 0.45235, and 0.18775 around.
    const Rgb dimly{83, 41, 21};
    auto drawn = scene.draw();
    CHECK(scene.renderer.props_in_sight() == 6);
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
    SUBCASE("the renderer's factors do not weigh its light") {
        scene.renderer.factors = bright;
        drawn = scene.draw();
        check_colour(drawn, -0.5F, 0.5F, dimly);
        check_colour(drawn, 0.0F, 0.5F, brightly);
        check_colour(drawn, 0.5F, -0.5F, dimly);
    }
    SUBCASE("its shade dims it, and the colour of the day colours it") {
        auto shaded = standing_at(-200.0F, -200.0F, data::LightFactors{1.0F, 0.0F, 0.0F});
        shaded.shade = 128;
        scene.renderer.set_placed(0, {shaded});
        check_colour(scene.draw(), -0.5F, -0.5F, {70, 35, 18});
        scene.renderer.set_placed(0, {standing_at(-200.0F, -200.0F, data::LightFactors{1.0F, 0.0F, 0.0F})});
        scene.renderer.day.ground = {128.0F, 255.0F, 255.0F};
        check_colour(scene.draw(), -0.5F, -0.5F, {83, 64, 32});
    }
    SUBCASE("its light stands by the middle of its ball, not where it stands") {
        auto aside = standing_at(-200.0F, -200.0F, dim);
        // The light is then straight above the sheet, 4096 units away: 0.875 of half of it, and
        // 0.18775 around.
        aside.centre = {aside.position.x + 4096.0F, aside.position.y, aside.position.z + 4096.0F};
        scene.renderer.set_placed(0, {aside});
        check_colour(scene.draw(), -0.5F, -0.5F, {125, 63, 31});
    }
    SUBCASE("without the light of the day it stands in the renderer's own") {
        scene.renderer.lit = false;
        drawn = scene.draw();
        check_colour(drawn, -0.5F, -0.5F, paint);
        check_colour(drawn, 0.5F, 0.5F, paint);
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
    CHECK(scene.renderer.props_in_sight() == 2);
    check_colour(drawn, 0.3F, -0.2F, paint);
    check_colour(drawn, -0.5F, 0.4F, paint);

    SUBCASE("the placed ones") {
        scene.renderer.placed_shown = false;
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.props_in_sight() == 1);
        check_colour(drawn, 0.3F, -0.2F, paint);
        check_colour(drawn, -0.5F, 0.4F, background);
    }
    SUBCASE("the scenery's") {
        scene.renderer.props_shown = false;
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.props_in_sight() == 1);
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.5F, 0.4F, paint);
        scene.renderer.placed_shown = false;
        CHECK(scene.renderer.prop_count() == 0);
        check_colour(scene.draw(), -0.5F, 0.4F, background);
        CHECK(scene.renderer.props_in_sight() == 0);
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
    SUBCASE("they go with the block, and a block may have them alone") {
        scene.renderer.set_placed(41, {prop_at(7, from_far(700.0F, 0.0F, 700.0F), 200.0F)});
        CHECK(scene.renderer.has_block(41));
        CHECK(scene.renderer.prop_count() == 3);
        scene.renderer.drop_block(40);
        CHECK(scene.renderer.prop_count() == 1);
        drawn = scene.draw();
        CHECK(scene.renderer.props_in_sight() == 1);
        check_colour(drawn, 0.3F, -0.2F, background);
        check_colour(drawn, -0.5F, 0.4F, background);
        check_colour(drawn, 0.7F, 0.7F, paint);
    }
    SUBCASE("one of a model the renderer was not given is refused, and the block stays as it was") {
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
    SUBCASE("placed props far from the scenery's are left out on their own when out of sight") {
        scene.renderer.set_placed(40, {prop_at(7, from_far(50000.0F, 0.0F, 0.0F), 200.0F)});
        drawn = scene.draw();
        CHECK(scene.renderer.props_in_sight() == 1);
        check_colour(drawn, 0.3F, -0.2F, paint);
        scene.look_straight_at(far_east + 50000.0, far_north, 1000.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        CHECK(scene.renderer.props_in_sight() == 1);
    }
}

TEST_CASE("the monsters and the items placed on a block are drawn with it, and each of the two can be hidden") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    // One number, in three of the game's tables.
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
    CHECK(scene.renderer.props_in_sight() == 1);
    CHECK(scene.renderer.monsters_in_sight() == 1);
    CHECK(scene.renderer.items_in_sight() == 2);

    SUBCASE("the monsters") {
        scene.renderer.monsters_shown = false;
        CHECK(scene.renderer.monster_count() == 0);
        CHECK(scene.renderer.item_count() == 2);
        check(paint, background, green);
        CHECK(scene.renderer.props_in_sight() == 1);
        CHECK(scene.renderer.monsters_in_sight() == 0);
        CHECK(scene.renderer.items_in_sight() == 2);
    }
    SUBCASE("the items") {
        scene.renderer.items_shown = false;
        CHECK(scene.renderer.monster_count() == 1);
        CHECK(scene.renderer.item_count() == 0);
        check(paint, red, background);
        CHECK(scene.renderer.props_in_sight() == 1);
        CHECK(scene.renderer.monsters_in_sight() == 1);
        CHECK(scene.renderer.items_in_sight() == 0);
    }
    SUBCASE("and they stay when the props are hidden") {
        scene.renderer.props_shown = false;
        scene.renderer.placed_shown = false;
        check(background, red, green);
        CHECK(scene.renderer.props_in_sight() == 0);
        CHECK(scene.renderer.monsters_in_sight() == 1);
        CHECK(scene.renderer.items_in_sight() == 2);
    }
    SUBCASE("those out of sight are not counted among those in sight") {
        scene.look_straight_at(far_east - 500.0, far_north - 600.0, 150.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
        CHECK(scene.renderer.props_in_sight() == 0);
        CHECK(scene.renderer.monsters_in_sight() == 0);
        CHECK(scene.renderer.items_in_sight() == 1);
        scene.look_straight_at(far_east - 500.0, far_north + 400.0, 150.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, red);
        CHECK(scene.renderer.props_in_sight() == 0);
        CHECK(scene.renderer.monsters_in_sight() == 1);
        CHECK(scene.renderer.items_in_sight() == 0);

        scene.renderer.set_monsters(40, {prop_at(7, from_far(-500.0F, 0.0F, 400.0F), 200.0F),
                                         prop_at(7, from_far(700.0F, 0.0F, -700.0F), 200.0F)});
        scene.draw();
        CHECK(scene.renderer.monsters_in_sight() == 1);
    }
    SUBCASE("given again, they take the place of those the block had") {
        scene.renderer.set_monsters(40, {});
        scene.renderer.set_items(40, {prop_at(7, from_far(0.0F, 0.0F, 0.0F), 200.0F)});
        CHECK(scene.renderer.monster_count() == 0);
        CHECK(scene.renderer.item_count() == 1);
        CHECK(scene.renderer.prop_count() == 1);
        check(paint, background, background);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
    }
    SUBCASE("they go with the block, and a block may have them alone") {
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
        CHECK(scene.renderer.monsters_in_sight() == 1);
        CHECK(scene.renderer.items_in_sight() == 1);
    }
}

TEST_CASE("a monster of the scenery moves as its body's animation has it, and all of one body alike") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_body(3, sliding_sheet(red));
    scene.renderer.set_body(4, sheet(1.0F, 1.0F, green));
    scene.renderer.set_monsters(40, {prop_at(3, from_far(-600.0F, 0.0F, 500.0F), 300.0F),
                                     prop_at(3, from_far(-600.0F, 0.0F, -500.0F), 300.0F),
                                     prop_at(4, from_far(-600.0F, 0.0F, 0.0F), 300.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // Where the sliding ones are, as far to the right of where they stand.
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

    SUBCASE("by the time that has passed, whether it was in sight or not") {
        scene.look_straight_at(far_east + 50000.0, far_north, 1000.0F);
        scene.renderer.advance(1.0F);
        scene.draw();
        CHECK(scene.renderer.monsters_in_sight() == 0);
        scene.look_straight_at(far_east, far_north, 1000.0F);
        check_slid_by(0.3F);
        CHECK(scene.renderer.monsters_in_sight() == 3);
    }
    SUBCASE("and time does not go back") {
        scene.renderer.advance(1.0F);
        scene.renderer.advance(-0.5F);
        check_slid_by(0.3F);
    }
}

namespace {

// A sliding sheet with a hand, a sheet and a half along the file's x from its middle.
model::Drawable body_with_a_hand(const Rgb& colour) {
    auto body = sliding_sheet(colour);
    formats::Gr2Transform beside;
    beside.flags = 1;
    beside.position = {1.5F, 0.0F, 0.0F};
    body.models[0].bones.push_back({"hand", 0, beside, model::identity});
    return body;
}

// A sliding sheet that lies a sheet and a half up the picture from where it is placed.
model::Drawable hat(const Rgb& colour) {
    auto drawable = sliding_sheet(colour);
    for (auto& vertex : drawable.meshes[0].vertices) {
        vertex.position.y -= 1.5F;
    }
    return drawable;
}

} // namespace

TEST_CASE("what a monster of the scenery holds is drawn at its bone, and what it wears on its skeleton") {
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
    // A sword half as large as the body would make it, and a hat.
    const std::vector<terrain::WornPiece> pieces{{0, 7, std::size_t{1}, 0.5F}, {0, 8, std::nullopt, 1.0F}};
    scene.renderer.set_block(40, {prop_at(7, from_far(300.0F, 50.0F, -200.0F), 400.0F)});
    scene.renderer.set_monsters(40, monsters, pieces);
    scene.renderer.set_items(40, {prop_at(7, from_far(700.0F, 20.0F, 700.0F), 200.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);
    CHECK(scene.renderer.monster_count() == 1);
    CHECK(scene.renderer.item_count() == 1);

    // Where the monster stands, as far to the right as it has slid; the hand is on the side `hand`.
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
        CHECK(scene.renderer.props_in_sight() == 1);
        CHECK(scene.renderer.monsters_in_sight() == monsters_seen);
        CHECK(scene.renderer.pieces_in_sight() == pieces_seen);
        CHECK(scene.renderer.items_in_sight() == 1);
    };
    check(-0.5F, 0.0F, 1.0F, true);
    check_counts(1, 2);

    SUBCASE("and goes with the monster as its animation moves it") {
        scene.renderer.advance(1.0F);
        check(-0.5F, 0.2F, 1.0F, true);
        scene.renderer.advance(0.5F);
        check(-0.5F, 0.1F, 1.0F, true);
        check_counts(1, 2);
    }
    SUBCASE("on the other side of a monster that is mirrored") {
        auto turned_round = monsters;
        turned_round[0].placement = model::mirrored(turned_round[0].placement);
        scene.renderer.set_monsters(40, turned_round, pieces);
        check(-0.5F, 0.0F, -1.0F, true);
        check_counts(1, 2);
        scene.renderer.advance(1.0F);
        check(-0.5F, -0.2F, -1.0F, true);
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
    SUBCASE("that of a monster out of sight is not drawn, nor counted") {
        scene.look_straight_at(far_east + 300.0, far_north - 200.0, 150.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        CHECK(scene.renderer.props_in_sight() == 1);
        CHECK(scene.renderer.monsters_in_sight() == 0);
        CHECK(scene.renderer.pieces_in_sight() == 0);
        // The hand alone in the picture: what it holds is in sight on its own.
        scene.look_straight_at(far_east - 200.0, far_north + 400.0, 60.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
        CHECK(scene.renderer.monsters_in_sight() == 0);
        CHECK(scene.renderer.pieces_in_sight() == 1);
        scene.renderer.advance(1.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        scene.look_straight_at(far_east, far_north + 400.0, 60.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, green);
    }
    SUBCASE("given again without it, the monsters are bare, and it goes with the block") {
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
        CHECK(scene.renderer.pieces_in_sight() == 0);
    }
    SUBCASE("a renderer refuses what does not fit the block and keeps what the block had") {
        using Pieces = std::vector<terrain::WornPiece>;
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, Pieces{{1, 7, std::size_t{1}, 0.5F}}),
                             "block 40 has a monster that wears something and is not of the block",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, Pieces{{0, 8, std::size_t{1}, 0.5F}}),
                             "block 40 has a monster that wears item model 8, which the scenery was not given",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, Pieces{{0, 7, std::size_t{2}, 0.5F}}),
                             "block 40 has a monster that wears something at a bone that body 7 does not have",
                             render::RenderError);
        CHECK_THROWS_WITH_AS(
            scene.renderer.set_monsters(40, monsters, Pieces{{0, 7, std::nullopt, 1.0F}}),
            "block 40 has a monster that wears item model 7 as body 7 wears it, which the scenery was not given",
            render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_monsters(41, monsters, Pieces{{0, 9, std::size_t{0}, 1.0F}}),
                        render::RenderError);
        CHECK_FALSE(scene.renderer.has_block(41));
        CHECK_THROWS_WITH_AS(scene.renderer.set_worn_model(8, 7, hat(white)),
                             "the scenery has item model 8 as body 7 wears it already", render::RenderError);
        check(-0.5F, 0.0F, 1.0F, true);
        check_counts(1, 2);
    }
}

TEST_CASE("a monster and an item of the scenery are left out from where a prop is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_body(1, sheet(1.0F, 1.0F, red));
    scene.renderer.set_item_model(1, sheet(1.0F, 1.0F, green));
    // Gone 2048 units short of the view's end.
    scene.renderer.view_distance = 10000.0F;
    scene.renderer.set_monsters(0, {prop_at(1, from_far(-3000.0F, 100.0F, 0.0F), 2000.0F)});
    scene.renderer.set_items(0, {prop_at(1, from_far(3000.0F, 100.0F, 0.0F), 2000.0F)});

    // 7616 units from each.
    scene.look_down_from(far_east, 100.0 + 7000.0, far_north);
    auto drawn = scene.draw();
    check_colour(drawn, -3.0F / 7.0F, 0.0F, red);
    check_colour(drawn, 3.0F / 7.0F, 0.0F, green);
    CHECK(scene.renderer.monsters_in_sight() == 1);
    CHECK(scene.renderer.items_in_sight() == 1);

    // 8078 units.
    scene.look_down_from(far_east, 100.0 + 7500.0, far_north);
    drawn = scene.draw();
    check_colour(drawn, -0.4F, 0.0F, background);
    check_colour(drawn, 0.4F, 0.0F, background);
    CHECK(scene.renderer.monsters_in_sight() == 0);
    CHECK(scene.renderer.items_in_sight() == 0);

    scene.renderer.view_distance = 10200.0F;
    drawn = scene.draw();
    check_colour(drawn, -0.4F, 0.0F, red);
    check_colour(drawn, 0.4F, 0.0F, green);

    // A view that ends before the fading does has neither.
    for (const auto& [east, colour] : {std::pair{-3000.0, red}, std::pair{3000.0, green}}) {
        scene.look_down_from(far_east + east, 100.0 + 500.0, far_north);
        scene.renderer.view_distance = 2600.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, colour);
        scene.renderer.view_distance = 1000.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        CHECK(scene.renderer.monsters_in_sight() == 0);
        CHECK(scene.renderer.items_in_sight() == 0);
    }
}

TEST_CASE("a scenery renderer refuses a monster of a body and an item of a model it was not given") {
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

    CHECK_THROWS_WITH_AS(scene.renderer.set_body(1, sheet(2.0F, 2.0F)), "the scenery has body 1 already",
                         render::RenderError);
    CHECK_THROWS_WITH_AS(scene.renderer.set_item_model(2, sheet(2.0F, 2.0F)), "the scenery has item model 2 already",
                         render::RenderError);

    scene.renderer.set_monsters(0, {prop_at(1, from_far(0.0F, 0.0F, 0.0F), 400.0F)});
    scene.renderer.set_items(0, {prop_at(2, from_far(500.0F, 0.0F, 500.0F), 400.0F)});
    scene.look_straight_at(far_east, far_north, 1000.0F);

    // A number that is a model's, or the model of an item's, is not a body's for that.
    CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(0, {prop_at(1, from_far(-500.0F, 0.0F, -500.0F), 400.0F),
                                                         prop_at(5, from_far(0.0F, 0.0F, 0.0F), 400.0F)}),
                         "block 0 has something of body 5, which the scenery was not given", render::RenderError);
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

TEST_CASE("a monster of the scenery that shows other pictures is drawn as the body given with those pictures") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    using Swaps = std::vector<data::TextureSwap>;
    const Swaps hair{{"head", "pictures/", "headhair"}};
    const Swaps scar{{"face", "pictures/", "facescar"}, {"head", "pictures/", "headhair"}};
    SceneryScene scene(*graphics);
    scene.renderer.set_body(7, sheet(1.0F, 1.0F, red));
    scene.renderer.set_dressed_body(7, hair, sheet(1.0F, 1.0F, green));
    scene.renderer.set_dressed_body(7, scar, sheet(1.0F, 1.0F));
    CHECK(scene.renderer.has_dressed_body(7, hair));
    CHECK(scene.renderer.has_dressed_body(7, scar));
    CHECK_FALSE(scene.renderer.has_dressed_body(7, {}));
    CHECK_FALSE(scene.renderer.has_dressed_body(7, Swaps{{"head", "pictures/", "headbald"}}));
    CHECK_FALSE(scene.renderer.has_dressed_body(8, hair));
    CHECK_THROWS_WITH_AS(scene.renderer.set_dressed_body(7, hair, sheet(2.0F, 2.0F)),
                         "the scenery has body 7 with those pictures already", render::RenderError);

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
    CHECK(scene.renderer.monsters_in_sight() == 3);

    SUBCASE("and as its body is when it is given without them") {
        scene.renderer.set_monsters(40, monsters);
        check(red, red, red);
    }
    SUBCASE("a look that the scenery was not given is refused, and the block keeps its monsters") {
        const std::vector<terrain::DressedMonster> bald{{0, Swaps{{"head", "pictures/", "headbald"}}}};
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, {}, bald),
                             "block 40 has a monster that wears pictures on body 7 that the scenery was not given",
                             render::RenderError);
        const std::vector<terrain::DressedMonster> of_another{{3, hair}};
        CHECK_THROWS_WITH_AS(scene.renderer.set_monsters(40, monsters, {}, of_another),
                             "block 40 has a monster that wears other pictures and is not of the block",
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

TEST_CASE("a prop of the scenery is left out from where the game has let it fade to nothing") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_model(1, sheet(1.0F, 1.0F));
    // Gone 2048 units short of the view's end.
    scene.renderer.view_distance = 10000.0F;
    auto prop = prop_at(1, from_far(0.0F, 100.0F, 0.0F), 4000.0F);
    // How far the prop is counts, not how far the middle of its ball.
    prop.centre = from_far(0.0F, 100.0F, 3000.0F);
    prop.radius = 6000.0F;
    scene.renderer.set_block(0, {prop});

    scene.look_down_from(far_east, 100.0 + 7900.0, far_north);
    check_colour(scene.draw(), 0.0F, 0.0F, paint);
    CHECK(scene.renderer.props_in_sight() == 1);

    scene.look_down_from(far_east, 100.0 + 8000.0, far_north);
    check_colour(scene.draw(), 0.0F, 0.0F, background);
    CHECK(scene.renderer.props_in_sight() == 0);

    scene.renderer.view_distance = 10100.0F;
    check_colour(scene.draw(), 0.0F, 0.0F, paint);

    // A view that ends before the fading does has no props.
    scene.look_down_from(far_east, 100.0 + 500.0, far_north);
    scene.renderer.view_distance = 2600.0F;
    check_colour(scene.draw(), 0.0F, 0.0F, paint);
    scene.renderer.view_distance = 1000.0F;
    check_colour(scene.draw(), 0.0F, 0.0F, background);
    CHECK(scene.renderer.props_in_sight() == 0);
}

TEST_CASE("fog hides a prop of the scenery by how far from the eye it is") {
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
        const auto at = middle_of_pixel(x, y);
        const float left = level::Fog::left(500.0F, 1500.0F, 1000.0F * glm::length(glm::vec3(at, 1.0F)));
        check_colour(drawn, x, y, as_drawn(mixed(haze, {200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F}, left)));
    }
    check_colour(drawn, 0.0F, 0.0F, {100, 114, 25});
}

TEST_CASE("a scenery renderer refuses a prop of a model it was not given, and a model it has") {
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

namespace {

// The block that `far_east`, `far_north` lies in.
constexpr std::uint32_t far_block = 12 * 16 + 14;
constexpr float eye_height = 5000.0F;

// Red and green above white and black, each `side / 2` pixels wide and high and of that alpha.
formats::Picture quarters_of(std::uint32_t side, std::uint8_t alpha = 255) {
    formats::Picture quarters{side, side, true, {}};
    for (std::uint32_t y = 0; y < side; ++y) {
        for (std::uint32_t x = 0; x < side; ++x) {
            const Rgb colour = upright_quarters[y / (side / 2) * 2 + x / (side / 2)];
            for (const int part : {colour[0], colour[1], colour[2], int{alpha}}) {
                quarters.rgba.push_back(static_cast<std::byte>(part));
            }
        }
    }
    return quarters;
}

terrain::CoverSprite sprite_at(const formats::Vec3& position, float width, float height, std::uint16_t kind = 1) {
    terrain::CoverSprite sprite;
    sprite.kind = kind;
    sprite.position = position;
    sprite.width = width;
    sprite.height = height;
    sprite.shade = 255;
    return sprite;
}

// A scene with one sprite 1000 wide and high, and the eye 1000 from its middle wherever it
// looks at it from: the sprite reaches halfway to each edge of the picture.
struct CoverScene : SceneryScene {
    explicit CoverScene(const render::Device& graphics) : SceneryScene(graphics) {}

    void stand(const formats::Picture& picture, float sway = 0.0F, bool mirrored = false) {
        renderer.set_sprite_kind(1, picture, sway);
        auto sprite = sprite_at(middle, 1000.0F, 1000.0F);
        sprite.mirrored = mirrored;
        renderer.set_cover(far_block, std::vector{sprite});
    }

    void look_at_it(float turned = 0.0F, float up = 0.0F, double from = 1000.0) {
        const glm::dvec3 ahead{std::sin(turned) * std::cos(up), std::sin(up), std::cos(turned) * std::cos(up)};
        look_from(glm::dvec3{middle.x, middle.y, middle.z} - from * ahead, turned, up);
    }

    formats::Vec3 middle = from_far(0.0F, eye_height, 0.0F);
};

// The four corners of a shape that bulges nowhere, as they show: the paint is just inside each
// and the background just outside it.
void check_corners(const formats::Picture& drawn, const std::array<glm::vec2, 4>& corners, const Rgb& colour) {
    const glm::vec2 middle = (corners[0] + corners[1] + corners[2] + corners[3]) / 4.0F;
    for (const auto& corner : corners) {
        const glm::vec2 inwards = glm::sign(middle - corner) * 0.05F;
        check_colour(drawn, corner.x + inwards.x, corner.y + inwards.y, colour);
        check_colour(drawn, corner.x - inwards.x, corner.y + inwards.y, background);
        check_colour(drawn, corner.x + inwards.x, corner.y - inwards.y, background);
    }
}

// Upper left, upper right, lower left and lower right of a sprite 1000 wide and high that is
// 1000 ahead, with its top that far to the right and that much deeper into the view.
std::array<glm::vec2, 4> swayed_corners(float aside, float deeper) {
    const float top = 1000.0F + deeper;
    return {{{(-500.0F + aside) / top, 500.0F / top},
             {(500.0F + aside) / top, 500.0F / top},
             {-0.5F, -0.5F},
             {0.5F, -0.5F}}};
}

} // namespace

TEST_CASE("a sprite of the ground cover stands upright, across where the camera looks on the level") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    CHECK(scene.renderer.sprite_count() == 1);

    for (const float turned : {0.0F, 0.7F, glm::half_pi<float>(), 2.5F, -2.0F}) {
        CAPTURE(turned);
        scene.look_at_it(turned);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);
        CHECK(scene.renderer.sprites_in_sight() == 1);
    }

    SUBCASE("it does not lean back for a camera that looks down on it") {
        const float down = glm::radians(30.0F);
        scene.look_at_it(0.4F, -down);
        const auto drawn = scene.draw();
        // Its top is nearer than its middle and its foot farther.
        const float top = 500.0F * std::cos(down) / (1000.0F - 500.0F * std::sin(down));
        const float foot = -500.0F * std::cos(down) / (1000.0F + 500.0F * std::sin(down));
        check_colour(drawn, 0.2F, top - 0.12F, green);
        check_colour(drawn, 0.2F, top + 0.06F, background);
        check_colour(drawn, 0.2F, foot + 0.06F, black);
        check_colour(drawn, 0.2F, foot - 0.06F, background);
        check_colour(drawn, -0.2F, 0.2F, red);
    }
    SUBCASE("its picture goes round at its edges, where the top row is mixed with the bottom one") {
        scene.look_at_it();
        const auto drawn = scene.draw();
        // A pixel of the frame is 7/32 of one of the picture's: the first is the half of it past
        // the edge.
        const float into_the_first = 0.5F * 7.0F / 32.0F;
        const auto at_the_top = [&](const Rgb& top, const Rgb& bottom) {
            level::Colour colour{};
            for (std::size_t part = 0; part < 3; ++part) {
                const float share = 0.5F + into_the_first;
                colour[part] = (static_cast<float>(top[part]) * share +
                                static_cast<float>(bottom[part]) * (1.0F - share)) / 255.0F;
            }
            return as_drawn(colour);
        };
        check_colour(drawn, -0.25F, 0.49F, at_the_top(red, white));
        check_colour(drawn, 0.25F, 0.49F, at_the_top(green, black));
    }
    SUBCASE("nor does it roll with a camera that does: it is wide along the level") {
        const float rolled = glm::radians(30.0F);
        scene.eye = glm::dvec3{scene.middle.x, scene.middle.y, scene.middle.z} - glm::dvec3{0.0, 0.0, 1000.0};
        scene.eye_to_clip = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                            glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F),
                                          glm::vec3(std::sin(rolled), std::cos(rolled), 0.0F));
        const auto drawn = scene.draw();
        // Where the camera shows a place that many units east of the sprite's middle and above it.
        const auto shown_at = [&](glm::vec2 place) {
            return glm::vec2{place.x * std::cos(rolled) - place.y * std::sin(rolled),
                             place.x * std::sin(rolled) + place.y * std::cos(rolled)} /
                   1000.0F;
        };
        const std::array<std::pair<glm::vec2, Rgb>, 4> corners{
            {{{-1.0F, 1.0F}, red}, {{1.0F, 1.0F}, green}, {{-1.0F, -1.0F}, white}, {{1.0F, -1.0F}, black}}};
        for (const auto& [corner, colour] : corners) {
            const auto inside = shown_at(corner * 400.0F);
            const auto outside = shown_at(corner * 575.0F);
            check_colour(drawn, inside.x, inside.y, colour);
            check_colour(drawn, outside.x, outside.y, background);
        }
        for (const glm::vec2 side : {glm::vec2{0.0F, 1.0F}, {1.0F, 0.0F}, {0.0F, -1.0F}, {-1.0F, 0.0F}}) {
            const auto outside = shown_at(side * 560.0F);
            check_colour(drawn, outside.x, outside.y, background);
        }
    }
    SUBCASE("seen from straight above it is a line, which covers nothing") {
        scene.look_down_from(far_east, double{eye_height} + 1000.0, far_north);
        const auto drawn = scene.draw();
        for (const float at : {-0.4F, 0.0F, 0.4F}) {
            check_colour(drawn, at, 0.0F, background);
            check_colour(drawn, 0.0F, at, background);
        }
    }
    SUBCASE("the scenery can be drawn without it") {
        scene.look_at_it();
        scene.renderer.cover_shown = false;
        check_colour(scene.draw(), -0.25F, 0.25F, background);
        scene.renderer.cover_shown = true;
        check_colour(scene.draw(), -0.25F, 0.25F, red);
    }
    SUBCASE("it goes with its block") {
        scene.look_at_it();
        scene.renderer.drop_block(far_block);
        CHECK(scene.renderer.sprite_count() == 0);
        check_colour(scene.draw(), -0.25F, 0.25F, background);
        CHECK(scene.renderer.sprites_in_sight() == 0);
    }
}

TEST_CASE("a sprite of the ground cover shows its picture from the first pixel to the last, not past it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    // One pixel of each colour: the sprite's middle is the middle of the first, and its far
    // corner is where the four meet.
    scene.stand(quarters_of(2));
    scene.look_at_it();
    const auto drawn = scene.draw();
    const auto expected = [](glm::vec2 at) {
        // How far from the middle of the first pixel, in pixels of the picture.
        const float across = std::abs(at.x);
        const float down = std::abs(at.y);
        level::Colour colour{};
        for (std::size_t part = 0; part < 3; ++part) {
            const auto of = [&](std::size_t quarter) { return static_cast<float>(upright_quarters[quarter][part]); };
            const float above = of(0) + (of(1) - of(0)) * across;
            const float below = of(2) + (of(3) - of(2)) * across;
            colour[part] = (above + (below - above) * down) / 255.0F;
        }
        return as_drawn(colour);
    };
    const float pixel = 1.0F / 32.0F;
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{8.0F, 0.0F}, std::pair{0.0F, -8.0F},
                               std::pair{13.0F, -13.0F}, std::pair{-10.0F, 10.0F}, std::pair{14.0F, 6.0F}}) {
        check_colour(drawn, x * pixel, y * pixel, expected(middle_of_pixel(x * pixel, y * pixel)));
    }
    // Red but for the half of a pixel of the frame.
    check_colour(drawn, 0.0F, 0.0F, {251, 8, 4});
}

TEST_CASE("every second sprite of a square shows its picture the other way round") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8), 0.0F, true);
    for (const float turned : {0.0F, 2.0F}) {
        CAPTURE(turned);
        scene.look_at_it(turned);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, {green, red, black, white});
    }
}

TEST_CASE("a block's ground cover is drawn kind by kind, each sprite of its own size where it stands") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 200, 100, 50), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 0, 255, 0), 0.0F);
    CHECK(scene.renderer.has_sprite_kind(2));
    CHECK(!scene.renderer.has_sprite_kind(3));
    // 1000 ahead of an eye that looks north: one to the left, two to the right, one above the other.
    scene.renderer.set_cover(far_block,
                             std::vector{
                                 sprite_at(from_far(400.0F, eye_height + 300.0F, 1000.0F), 400.0F, 200.0F, 2),
                                 sprite_at(from_far(-500.0F, eye_height, 1000.0F), 200.0F, 800.0F, 1),
                                 sprite_at(from_far(400.0F, eye_height - 300.0F, 1000.0F), 200.0F, 400.0F, 2),
                             });
    CHECK(scene.renderer.sprite_count() == 3);
    scene.look_from({far_east, double{eye_height}, far_north});
    const auto drawn = scene.draw();
    CHECK(scene.renderer.sprites_in_sight() == 3);
    check_corners(drawn, {{{-0.6F, 0.4F}, {-0.4F, 0.4F}, {-0.6F, -0.4F}, {-0.4F, -0.4F}}}, paint);
    check_corners(drawn, {{{0.2F, 0.4F}, {0.6F, 0.4F}, {0.2F, 0.2F}, {0.6F, 0.2F}}}, green);
    check_corners(drawn, {{{0.3F, -0.1F}, {0.5F, -0.1F}, {0.3F, -0.5F}, {0.5F, -0.5F}}}, green);

    SUBCASE("a block that is given again has what it is given") {
        scene.renderer.set_cover(far_block,
                                 std::vector{sprite_at(from_far(0.0F, eye_height, 1000.0F), 400.0F, 400.0F, 1)});
        CHECK(scene.renderer.sprite_count() == 1);
        const auto again = scene.draw();
        check_corners(again, {{{-0.2F, 0.2F}, {0.2F, 0.2F}, {-0.2F, -0.2F}, {0.2F, -0.2F}}}, paint);
        check_colour(again, -0.5F, 0.0F, background);
        check_colour(again, 0.4F, 0.3F, background);
    }
    SUBCASE("a block without sprites has none") {
        scene.renderer.set_cover(far_block, {});
        CHECK(scene.renderer.sprite_count() == 0);
        check_colour(scene.draw(), -0.5F, 0.0F, background);
    }
    SUBCASE("a kind is given once, with a picture that is not empty, before the sprites that are of it") {
        CHECK_THROWS_AS(scene.renderer.set_sprite_kind(1, plain(4, 1, 2, 3), 0.0F), render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_sprite_kind(5, formats::Picture{}, 0.0F), render::RenderError);
        CHECK(!scene.renderer.has_sprite_kind(5));
        CHECK_THROWS_AS(
            scene.renderer.set_cover(3, std::vector{sprite_at(from_far(0.0F, 0.0F, 0.0F), 1.0F, 1.0F, 7)}),
            render::RenderError);
        CHECK(scene.renderer.sprite_count() == 3);
        check_colour(scene.draw(), -0.5F, 0.0F, paint);
    }
}

TEST_CASE("a sprite of the ground cover is drawn where the alpha of its picture is 40 of 255 or more, and whole") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    // The left half just under what is drawn, the right half just at it.
    formats::Picture picture{8, 8, true, {}};
    for (std::uint32_t at = 0; at < 64; ++at) {
        for (const int part : {200, 100, 50, at % 8 < 4 ? 39 : 40}) {
            picture.rgba.push_back(static_cast<std::byte>(part));
        }
    }
    scene.stand(picture);
    scene.look_at_it();
    const auto drawn = scene.draw();
    for (const float y : {-0.4F, 0.0F, 0.4F}) {
        check_colour(drawn, -0.25F, y, background);
        check_colour(drawn, 0.3F, y, paint);
        check_colour(drawn, 0.45F, y, paint);
    }
}

TEST_CASE("the ground cover has the light of the day on the ground, by the shade of each sprite") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 255, 255, 255), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 200, 100, 50), 0.0F);
    auto in_the_sun = sprite_at(from_far(-500.0F, eye_height, 1000.0F), 400.0F, 400.0F, 1);
    auto in_the_shade = sprite_at(from_far(0.0F, eye_height, 1000.0F), 400.0F, 400.0F, 1);
    in_the_shade.shade = 128;
    auto painted = sprite_at(from_far(500.0F, eye_height, 1000.0F), 400.0F, 400.0F, 2);
    painted.shade = 128;
    scene.renderer.set_cover(far_block, std::vector{in_the_sun, in_the_shade, painted});
    scene.look_from({far_east, double{eye_height}, far_north});
    scene.renderer.lit = true;
    scene.renderer.day.ground = {200.0F, 100.0F, 51.0F};
    scene.renderer.day.water = {7.0F, 7.0F, 7.0F};

    const auto drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.0F, {200, 100, 51});
    // Each part is what is whole of the day's by 128 of 255.
    check_colour(drawn, 0.0F, 0.0F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.0F, {78, 20, 5});

    SUBCASE("and none when the scenery is unlit") {
        scene.renderer.lit = false;
        const auto unlit = scene.draw();
        check_colour(unlit, -0.5F, 0.0F, white);
        check_colour(unlit, 0.0F, 0.0F, white);
        check_colour(unlit, 0.5F, 0.0F, paint);
    }
}

TEST_CASE("fog hides the ground cover as it hides the ground, by how deep in the view a sprite is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(plain(4, 200, 100, 50));
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    const level::Colour own{200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F};
    // The ranges for things are not the ground's.
    scene.renderer.fog = level::Fog{haze, 500.0F, 1500.0F, 0.0F, 1.0F};

    for (const float turned : {0.0F, 1.1F}) {
        CAPTURE(turned);
        scene.look_at_it(turned);
        const auto drawn = scene.draw();
        // As deep at its sides as in its middle, though farther from the eye there.
        for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.45F, 0.45F}, std::pair{-0.45F, -0.3F}}) {
            check_colour(drawn, x, y, as_drawn(mixed(haze, own, 0.5F)));
        }
        check_colour(drawn, 0.0F, 0.0F, {100, 114, 25});
    }

    SUBCASE("and by how deep each of its corners is, when they are not as deep") {
        // From above, the top of the sprite is 250 nearer than its middle and its foot 250 farther.
        const float down = glm::radians(30.0F);
        scene.look_at_it(0.0F, -down);
        const auto drawn = scene.draw();
        const auto left_at = [&](float y) {
            const float above_the_middle = 1000.0F * y / (std::cos(down) + y * std::sin(down));
            return level::Fog::left(500.0F, 1500.0F, 1000.0F - above_the_middle * std::sin(down));
        };
        CHECK(left_at(500.0F * std::cos(down) / 750.0F) == doctest::Approx(0.75));
        CHECK(left_at(-500.0F * std::cos(down) / 1250.0F) == doctest::Approx(0.25));
        for (const float y : {0.5F, 0.3125F, 0.0F, -0.3125F}) {
            check_colour(drawn, 0.0F, y, as_drawn(mixed(haze, own, left_at(middle_of_pixel(0.0F, y).y))));
        }
    }
    SUBCASE("from where it ends, the fog is all there is to see of a sprite") {
        scene.renderer.fog = level::Fog{haze, 500.0F, 900.0F, 0.0F, 1.0F};
        scene.look_at_it();
        check_colour(scene.draw(), 0.0F, 0.0F, as_drawn(haze));
    }
}

TEST_CASE("a sprite of the ground cover fades with its distance from the eye, and is gone before the view ends") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    const level::Colour own{200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F};
    const level::Colour behind{0.0F, 0.0F, 1.0F};
    const auto faded = [&](float view_distance, float distance, float alpha = 1.0F) {
        const float kept = static_cast<float>(terrain::cover_opacity(terrain::cover_reach(view_distance), distance));
        return as_drawn(mixed(behind, own, alpha * kept / 255.0F));
    };

    SUBCASE("from 0.66 of the view's distance to 0.85 of it") {
        scene.stand(plain(4, 200, 100, 50));
        scene.look_at_it();
        for (const float view_distance : {1600.0F, 1500.0F, 1400.0F, 1300.0F, 1250.0F}) {
            CAPTURE(view_distance);
            scene.renderer.view_distance = view_distance;
            const auto drawn = scene.draw();
            check_colour(drawn, 0.0F, 0.0F, faded(view_distance, 1000.0F));
            // The whole sprite fades by how far its middle is.
            check_colour(drawn, 0.45F, 0.45F, faded(view_distance, 1000.0F));
            CHECK(scene.renderer.sprites_in_sight() == 1);
        }
        scene.renderer.view_distance = 1600.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        scene.renderer.view_distance = 1400.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {144, 72, 108});

        // It is as far whichever way the camera looks at it from: from above, its middle is 1000 away.
        scene.look_at_it(0.9F, -1.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, faded(1400.0F, 1000.0F));
        // And off to the side of the view, where it is as far and not as deep.
        const glm::dvec3 middle{scene.middle.x, scene.middle.y, scene.middle.z};
        scene.look_from(middle - glm::dvec3{0.0, 0.0, 1000.0}, 0.5F);
        check_colour(scene.draw(), -0.5F, 0.0F, faded(1400.0F, 1000.0F));

        // What is left of it is a whole number of 255: with 40 it is drawn, where 39.3 would not be.
        scene.look_at_it();
        scene.renderer.view_distance = 1218.4F;
        REQUIRE(terrain::cover_opacity(terrain::cover_reach(1218.4F), 1000.0F) == 40);
        check_colour(scene.draw(), 0.0F, 0.0F, faded(1218.4F, 1000.0F));
        check_colour(scene.draw(), 0.0F, 0.0F, {31, 16, 223});

        // With less than 40 of 255 left of its alpha, nothing of it is drawn.
        scene.renderer.view_distance = 1210.0F;
        REQUIRE(terrain::cover_opacity(terrain::cover_reach(1210.0F), 1000.0F) < 40);
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        scene.renderer.view_distance = 1170.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
    }
    SUBCASE("only then is it mixed with what is behind it, by the alpha of its picture") {
        scene.stand(quarters_of(8, 128));
        scene.look_at_it();
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);
        scene.renderer.view_distance = 1450.0F;
        const float kept = static_cast<float>(terrain::cover_opacity(terrain::cover_reach(1450.0F), 1000.0F));
        REQUIRE(kept < 255.0F);
        REQUIRE(kept * 128.0F / 255.0F > 60.0F);
        const float left = kept / 255.0F * 128.0F / 255.0F;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.25F, 0.25F, as_drawn(mixed(behind, {1.0F, 0.0F, 0.0F}, left)));
        check_colour(drawn, -0.25F, -0.25F, as_drawn(mixed(behind, {1.0F, 1.0F, 1.0F}, left)));
    }
    SUBCASE("a view that ends where the fading would begin has no ground cover") {
        scene.stand(plain(4, 200, 100, 50));
        scene.look_at_it();
        scene.renderer.view_distance = 0.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        CHECK(scene.renderer.sprites_in_sight() == 0);
    }
}

TEST_CASE("the wind takes the top of a sprite of the ground cover aside and into the view, its foot stays") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    const float turn = 2.0F * std::numbers::pi_v<float> / 1024.0F;
    // Where the sway has gone 32 of a turn's 1024 further.
    scene.middle = from_far(390.0F, eye_height, 0.0F);
    REQUIRE(terrain::cover_lead(scene.middle) == 0.0F);
    // Of a kind that takes half of the wind's sway: how far aside and how much deeper.
    const auto half = [&](float seconds) {
        const auto sway = terrain::cover_sway_at(scene.renderer.rules, double{seconds});
        return std::pair{0.5F * sway.reach * std::sin(sway.phase * turn),
                         0.5F * sway.reach * 1.5F * std::sin((sway.phase + 768.0F) * turn)};
    };

    SUBCASE("a kind that does not sway stands still") {
        scene.stand(plain(4, 200, 100, 50), 0.0F);
        scene.look_at_it();
        scene.renderer.advance(3.3F);
        check_corners(scene.draw(), swayed_corners(0.0F, 0.0F), paint);
    }
    SUBCASE("a kind sways by its share of the wind's reach, which is the release's") {
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_it();
        // As the wind begins the top is as near as it comes: by half of one and a half times 256.
        CHECK(half(0.0F).first == 0.0F);
        CHECK(half(0.0F).second == doctest::Approx(-192.0));
        check_corners(scene.draw(), swayed_corners(0.0F, -192.0F), paint);

        scene.renderer.rules = terrain::steam_rules;
        check_corners(scene.draw(), swayed_corners(0.0F, -96.0F), paint);
    }
    SUBCASE("a sprite is ahead of the wind by where it stands") {
        // A quarter of a turn further on: 256 steps of 12 units.
        scene.middle = from_far(390.0F + 3072.0F, eye_height, 0.0F);
        REQUIRE(terrain::cover_lead(scene.middle) == 256.0F);
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_it();
        check_corners(scene.draw(), swayed_corners(128.0F, 0.0F), paint);
    }
    SUBCASE("aside is to the camera's right, and deeper is the way it looks, wherever that is") {
        scene.middle = from_far(390.0F + 3072.0F, eye_height, 0.0F);
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        for (const float turned : {1.3F, -2.6F}) {
            CAPTURE(turned);
            scene.look_at_it(turned);
            check_corners(scene.draw(), swayed_corners(128.0F, 0.0F), paint);
        }
        scene.middle = from_far(390.0F, eye_height, 0.0F);
        scene.renderer.set_cover(far_block, std::vector{sprite_at(scene.middle, 1000.0F, 1000.0F)});
        scene.look_at_it(2.2F);
        check_corners(scene.draw(), swayed_corners(0.0F, -192.0F), paint);
    }
    SUBCASE("the time that goes by is the wind's") {
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_it();
        // A moment at which the wind has the top well to one side.
        float seconds = 0.5F;
        while (std::abs(half(seconds).first) < 100.0F && seconds < 60.0F) {
            seconds += 0.0625F;
        }
        REQUIRE(std::abs(half(seconds).first) >= 100.0F);
        scene.renderer.advance(seconds);
        check_corners(scene.draw(), swayed_corners(half(seconds).first, half(seconds).second), paint);
    }
}

TEST_CASE("the ground cover of a block out of sight, or all too far to be seen, is not drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 200, 100, 50), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 200, 100, 50), 1.0F);
    const auto two_of = [](std::uint16_t kind) {
        return std::vector{sprite_at(from_far(0.0F, eye_height, 1000.0F), 400.0F, 400.0F, kind),
                           sprite_at(from_far(300.0F, eye_height, 1300.0F), 400.0F, 400.0F, kind)};
    };
    scene.renderer.set_cover(far_block, two_of(1));
    const glm::dvec3 eye{far_east, double{eye_height}, far_north};
    scene.look_from(eye);
    scene.draw();
    CHECK(scene.renderer.sprites_in_sight() == 2);
    // Behind the eye.
    scene.look_from(eye, std::numbers::pi_v<float>);
    scene.draw();
    CHECK(scene.renderer.sprites_in_sight() == 0);

    // The nearest of the block is 800 from the eye, and a sprite is gone at 0.85 of the view's distance.
    scene.look_from(eye);
    scene.renderer.view_distance = 1000.0F;
    scene.draw();
    CHECK(scene.renderer.sprites_in_sight() == 2);
    scene.renderer.view_distance = 900.0F;
    scene.draw();
    CHECK(scene.renderer.sprites_in_sight() == 0);

    SUBCASE("it is drawn while the wind may bring the top of one of its sprites near enough") {
        // By one and a half times 256 for a kind that sways fully.
        scene.renderer.set_cover(far_block, two_of(2));
        scene.renderer.view_distance = 500.0F;
        scene.draw();
        CHECK(scene.renderer.sprites_in_sight() == 2);
        scene.renderer.view_distance = 480.0F;
        scene.draw();
        CHECK(scene.renderer.sprites_in_sight() == 0);
    }
}

namespace {

using render::SkyRenderer;

// The sky as a frame draws it, in a view a quarter of a turn high.
struct SkyScene {
    explicit SkyScene(const render::Device& graphics, VkExtent2D size = frame_size)
        : target(graphics, size), renderer(graphics, target.render_pass()), device_(graphics) {
        look({0.0F, 0.0F, 1.0F});
    }
    ~SkyScene() { CHECK(device_.complaints() == 0); }

    void look(const glm::vec3& ahead, const glm::vec3& up = {0.0F, 1.0F, 0.0F}, float reach = 1.0e5F) {
        const auto size = target.extent();
        const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
        view.eye_to_clip = ModelRenderer::perspective(glm::half_pi<float>(), aspect, 1.0F, reach) *
                           glm::lookAtLH(glm::vec3(0.0F), ahead, up);
    }
    // Straight up, with the north at the top of the picture: the east is on its left.
    void look_up() { look({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}); }

    formats::Picture draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, view); }, blue);
    }

    render::PictureTarget target;
    SkyRenderer renderer;
    SkyRenderer::View view;

private:
    const render::Device& device_;
};

// Where a point of the picture, in pixels from its upper left, is seen by a scene that looks north.
formats::Vec3 towards(float column, float row, VkExtent2D size = frame_size) {
    const auto width = static_cast<float>(size.width);
    const auto height = static_cast<float>(size.height);
    const auto way =
        glm::normalize(glm::vec3{(column / width * 2.0F - 1.0F) * width / height, 1.0F - row / height * 2.0F, 1.0F});
    return {way.x, way.y, way.z};
}

using Pixel = std::array<std::uint32_t, 2>;

Rgb pixel_at(const formats::Picture& drawn, const Pixel& pixel) {
    const std::size_t at = (std::size_t{pixel[1]} * drawn.width + pixel[0]) * 4;
    return {std::to_integer<int>(drawn.rgba[at]), std::to_integer<int>(drawn.rgba[at + 1]),
            std::to_integer<int>(drawn.rgba[at + 2])};
}

// The pixels that are not the background's, row by row, each as its column and its row.
std::vector<Pixel> painted(const formats::Picture& drawn) {
    std::vector<Pixel> pixels;
    for (std::uint32_t row = 0; row < drawn.height; ++row) {
        for (std::uint32_t column = 0; column < drawn.width; ++column) {
            if (pixel_at(drawn, {column, row}) != background) {
                pixels.push_back({column, row});
            }
        }
    }
    return pixels;
}

constexpr std::array<std::uint8_t, 3> night_fog{11, 15, 24};

SkyRenderer::Stars stars_at(double seconds, float strength = 0.8F) {
    return {strength, night_fog, seconds};
}

Rgb star_colour(std::uint8_t brightness, std::uint32_t star, std::uint32_t clock, float strength = 0.8F,
                const std::array<std::uint8_t, 3>& fog = night_fog) {
    const auto colour = sky::star_colour(brightness, sky::star_twinkle(sky::star_chance(star, clock)), fog, strength);
    return {colour[0], colour[1], colour[2]};
}

formats::Picture square_of(std::uint32_t side, const Rgb& colour, std::uint8_t alpha = 255) {
    formats::Picture made{side, side, true, {}};
    made.rgba.reserve(std::size_t{side} * side * 4);
    for (std::uint32_t i = 0; i < side * side; ++i) {
        for (const int part : {colour[0], colour[1], colour[2], int{alpha}}) {
            made.rgba.push_back(static_cast<std::byte>(part));
        }
    }
    return made;
}

// At 12 units to a pixel and 16,384 units away, a moon of this many pixels reaches three eighths
// of the way from the middle of the picture to its edges when it is looked at.
constexpr std::uint32_t moon_side = 1024;
constexpr float moon_reach = 0.375F;
// Its picture is seen the other way round from left to right.
constexpr Quarters moon_quarters{green, red, black, white};

// A cloud that lies level, `side` wide and deep, with its middle that high over the eye.
sky::CloudQuad cloud_over(float side, float height, std::size_t picture = 0, std::uint8_t opacity = 255) {
    const float half = side / 2.0F;
    return {{{{-half, height, -half}, {half, height, -half}, {half, height, half}, {-half, height, half}}},
            picture,
            opacity};
}

// A cloud's picture from below, the north at the top: its first row is in the south, and its
// first column in the east, which is on the left.
constexpr Quarters cloud_quarters{white, black, red, green};

Rgb mixed(const Rgb& over, float share, const Rgb& under = background) {
    Rgb colour{};
    for (std::size_t part = 0; part < 3; ++part) {
        colour[part] = static_cast<int>(
            std::lround(static_cast<float>(over[part]) * share + static_cast<float>(under[part]) * (1.0F - share)));
    }
    return colour;
}

} // namespace

TEST_CASE("a star is one pixel of the picture, in the colour its brightness and the fog give it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.5F, 20.5F), 200}});
    scene.view.stars = stars_at(0.0);

    const auto drawn = scene.draw();
    REQUIRE(painted(drawn) == std::vector<Pixel>{{40, 20}});
    CHECK(pixel_at(drawn, {40, 20}) == star_colour(200, 0, 0));

    SUBCASE("by how strongly the stars show, and against the fog of the frame") {
        scene.view.stars = SkyRenderer::Stars{0.5F, {48, 108, 120}, 0.0};
        CHECK(pixel_at(scene.draw(), {40, 20}) == star_colour(200, 0, 0, 0.5F, {48, 108, 120}));
        CHECK(star_colour(200, 0, 0, 0.5F, {48, 108, 120}) != star_colour(200, 0, 0));
    }
    SUBCASE("not when the stars do not show at all, nor when the frame has none") {
        scene.view.stars = stars_at(0.0, 0.0F);
        CHECK(painted(scene.draw()).empty());
        scene.view.stars.reset();
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("the stars it is given take the place of those it had") {
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(10.5F, 50.5F), 90}});
        CHECK(painted(scene.draw()) == std::vector<Pixel>{{10, 50}});
        scene.renderer.set_stars({});
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("wherever the camera looks, a star stays where it is in the sky") {
        const formats::Vec3 east{1.0F, 0.0F, 0.0F};
        scene.renderer.set_stars(std::vector<sky::Star>{{east, 200}});
        CHECK(painted(scene.draw()).empty());
        // A little to the left of the star and under it, so that it is right of the middle and over it.
        scene.look({1.0F, -0.1F, 0.1F});
        const auto pixels = painted(scene.draw());
        REQUIRE(pixels.size() == 1);
        CHECK(pixels[0][0] > 32);
        CHECK(pixels[0][0] < 40);
        CHECK(pixels[0][1] < 32);
        CHECK(pixels[0][1] > 24);
    }
}

TEST_CASE("the stars behind the eye and those past the picture's edges are not drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto behind = [](const formats::Vec3& way) { return formats::Vec3{-way.x, -way.y, -way.z}; };
    scene.renderer.set_stars(std::vector<sky::Star>{
        {towards(3.5F, 60.5F), 255},
        {behind(towards(12.5F, 12.5F)), 255},
        {towards(70.5F, 30.5F), 255},
        {towards(30.5F, -5.5F), 255},
        {{1.0F, 0.0F, 0.0F}, 255},
        {towards(63.5F, 0.5F), 255},
    });
    scene.view.stars = stars_at(0.0);
    CHECK(painted(scene.draw()) == std::vector<Pixel>{{63, 0}, {3, 60}});
}

TEST_CASE("a star twinkles with the clock, each one at moments of its own") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    std::vector<sky::Star> stars;
    for (std::uint32_t star = 0; star < 8; ++star) {
        stars.push_back({towards(8.0F * static_cast<float>(star) + 2.5F, 30.5F), 120});
    }
    scene.renderer.set_stars(stars);

    // 20 twinkles a second, and 256 parts of the clock to each.
    const auto check_at = [&](double seconds, std::uint32_t clock) {
        CAPTURE(seconds);
        scene.view.stars = stars_at(seconds);
        const auto drawn = scene.draw();
        REQUIRE(painted(drawn).size() == stars.size());
        for (std::uint32_t star = 0; star < stars.size(); ++star) {
            CAPTURE(star);
            CHECK(pixel_at(drawn, {8 * star + 2, 30}) == star_colour(120, star, clock));
        }
    };
    check_at(0.0, 0);
    check_at(0.03, 153);
    check_at(0.11, 563);
    check_at(7.3, 37376);
    check_at(100000.25, 512001280);
    // Stars of one brightness are not of one colour, and a star is not of one colour for long.
    CHECK(star_colour(120, 4, 0) != star_colour(120, 5, 0));
    CHECK(star_colour(120, 5, 0) != star_colour(120, 5, 563));

    SUBCASE("for as long as the clock goes, which starts anew after its last part") {
        // 2 to the power of 32 parts are 838,860.8 seconds.
        check_at(838860.8 + 0.11, 563);
    }
    SUBCASE("and never to more than all of the brightness or to less than none") {
        const std::vector<sky::Star> ends{{towards(2.5F, 30.5F), 250}, {towards(10.5F, 30.5F), 3}};
        scene.renderer.set_stars(ends);
        // A quarter of a second, 1,280 parts, at which the first would go past and the second below.
        std::uint32_t quarter = 0;
        const auto twinkle_of = [&](std::uint32_t star) {
            return sky::star_twinkle(sky::star_chance(star, quarter * 1280));
        };
        while (twinkle_of(0) < 8 || twinkle_of(1) > -10) {
            ++quarter;
        }
        scene.view.stars = stars_at(quarter * 0.25, 0.5F);
        const auto drawn = scene.draw();
        CHECK(pixel_at(drawn, {2, 30}) == star_colour(250, 0, quarter * 1280, 0.5F));
        CHECK(pixel_at(drawn, {10, 30}) == star_colour(3, 1, quarter * 1280, 0.5F));
    }
}

TEST_CASE("a star is a pixel in a picture of the heights the game was played at, and more in a higher one") {
    CHECK(SkyRenderer::star_size(0) == 1);
    CHECK(SkyRenderer::star_size(600) == 1);
    CHECK(SkyRenderer::star_size(1080) == 1);
    CHECK(SkyRenderer::star_size(1200) == 1);
    CHECK(SkyRenderer::star_size(1439) == 1);
    CHECK(SkyRenderer::star_size(1440) == 2);
    CHECK(SkyRenderer::star_size(2160) == 3);
    CHECK(SkyRenderer::star_size(4320) == 6);

    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SUBCASE("two pixels wide and high from 1,440 lines, about where it stands") {
        const VkExtent2D tall{64, 1440};
        SkyScene scene(*graphics, tall);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.7F, 700.7F, tall), 200}});
        scene.view.stars = stars_at(0.0);
        const auto drawn = scene.draw();
        CHECK(painted(drawn) == std::vector<Pixel>{{40, 700}, {41, 700}, {40, 701}, {41, 701}});
        CHECK(pixel_at(drawn, {41, 701}) == star_colour(200, 0, 0));
    }
    SUBCASE("three from 2,160 lines, with the pixel it stands in at the middle") {
        const VkExtent2D taller{64, 2160};
        SkyScene scene(*graphics, taller);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.7F, 700.7F, taller), 200}});
        scene.view.stars = stars_at(0.0);
        const auto pixels = painted(scene.draw());
        REQUIRE(pixels.size() == 9);
        CHECK(pixels.front() == Pixel{39, 699});
        CHECK(pixels.back() == Pixel{41, 701});
    }
}

TEST_CASE("the moon is its picture on the camera's plane, the other way round from left to right") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Pictures pictures;
    pictures.moon = quarters_of(moon_side);
    scene.renderer.set_pictures(pictures);
    scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
    check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_reach, moon_quarters);

    SUBCASE("with the red sky's clouds as with the usual ones") {
        scene.view.red_sky_clouds = true;
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_reach, moon_quarters);
    }
    SUBCASE("upright for the camera wherever in the sky it stands") {
        const glm::vec3 rising = glm::normalize(glm::vec3{1.0F, 0.6F, 0.0F});
        scene.view.moon = rising;
        scene.look(rising);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_reach, moon_quarters);
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        scene.look_up();
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_reach, moon_quarters);
    }
    SUBCASE("away from the middle it is not turned to the eye: it is as wide and as high on the plane") {
        // Half as far to the right as ahead.
        const glm::vec3 aside = glm::normalize(glm::vec3{0.5F, 0.0F, 1.0F});
        scene.view.moon = aside;
        const auto drawn = scene.draw();
        const float ahead = sky::moon_distance * aside.z;
        const float half = static_cast<float>(moon_side) * sky::moon_units_a_pixel / 2.0F / ahead;
        check_colour(drawn, 0.5F + half - 0.04F, 0.1F, red);
        check_colour(drawn, 0.5F + half + 0.04F, 0.1F, background);
        check_colour(drawn, 0.5F - half + 0.04F, 0.1F, green);
        check_colour(drawn, 0.5F - half - 0.04F, 0.1F, background);
        check_colour(drawn, 0.6F, half - 0.04F, red);
        check_colour(drawn, 0.6F, half + 0.04F, background);
        check_colour(drawn, 0.6F, -half + 0.04F, white);
        check_colour(drawn, 0.6F, -half - 0.04F, background);
    }
    SUBCASE("as large as its picture is, at twelve units to a pixel") {
        pictures.moon = quarters_of(moon_side / 2);
        scene.renderer.set_pictures(pictures);
        check_quarters(scene.draw(), {0.0F, 0.0F}, moon_reach, moon_quarters);
    }
    SUBCASE("mixed with the sky behind it by the alpha of its picture") {
        pictures.moon = quarters_of(moon_side, 128);
        scene.renderer.set_pictures(pictures);
        const auto drawn = scene.draw();
        const float share = 128.0F / 255.0F;
        check_colour(drawn, -0.2F, 0.2F, mixed(green, share));
        check_colour(drawn, 0.2F, 0.2F, mixed(red, share));
        check_colour(drawn, 0.2F, -0.2F, mixed(white, share));
        pictures.moon = quarters_of(moon_side, 0);
        scene.renderer.set_pictures(pictures);
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("it is never too far to be drawn") {
        scene.look({0.0F, 0.0F, 1.0F}, {0.0F, 1.0F, 0.0F}, 100.0F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_reach, moon_quarters);
    }
    SUBCASE("not when the frame has none, nor without a picture of it") {
        scene.view.moon.reset();
        CHECK(painted(scene.draw()).empty());
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        scene.renderer.set_pictures({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a cloud is its picture laid on its four corners, seen from below") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Pictures pictures;
    pictures.clouds = {quarters_of(4), square_of(1, {200, 100, 50})};
    pictures.red_sky_clouds = {square_of(1, {90, 20, 10}), quarters_of(4)};
    scene.renderer.set_pictures(pictures);
    scene.look_up();
    // 1,000 wide and 1,000 over the eye: it reaches halfway to each edge of the picture.
    std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F)};
    scene.view.clouds = clouds;
    check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);

    SUBCASE("each corner where it is: an edge that is twice as high shows half as far from the middle") {
        clouds[0].corners[2].y = 2000.0F;
        clouds[0].corners[3].y = 2000.0F;
        const auto drawn = scene.draw();
        // The middles of the picture's quarters are 1,750 and 1,250 over the eye.
        check_colour(drawn, 250.0F / 1750.0F, 250.0F / 1750.0F, black);
        check_colour(drawn, -250.0F / 1750.0F, 250.0F / 1750.0F, white);
        check_colour(drawn, 0.2F, -0.2F, green);
        check_colour(drawn, -0.2F, -0.2F, red);
        // Where the cloud is 1,800 over the eye, its side is 500 of 1,800 from the middle.
        check_colour(drawn, 300.0F / 1800.0F, 300.0F / 1800.0F, black);
        check_colour(drawn, 0.3F, 300.0F / 1800.0F, background);
        check_colour(drawn, 0.0F, 0.3F, background);
        check_colour(drawn, 350.0F / 1150.0F, -350.0F / 1150.0F, green);
        check_colour(drawn, 0.4F, 0.1F, background);
    }
    SUBCASE("in the small picture when it is of the small kind") {
        clouds[0].picture = 1;
        const auto drawn = scene.draw();
        check_colour(drawn, 0.25F, 0.25F, {200, 100, 50});
        check_colour(drawn, -0.25F, -0.25F, {200, 100, 50});
        check_colour(drawn, 0.6F, 0.0F, background);
    }
    SUBCASE("in the red sky's pictures under the red sky") {
        scene.view.red_sky_clouds = true;
        check_colour(scene.draw(), 0.25F, 0.25F, {90, 20, 10});
        clouds[0].picture = 1;
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
    }
    SUBCASE("its picture goes round at its edges, where the last row is mixed with the first") {
        // A pixel of the frame is an eighth of one of the picture's: the first is the half of it
        // past the edge.
        const float of_the_edge = 0.5F + 0.5F / 8.0F;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.25F, 0.49F, mixed(white, of_the_edge, red));
        check_colour(drawn, 0.25F, 0.49F, mixed(black, of_the_edge, green));
    }
    SUBCASE("never too far, nor too near, to be drawn") {
        scene.look({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, 100.0F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
        clouds[0] = cloud_over(0.5F, 0.5F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
    }
    SUBCASE("the pictures it is given take the place of those it had") {
        pictures.clouds[0] = square_of(2, {10, 200, 30});
        scene.renderer.set_pictures(pictures);
        check_colour(scene.draw(), 0.25F, 0.25F, {10, 200, 30});
        scene.renderer.set_pictures({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a cloud is drawn in the light of the day, as faintly as its opacity says") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Pictures pictures;
    pictures.clouds = {square_of(1, white), square_of(1, {255, 128, 0}, 128)};
    scene.renderer.set_pictures(pictures);
    scene.look_up();
    std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F)};
    scene.view.clouds = clouds;

    SUBCASE("its picture times the light, which is cut to whole numbers of 255") {
        scene.view.cloud_light = {200.9F, 100.2F, 50.7F};
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 100, 50});
        CHECK(pixel_at(scene.draw(), {32, 32}) == Rgb{200, 100, 50});
    }
    SUBCASE("mixed with the sky behind it by its opacity of 255") {
        scene.view.cloud_light = {200.0F, 100.0F, 50.0F};
        clouds[0].opacity = sky::Clouds::full_opacity;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 48.0F / 255.0F));
        clouds[0].opacity = 7;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 7.0F / 255.0F));
    }
    SUBCASE("and by the alpha of its picture with it") {
        clouds[0].picture = 1;
        clouds[0].opacity = 128;
        const float share = 128.0F / 255.0F * 128.0F / 255.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({255, 128, 0}, share));
    }
    SUBCASE("the moon is not in that light") {
        pictures.moon = square_of(moon_side, {250, 240, 230});
        scene.renderer.set_pictures(pictures);
        scene.view.cloud_light = {10.0F, 10.0F, 10.0F};
        scene.view.clouds = {};
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {250, 240, 230});
    }
}

TEST_CASE("the sky is drawn in its order: the stars, the moon over them, and the clouds as they are given") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Pictures pictures;
    pictures.moon = square_of(moon_side, {250, 240, 230});
    pictures.clouds = {square_of(1, red), square_of(1, green)};
    scene.renderer.set_pictures(pictures);

    SUBCASE("a star behind the moon is hidden by it") {
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(30.5F, 30.5F), 255}, {towards(4.5F, 4.5F), 255}});
        scene.view.stars = stars_at(0.0);
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        const auto drawn = scene.draw();
        CHECK(pixel_at(drawn, {30, 30}) == Rgb{250, 240, 230});
        CHECK(pixel_at(drawn, {4, 4}) == star_colour(255, 1, 0));
    }
    SUBCASE("a cloud is over the moon") {
        scene.look_up();
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        const std::vector<sky::CloudQuad> clouds{cloud_over(400.0F, 1000.0F)};
        scene.view.clouds = clouds;
        const auto drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.3F, 0.0F, {250, 240, 230});
    }
    SUBCASE("a later cloud is over an earlier one, whichever is the higher") {
        scene.look_up();
        std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F, 0), cloud_over(1000.0F, 2000.0F, 1)};
        scene.view.clouds = clouds;
        check_colour(scene.draw(), 0.0F, 0.0F, green);
        check_colour(scene.draw(), 0.4F, 0.4F, red);
        std::swap(clouds[0], clouds[1]);
        check_colour(scene.draw(), 0.0F, 0.0F, red);
    }
    SUBCASE("as many clouds as a frame has") {
        scene.look_up();
        std::vector<sky::CloudQuad> clouds;
        for (int i = 0; i < 100; ++i) {
            clouds.push_back(cloud_over(100.0F, 1000.0F, i == 99 ? 1 : 0));
        }
        scene.view.clouds = clouds;
        check_colour(scene.draw(), 0.0F, 0.0F, green);
    }
}

TEST_CASE("the sky has no depth: what is drawn after it is in front of it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_it();
    SkyRenderer sky_renderer(*graphics, scene.target.render_pass());
    SkyRenderer::Pictures pictures;
    pictures.moon = square_of(moon_side, {250, 240, 230});
    pictures.clouds = {square_of(1, {90, 90, 90}), square_of(1, {90, 90, 90})};
    sky_renderer.set_pictures(pictures);

    SkyRenderer::View view;
    view.eye_to_clip = scene.eye_to_clip;
    view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
    // A cloud that stands across the view, nearer than the sprite.
    const std::vector<sky::CloudQuad> clouds{
        {{{{-300.0F, 300.0F, 500.0F}, {300.0F, 300.0F, 500.0F}, {300.0F, -300.0F, 500.0F}, {-300.0F, -300.0F, 500.0F}}},
         0,
         255}};
    view.clouds = clouds;

    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            sky_renderer.draw(commands, extent, view);
            scene.renderer.draw(commands, extent, scene.eye_to_clip, scene.eye);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, 0.25F, 0.25F, green);
    check_colour(drawn, -0.25F, -0.25F, white);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.55F, 0.55F, {90, 90, 90});
    check_colour(drawn, 0.7F, 0.0F, background);

    SUBCASE("nor does it ask for any: drawn last, it is over what stands right before the eye") {
        scene.look_at_it(0.0F, 0.0F, 1.5);
        view.eye_to_clip = scene.eye_to_clip;
        const auto alone = scene.draw();
        const auto over = scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, scene.eye_to_clip, scene.eye);
                sky_renderer.draw(commands, extent, view);
            },
            blue);
        // The sprite fills the view, and the cloud lies over the middle of it.
        for (const float side : {-0.8F, 0.8F}) {
            CHECK(colour_at(alone, side, side) != background);
            CHECK(colour_at(over, side, side) == colour_at(alone, side, side));
        }
        check_colour(over, 0.25F, 0.25F, {90, 90, 90});
        check_colour(over, -0.25F, -0.25F, {90, 90, 90});
    }
}
