#include "engine/level/fog.h"
#include "engine/level/moving_light.h"
#include "engine/level/water.h"
#include "engine/model/world_transform.h"
#include "engine/render/billboard_renderer.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/level_renderer.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/culling.h"
#include "engine/render/sky_renderer.h"
#include "engine/render/targets.h"
#include "engine/render/terrain_renderer.h"
#include "engine/render/texture_upload.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"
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
#include <iostream>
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

// Mesa's drivers keep a little memory that they allocate once, or on threads of their own. They are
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

std::unique_ptr<render::Device> shared_device;

// The validation layer crashes when a device outlives main.
struct DeviceOwner : doctest::IReporter {
    explicit DeviceOwner(const doctest::ContextOptions&) {}
    void test_run_end(const doctest::TestRunStats&) override { shared_device.reset(); }
    void report_query(const doctest::QueryData&) override {}
    void test_run_start() override {}
    void test_case_start(const doctest::TestCaseData&) override {}
    void test_case_reenter(const doctest::TestCaseData&) override {}
    void test_case_end(const doctest::CurrentTestCaseStats&) override {}
    void test_case_exception(const doctest::TestCaseException&) override {}
    void subcase_start(const doctest::SubcaseSignature&) override {}
    void subcase_end() override {}
    void log_assert(const doctest::AssertData&) override {}
    void log_message(const doctest::MessageData&) override {}
    void test_case_skipped(const doctest::TestCaseData&) override {}
};
REGISTER_LISTENER("device owner", 1, DeviceOwner);

// The GPU named by ODL_RENDER_TEST_DEVICE, or the one the renderer would choose. Null on a
// machine without Vulkan, where these tests have nothing to check.
const render::Device* device() {
    static bool tried = false;
    if (!std::exchange(tried, true)) {
        render::DeviceOptions options;
        options.validate = true;
        if (const char* name = std::getenv("ODL_RENDER_TEST_DEVICE"); name != nullptr) {
            options.device_name = name;
        }
        try {
            shared_device = std::make_unique<render::Device>(options);
            if (!shared_device->validating()) {
                MESSAGE("no validation layer, so the calls to Vulkan go unchecked");
            }
        } catch (const render::RenderError& error) {
            MESSAGE("no GPU, so nothing is drawn: " << error.what());
            std::cout << "odl: skipped, no graphics device\n";
        }
    }
    return shared_device.get();
}

formats::Image image(std::uint32_t width, std::uint32_t height, std::initializer_list<std::uint8_t> rgba) {
    formats::Image made{width, height, true, {}};
    for (const auto value : rgba) {
        made.rgba.push_back(std::byte{value});
    }
    return made;
}

model::Texture texture(std::string name, std::uint8_t flags, formats::Image pixels, Source source = Source::File) {
    return {std::move(name), source, TextureTraits{flags, 0, 0}, std::move(pixels)};
}

TEST_CASE("a sphere is culled when it lies wholly outside one frustum plane") {
    SUBCASE("with a perspective projection") {
        // From the origin along +z: a 90-degree field of view, aspect 1, near plane 10, far plane 1000.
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

        // The side planes are inclined at 45 degrees: a sphere touches one from 14.1 away.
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
    SUBCASE("with an orthographic projection") {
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
    SUBCASE("a zero matrix has no frustum planes to lie outside") {
        CHECK_FALSE(render::Frustum(glm::mat4(0.0F)).excludes({1000.0F, 0.0F, 0.0F}, 1.0F));
    }
}

TEST_CASE("depths are binned into slices from near to far, thinner the nearer") {
    using render::DepthSlices;
    SUBCASE("each slice is deeper than the one before it by a constant ratio") {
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
    SUBCASE("a depth outside the range it was built from is clamped to the first or the last slice") {
        const std::vector<float> depths{10.0F, 2560.0F};
        const DepthSlices slices(depths);
        CHECK(slices.of(1.0F) == 0);
        CHECK(slices.of(0.0F) == 0);
        CHECK(slices.of(-50.0F) == 0);
        CHECK(slices.of(1.0e30F) == 31);
        CHECK(slices.of(std::numeric_limits<float>::infinity()) == 31);
        CHECK(slices.of(std::numeric_limits<float>::quiet_NaN()) == 0);
    }
    SUBCASE("depths behind the camera or very near it share the first slice") {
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
    SUBCASE("depths that are all equal, all behind the camera or empty make one slice") {
        const std::vector<float> alike{7.0F, 7.0F, 7.0F};
        const std::vector<float> behind{-7.0F, -1.0F, 0.0F};
        for (const DepthSlices& slices : {DepthSlices(alike), DepthSlices(behind), DepthSlices({})}) {
            for (const float depth : {-10.0F, 0.0F, 1.0F, 7.0F, 100.0F}) {
                CHECK(slices.of(depth) == 0);
            }
        }
    }
}

// A camera-facing quad at depth z, as one batch. Its texture coordinates run from `from` at the
// top left to `to` at the bottom right.
void add_quad(model::Mesh& mesh, float left, float bottom, float right, float top, float z,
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

// Looks along +z from in front of the origin, x to the right and y up: an orthographic
// projection with one unit from the centre of the frame to each edge.
render::View flat_view() {
    render::View view;
    view.camera_position = {0.0F, 0.0F, -5.0F};
    view.camera = glm::lookAtLH(view.camera_position, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    view.projection = glm::orthoLH_ZO(-1.0F, 1.0F, -1.0F, 1.0F, 0.1F, 20.0F);
    view.projection[1][1] = -view.projection[1][1];
    view.light_colour = glm::vec3(0.0F);
    view.ambient = glm::vec3(1.0F);
    return view;
}

Rgb colour_at(const formats::Image& drawn, float x, float y) {
    REQUIRE(std::max(std::abs(x), std::abs(y)) < 1.0F);
    const auto column = static_cast<std::size_t>((x + 1.0F) / 2.0F * static_cast<float>(drawn.width));
    const auto row = static_cast<std::size_t>((1.0F - y) / 2.0F * static_cast<float>(drawn.height));
    const std::size_t at = (row * drawn.width + column) * 4;
    return {std::to_integer<int>(drawn.rgba[at]), std::to_integer<int>(drawn.rgba[at + 1]),
            std::to_integer<int>(drawn.rgba[at + 2])};
}

void check_colour(const formats::Image& drawn, float x, float y, const Rgb& expected) {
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
    ~Scene() { CHECK(device_.validation_messages() == 0); }

    formats::Image draw(const render::View& view) {
        return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, view); },
                             blue);
    }
    formats::Image draw(model::Drawable drawable, const render::View& view = flat_view()) {
        renderer.load(std::move(drawable));
        return draw(view);
    }

    render::OffscreenTarget target;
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

using LevelTexture = std::vector<formats::Image>;

formats::Image plain(std::uint32_t side, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    formats::Image made{side, side, false, {}};
    for (std::uint32_t i = 0; i < side * side; ++i) {
        made.rgba.insert(made.rgba.end(), {std::byte{r}, std::byte{g}, std::byte{b}, std::byte{255}});
    }
    return made;
}

// A camera-facing wall quad at depth z, as one batch, wound clockwise unless `turned_away`. Its
// texture coordinates run from 0 at the top left to `repeats` at the bottom right. It is fully
// lit: a level without a lightmap gets a white one.
void add_wall(level::LevelMesh& mesh, float left, float bottom, float right, float top, float z, std::uint32_t texture,
              float repeats = 1.0F, bool turned_away = false) {
    if (mesh.lightmap.rgba.empty()) {
        mesh.lightmap = plain(2, 255, 255, 255);
    }
    const std::array<float, 2> lightmap_coordinates{1.0F, 1.0F};
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({{left, bottom, z}, {0, repeats}, lightmap_coordinates});
    mesh.vertices.push_back({{left, top, z}, {0, 0}, lightmap_coordinates});
    mesh.vertices.push_back({{right, top, z}, {repeats, 0}, lightmap_coordinates});
    mesh.vertices.push_back({{right, bottom, z}, {repeats, repeats}, lightmap_coordinates});
    const auto first_index = static_cast<std::uint32_t>(mesh.indices.size());
    for (const std::uint32_t corner : turned_away ? std::array{0U, 2U, 1U, 0U, 3U, 2U} : std::array{0U, 1U, 2U, 0U, 2U, 3U}) {
        mesh.indices.push_back(first + corner);
    }
    mesh.batches.push_back({0, texture, first_index, 6});
}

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

const level::WaveBumpMap flat_bump_map{1, 1, {0, 0}};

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

// Two texels of each, so that a sample well inside a half has one colour whatever the filtering.
const formats::Image red_and_green =
    image(4, 1, {255, 0, 0, 255, 255, 0, 0, 255, 0, 255, 0, 255, 0, 255, 0, 255});

} // namespace

TEST_CASE("the game's axes: models are rotated 90 degrees about X, and a higher y is drawn higher in the frame") {
    const auto upright = ModelRenderer::axis_conversion();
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

TEST_CASE("a frame without a model is the clear colour") {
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

TEST_CASE("a frame rendered without readback is recorded once, at the target's extent, and timed") {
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
    CHECK(times.cpu > 0.0);
    CHECK(times.gpu.has_value() == graphics->nanoseconds_between(0, 0).has_value());
    CHECK(times.gpu.value_or(0.0) >= 0.0);
    CHECK(times.gpu.value_or(0.0) < 10'000.0);
    check_colour(scene.draw(flat_view()), 0.0F, 0.0F, background);
}

TEST_CASE("a device-local buffer holds the bytes uploaded to it and is not host-mapped") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const std::array<std::uint32_t, 3> numbers{0x01234567, 0x89ABCDEF, 0x0F1E2D3C};
    const auto kept = render::device_local_buffer(*graphics, std::as_bytes(std::span(numbers)),
                                                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    CHECK(kept.data() == nullptr);
    REQUIRE(kept.size() == sizeof(numbers));

    const render::Buffer read(*graphics, kept.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              render::Buffer::Memory::mapped_readback);
    REQUIRE(read.data() != nullptr);
    graphics->run([&](VkCommandBuffer commands) {
        const VkBufferCopy all{0, 0, kept.size()};
        vkCmdCopyBuffer(commands, kept.handle(), read.handle(), 1, &all);
    });
    CHECK(std::memcmp(read.data(), numbers.data(), sizeof(numbers)) == 0);

    const auto empty = render::device_local_buffer(*graphics, {}, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    CHECK(empty.handle() != VK_NULL_HANDLE);
    CHECK(graphics->validation_messages() == 0);
}

TEST_CASE("recorded commands are submitted ahead of what is run next, and keep the buffers they read alive") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    graphics->wait_idle();
    const auto before = graphics->memory_use();
    const std::array<std::uint32_t, 3> numbers{0x01234567, 0x89ABCDEF, 0x0F1E2D3C};
    const VkBufferCopy all{0, 0, sizeof(numbers)};
    {
        const auto kept = render::device_local_buffer(*graphics, std::as_bytes(std::span(numbers)),
                                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        CHECK(graphics->memory_use().allocation_count == before.allocation_count + 2);

        CHECK_THROWS_AS(graphics->record([](VkCommandBuffer) { throw std::runtime_error("nothing to record"); }),
                        std::runtime_error);

        const render::Buffer read(*graphics, sizeof(numbers), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                  render::Buffer::Memory::mapped_readback);
        graphics->run(
            [&](VkCommandBuffer commands) { vkCmdCopyBuffer(commands, kept.handle(), read.handle(), 1, &all); });
        CHECK(std::memcmp(read.data(), numbers.data(), sizeof(numbers)) == 0);
        CHECK(graphics->memory_use().allocation_count == before.allocation_count + 2);

        SUBCASE("commands recorded from inside a run are submitted ahead of it too") {
            const std::array<std::uint32_t, 3> others{0x11111111, 0x22222222, 0x33333333};
            std::optional<render::Buffer> late;
            graphics->run([&](VkCommandBuffer commands) {
                late = render::device_local_buffer(*graphics, std::as_bytes(std::span(others)),
                                                   VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
                vkCmdCopyBuffer(commands, late->handle(), read.handle(), 1, &all);
            });
            CHECK(std::memcmp(read.data(), others.data(), sizeof(others)) == 0);
        }
    }
    CHECK(graphics->memory_use().allocation_count == before.allocation_count);
    CHECK(graphics->validation_messages() == 0);
}

TEST_CASE("a frame is submitted after the recorded commands, and the buffers it reads live until it completes") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    graphics->wait_idle();
    const auto before = graphics->memory_use();
    const std::array<std::uint32_t, 3> numbers{0x01234567, 0x89ABCDEF, 0x0F1E2D3C};
    const VkBufferCopy all{0, 0, sizeof(numbers)};
    const render::Buffer read(*graphics, sizeof(numbers), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              render::Buffer::Memory::mapped_readback);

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
        // Uploaded by recorded commands, read by the frame, and destroyed before either has completed.
        const auto kept = render::device_local_buffer(*graphics, std::as_bytes(std::span(numbers)),
                                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        REQUIRE(vkBeginCommandBuffer(frame, &begin) == VK_SUCCESS);
        vkCmdCopyBuffer(frame, kept.handle(), read.handle(), 1, &all);
        REQUIRE(vkEndCommandBuffer(frame) == VK_SUCCESS);
        graphics->submit_frame(submit);
    }
    // The buffer, its staging buffer, and the readback buffer.
    CHECK(graphics->memory_use().allocation_count == before.allocation_count + 3);
    graphics->await_frame();
    CHECK(graphics->memory_use().allocation_count == before.allocation_count + 1);
    CHECK(std::memcmp(read.data(), numbers.data(), sizeof(numbers)) == 0);

    SUBCASE("and so does a buffer destroyed while the next frame is in flight") {
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        REQUIRE(vkBeginCommandBuffer(frame, &begin) == VK_SUCCESS);
        REQUIRE(vkEndCommandBuffer(frame) == VK_SUCCESS);
        {
            const render::Buffer unused(*graphics, 64, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            graphics->submit_frame(submit);
        }
        CHECK(graphics->memory_use().allocation_count == before.allocation_count + 2);
        graphics->await_frame();
        CHECK(graphics->memory_use().allocation_count == before.allocation_count + 1);
    }
    graphics->wait_idle();
    vkFreeCommandBuffers(graphics->handle(), graphics->command_pool(), 1, &frame);
    CHECK(graphics->validation_messages() == 0);
}

TEST_CASE("buffers and images are suballocated from a few blocks of device memory, and free their allocations") {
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
                                 render::Buffer::Memory::device_local);
            images.emplace_back(*graphics, VkExtent2D{16, 16}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT);
        }
        const auto held = graphics->memory_use();
        CHECK(held.allocation_count == before.allocation_count + 3 * of_each);
        // At most one more for each of the three memory types requested.
        CHECK(held.blocks <= before.blocks + 3);
        CHECK(held.allocation_bytes >= before.allocation_bytes + 2 * of_each * bytes);
        CHECK(held.block_bytes >= held.allocation_bytes);
    }
    const auto after = graphics->memory_use();
    CHECK(after.allocation_count == before.allocation_count);
    CHECK(after.allocation_bytes == before.allocation_bytes);
    CHECK(graphics->validation_messages() == 0);
}

TEST_CASE("an image larger than the device supports is refused") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(graphics->physical(), &properties);
    std::vector<formats::Image> layers(properties.limits.maxImageArrayLayers + 1, image(1, 1, {255, 0, 0, 255}));
    CHECK_THROWS_AS(render::upload_texture_array(*graphics, layers), render::RenderError);
    layers.pop_back();
    CHECK(render::upload_texture_array(*graphics, layers).layers() == layers.size());

    const auto too_wide = properties.limits.maxImageDimension2D + 1;
    CHECK_THROWS_AS(render::Image(*graphics, {too_wide, 1}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT,
                                  VK_IMAGE_ASPECT_COLOR_BIT),
                    render::RenderError);
    CHECK_THROWS_AS(render::Image(*graphics, {1, too_wide}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT,
                                  VK_IMAGE_ASPECT_COLOR_BIT),
                    render::RenderError);
    CHECK(graphics->validation_messages() == 0);
}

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
            // Beside a small one, where the larger model would reach.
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

// `check_colour` reads the pixel whose centre is this far right of and below the point asked for.
constexpr float to_pixel_centre = 1.0F / 64.0F;
constexpr glm::vec3 straight_at_the_wall{0.0F, 0.0F, -1.0F};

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
    const std::vector<render::Light> red{{straight_at_the_wall, 0.0F, {1.0F, 0.0F, 0.0F}}};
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
                             at(-0.5F, -0.5F, render::Lighting{red, {}, {}}), at(0.5F, -0.5F, render::Lighting{}),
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
        crowd.push_back(at(0.5F, -0.5F, render::Lighting{red, {}, {}}));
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
    const auto paint = texture("paint", 0, image(1, 1, {200, 100, 50, 255}));
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({paint}, mesh));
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
        auto skinned = one_mesh({paint}, mesh);
        with_bones(skinned, 2, true);
        auto rigid = one_mesh({paint}, mesh);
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
    const auto paint = texture("paint", 0, image(1, 1, {200, 100, 50, 255}));
    Scene scene(*graphics);
    scene.renderer.add(one_mesh({paint}, mesh));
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

    // The same instance drawn by the sun and what is beside it, and by all of it as its own lighting.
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
    // One near the instance and to its side, more intense than a surface shows, and a dim one from afar.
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
        auto skinned = one_mesh({paint}, mesh);
        with_bones(skinned, 2, true);
        auto rigid = one_mesh({paint}, mesh);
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

// The colours at the top left of a quad, its top right, its bottom left and its bottom right.
using Quarters = std::array<Rgb, 4>;
constexpr Quarters upright_quarters{red, green, white, black};
constexpr Quarters rolled_to_the_left{green, black, red, white};
constexpr Quarters rolled_to_the_right{white, red, black, green};

// Red and green above white and black, each two texels wide and high.
formats::Image four_quarters() {
    formats::Image quarters{4, 4, true, {}};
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

// A quad of that size centred on `centre` shows the colours at the centres of its quarters, and
// nothing past its edges.
void check_quarters(const formats::Image& drawn, glm::vec2 centre, float side, const Quarters& colours) {
    const float quarter = side / 4.0F;
    check_colour(drawn, centre.x - quarter, centre.y + quarter, colours[0]);
    check_colour(drawn, centre.x + quarter, centre.y + quarter, colours[1]);
    check_colour(drawn, centre.x - quarter, centre.y - quarter, colours[2]);
    check_colour(drawn, centre.x + quarter, centre.y - quarter, colours[3]);
    const float past = side / 2.0F + 0.05F;
    check_colour(drawn, centre.x - past, centre.y, background);
    check_colour(drawn, centre.x + past, centre.y, background);
    check_colour(drawn, centre.x, centre.y + past, background);
    check_colour(drawn, centre.x, centre.y - past, background);
}

constexpr model::Matrix moved_to(float x, float y, float z) {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
}

// A model with a bone at each of `bind_positions` and a leaf of that size and texture at each, all of
// them in phase with the wind.
model::Drawable leafy(std::initializer_list<glm::vec3> bind_positions, float size, formats::Image leaf) {
    model::Drawable drawable;
    drawable.models = {{"tree", {}}};
    for (const auto& bind_position : bind_positions) {
        formats::Gr2Transform there;
        there.position = {bind_position.x, bind_position.y, bind_position.z};
        drawable.models[0].bones.push_back({"LeafBase" + std::to_string(drawable.models[0].bones.size()), std::nullopt,
                                            there, moved_to(-bind_position.x, -bind_position.y, -bind_position.z)});
    }
    drawable.add_leaves({"leaf", std::move(leaf), size});
    for (auto& made : drawable.leaves) {
        made.phase_lead = 0.0F;
    }
    return drawable;
}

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
        // Of a sphere of radius 2, 3 in front with a range of 8: 0.6181 at the corners.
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
    // The leaf of the first, whose trunk is outside the frame, and the trunk of the third.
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

Rgb as_drawn(const level::Colour& colour) {
    const auto part = [](float share) { return static_cast<int>(std::lround(std::clamp(share, 0.0F, 1.0F) * 255.0F)); };
    return {part(colour[0]), part(colour[1]), part(colour[2])};
}

level::Colour mixed(const level::Colour& fog, const level::Colour& own, float left) {
    return {fog[0] + (own[0] - fog[0]) * left, fog[1] + (own[1] - fog[1]) * left, fog[2] + (own[2] - fog[2]) * left};
}

// The centre of the pixel that `check_colour` reads at x and y.
glm::vec2 pixel_centre(float x, float y) {
    return {x + to_pixel_centre, y - to_pixel_centre};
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
    // The longer step and half the shorter: 0.625 of 2.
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
const formats::IndexedImage no_noise{1, 1, {128}};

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
    ~TerrainScene() { CHECK(device_.validation_messages() == 0); }

    // Textures of four texels, each of one colour.
    void load(std::initializer_list<std::uint16_t> colours, std::span<const formats::Image> roads = {},
              const level::WaterTextures* water = nullptr) {
        renderer.load({static_cast<std::uint32_t>(colours.size()), 2, roads, water});
        std::uint32_t number = 0;
        for (const auto colour : colours) {
            renderer.set_texture(number++, std::vector<std::uint16_t>(4, colour));
        }
    }

    void set_block(const TerrainGrid& grid, const TerrainQuadtree& tree, const glm::dvec3& origin = glm::dvec3(0.0),
                   const formats::IndexedImage& noise = no_noise) {
        renderer.set_block(0, origin, terrain::build_ground(grid, tree, noise));
    }

    // An orthographic projection from far away, x to the right and z up the frame, which shows
    // `half` world units from its centre to each edge. From below, x is to the left.
    void look_straight_at(double x, double z, float half, bool from_below = false) {
        constexpr double away = 1.0e6;
        camera_position = {x, from_below ? -away : away, z};
        auto projection = glm::orthoLH_ZO(-half, half, -half, half, 1.0F, static_cast<float>(2.0 * away));
        projection[1][1] = -projection[1][1];
        view_projection = projection * glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, from_below ? 1.0F : -1.0F, 0.0F),
                                                     glm::vec3(0.0F, 0.0F, 1.0F));
    }

    // A 90-degree field of view: the frame's half-extent is the camera's height above what it looks down on.
    void look_down_from(double x, double height, double z) {
        camera_position = {x, height, z};
        view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view_projection, camera_position);
            },
            blue);
    }

    formats::Image draw_with_water(const level::WaterMotion& motion = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view_projection, camera_position);
                renderer.draw_water(commands, extent, view_projection, camera_position, motion);
            },
            blue);
    }

    render::OffscreenTarget target;
    render::TerrainRenderer renderer;
    glm::mat4 view_projection{1.0F};
    glm::dvec3 camera_position{0.0};

private:
    const render::Device& device_;
};

// 4x4 texels, each quarter of one colour: `colours` are those of the top left, the top right,
// the bottom left and the bottom right.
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

formats::Image four_colours() {
    formats::Image made{4, 4, true, {}};
    for (const auto pixel : in_quarters<std::uint32_t>({0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF})) {
        for (const int shift : {24, 16, 8, 0}) {
            made.rgba.push_back(static_cast<std::byte>(pixel >> shift & 0xFF));
        }
    }
    return made;
}
constexpr Rgb blue_of_texture{0, 0, 255};

// The colours at the centres of the four quarters of the frame: top left, top right, bottom
// left, bottom right.
void check_quarters(const formats::Image& drawn, const std::array<Rgb, 4>& expected) {
    check_colour(drawn, -0.5F, 0.5F, expected[0]);
    check_colour(drawn, 0.5F, 0.5F, expected[1]);
    check_colour(drawn, -0.5F, -0.5F, expected[2]);
    check_colour(drawn, 0.5F, -0.5F, expected[3]);
}

} // namespace

TEST_CASE("each tile of the overworld's ground shows the texture of its texture index") {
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

    SUBCASE("a texture set again replaces the previous one") {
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
    SUBCASE("loading again discards both the blocks and the textures") {
        scene.renderer.load({1, 2, {}, nullptr});
        CHECK(scene.renderer.block_count() == 0);
        CHECK_FALSE(scene.renderer.has_texture(0));
        check_quarters(scene.draw(), {background, background, background, background});
    }
    SUBCASE("a block is drawn camera-relative, however far from the world origin both are") {
        const glm::dvec3 far_off{3.0e9 + 100.0, 0.0, 5.0e9 + 100.0};
        scene.set_block(level_ground(), tree, far_off);
        // Two world units to a pixel, over the corner where the four tiles meet.
        scene.look_straight_at(far_off.x + tile_size, far_off.z + tile_size, 64.0F);
        check_quarters(scene.draw(), by_tile);
        scene.set_block(level_ground(), tree);
        scene.look_straight_at(tile_size, tile_size, 64.0F);
        check_quarters(scene.draw(), by_tile);
    }
    SUBCASE("blocks are drawn each at its own origin") {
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

TEST_CASE("terrain blocks outside the view frustum are culled, by their heights too") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565, green565});
    CHECK(scene.renderer.visible_blocks() == 0);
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
    CHECK(scene.renderer.visible_blocks() == 1);

    scene.look_straight_at(Terrain::block_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, green, red, green});
    CHECK(scene.renderer.visible_blocks() == 2);

    scene.look_straight_at(-1.0e6, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {background, background, background, background});
    CHECK(scene.renderer.visible_blocks() == 0);

    // Above the centre of the second block, the only one inside the view frustum.
    const double centre_x = Terrain::block_size * 1.5;
    const double centre_z = Terrain::block_size * 0.5;
    scene.look_down_from(centre_x, 1000.0, centre_z);
    check_quarters(scene.draw(), {green, green, green, green});
    CHECK(scene.renderer.visible_blocks() == 1);

    SUBCASE("ground above the camera is behind it") {
        beside(5000.0F);
        scene.look_down_from(centre_x, 1000.0, centre_z);
        check_quarters(scene.draw(), {background, background, background, background});
        CHECK(scene.renderer.visible_blocks() == 0);
        scene.look_down_from(centre_x, 6000.0, centre_z);
        check_quarters(scene.draw(), {green, green, green, green});
        CHECK(scene.renderer.visible_blocks() == 1);
    }
    SUBCASE("ground beyond the far plane") {
        beside(-2.0e5F);
        scene.look_down_from(centre_x, 1000.0, centre_z);
        check_quarters(scene.draw(), {background, background, background, background});
        CHECK(scene.renderer.visible_blocks() == 0);
    }
    SUBCASE("nothing is visible once nothing is loaded") {
        scene.renderer.load({1, 2, {}, nullptr});
        scene.draw();
        CHECK(scene.renderer.visible_blocks() == 0);
    }
}

TEST_CASE("the ground is back-face culled: drawn from above and not from below") {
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

TEST_CASE("a tile's texture is mapped by the tile's 90-degree rotation steps, mirrored or not") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    struct Laid {
        std::uint8_t turns;
        bool flipped;
        std::array<Rgb, 4> quarters;
    };
    // Unrotated, the texture's left is the tile's lower x and its top the higher z.
    const std::array<Laid, 6> ways{{{0, false, {red, green, blue_of_texture, white}},
                                    {1, false, {blue_of_texture, red, white, green}},
                                    {2, false, {white, blue_of_texture, green, red}},
                                    {3, false, {green, white, red, blue_of_texture}},
                                    {0, true, {green, red, white, blue_of_texture}},
                                    {1, true, {white, green, blue_of_texture, red}}}};
    TerrainScene scene(*graphics);
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, four_colours565);
    // One tile fills the frame.
    scene.look_straight_at(3.5 * tile_size, 6.5 * tile_size, static_cast<float>(cell_size));
    for (const auto& way : ways) {
        CAPTURE(way.turns);
        CAPTURE(way.flipped);
        auto tree = tiles_of_one_texture();
        tile_at(tree, 3, 6).quarter_turns = way.turns;
        tile_at(tree, 3, 6).flipped = way.flipped;
        scene.set_block(level_ground(), tree);
        check_quarters(scene.draw(), way.quarters);
    }
}

TEST_CASE("the ground's vertex colour is its shade with the noise applied, modulated by the day's light") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Red and blue take one noise value at even x and the other at odd x, green by z.
    const formats::IndexedImage noise{2, 1, {0, 255}};
    TerrainScene scene(*graphics);
    scene.load({white565});
    scene.set_block(level_ground(100), tiles_of_one_texture(), glm::dvec3(0.0), noise);
    // The tile at the block's corner: its centre point at the centre of the frame, its corner of
    // lowest x and z at the bottom left.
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

    SUBCASE("unlit, the ground shows its texture alone; untextured, its lighting alone") {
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
    SUBCASE("the colour is clamped to a byte") {
        scene.set_block(level_ground(250), tiles_of_one_texture(), glm::dvec3(0.0), noise);
        scene.renderer.day = {};
        check_colour(scene.draw(), 0.0F, 0.0F, white);
        scene.set_block(level_ground(10), tiles_of_one_texture(), glm::dvec3(0.0), noise);
        check_colour(scene.draw(), -edge, -edge, black);
    }
}

TEST_CASE("a tile's road piece is drawn over its ground, mapped by the piece's own rotation steps") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    formats::Image half_blue{4, 4, true, {}};
    formats::Image nothing{4, 4, true, {}};
    for (std::size_t pixel = 0; pixel < 16; ++pixel) {
        half_blue.rgba.insert(half_blue.rgba.end(), {std::byte{0}, std::byte{0}, std::byte{255}, std::byte{128}});
        nothing.rgba.insert(nothing.rgba.end(), {std::byte{255}, std::byte{0}, std::byte{0}, std::byte{0}});
    }
    const std::vector<formats::Image> pieces{four_colours(), half_blue, nothing};
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).road = TerrainQuadtree::Road{0, 2, false};
    tile_at(tree, 0, 0).quarter_turns = 1;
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

    // The tile with the piece of four colours, rotated 180 degrees by its two turns.
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));
    check_quarters(scene.draw(), {white, blue_of_texture, green, red});

    SUBCASE("the road is lit as the ground is") {
        scene.set_block(level_ground(128), tree);
        check_quarters(scene.draw(), {Rgb{128, 128, 128}, Rgb{0, 0, 128}, Rgb{0, 128, 0}, Rgb{128, 0, 0}});
    }
    SUBCASE("the roads can be switched off") {
        scene.renderer.roads = false;
        check_quarters(scene.draw(), {white, white, white, white});
    }
    SUBCASE("without textures for its pieces no road is drawn") {
        scene.load({white565});
        scene.set_block(level_ground(), tree);
        check_quarters(scene.draw(), {white, white, white, white});
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw(), {white, white, white, white});
    }
}

TEST_CASE("ground far from the camera is sampled from the mipmaps of its texture") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // White in the centre, black all around: a quarter of it is white.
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
    // One tile per pixel, with the centre of the tile at the centre of the pixel.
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

TEST_CASE("fog is applied to the overworld's ground by view depth") {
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

    SUBCASE("the fog is applied over the texture and the lighting of the ground") {
        auto tree = tiles_of_one_texture();
        for (auto& tile : tree.tiles) {
            tile.texture = 1;
        }
        scene.set_block(level_ground(128), tree);
        scene.renderer.fog = level::Fog{haze, 2000.0F, 4000.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 64, 0});
    }
}

TEST_CASE("a tile with water has a quad of the game's water over it, in its own colour") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));

    check_colour(scene.draw(), 0.0F, 0.0F, white);
    // Seen from above it adds specular by its environment map's alpha and transmits a quarter.
    constexpr Rgb with_specular{104, 118, 99};
    check_quarters(scene.draw_with_water(), {with_specular, with_specular, with_specular, with_specular});

    SUBCASE("only the tiles with water have a water quad") {
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw_with_water(), {white, white, with_specular, white});
    }
    SUBCASE("the water is lit by the day's water colour") {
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
    SUBCASE("it is double-sided: drawn from below too, where the ground is culled") {
        water.reflection = image(1, 1, {40, 80, 120, 0});
        scene.load({white565}, {}, &water);
        scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size), true);
        // From below, lower x is to the right.
        check_quarters(scene.draw_with_water(), {background, background, background, Rgb{17, 51, 64}});
    }
    SUBCASE("without textures for it no water is drawn") {
        scene.load({white565});
        scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, white);
    }
}

TEST_CASE("the overworld's wave bump map tiles every 16384 world units, and scrolls with the water's motion") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    for (auto& tile : tree.tiles) {
        tile.water = true;
    }
    // An environment map red on the left and green on the right, and a bump map that slopes one way
    // in its left half and the other way in its right half.
    const level::WaterTextures water{image(2, 1, {255, 0, 0, 0, 0, 255, 0, 0}), {2, 1, {127, 0, -127, 0}}};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);

    constexpr Rgb perturbed_to_green{45, 94, 0};
    constexpr Rgb perturbed_to_red{63, 68, 0};
    scene.look_straight_at(4096.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, perturbed_to_green);
    check_colour(scene.draw_with_water({{0.5F, 0.0F}, {1.0F, 0.0F}}), 0.0F, 0.0F, perturbed_to_red);
    scene.look_straight_at(12288.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, perturbed_to_red);
    scene.look_straight_at(4096.0 + 16384.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, perturbed_to_green);
}

TEST_CASE("fog is applied to the overworld's water by its distance from the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    const level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
    scene.look_down_from(cell_size, 3000.0, cell_size);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, {104, 118, 99});

    // The ground's fog is the first pair of distances, the water's the second.
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    scene.renderer.fog = level::Fog{haze, 1.0e6F, 2.0e6F, 2000.0F, 3800.0F};
    const auto drawn = scene.draw_with_water();
    check_colour(drawn, 0.0F, 0.0F, {84, 139, 81});
    check_colour(drawn, 0.9F, 0.9F, white);
    scene.renderer.fog = level::Fog{haze, 1.0e6F, 2.0e6F, 3000.0F, 4000.0F};
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, {104, 118, 99});
}

TEST_CASE("a terrain renderer rejects inconsistent data and keeps what it has loaded") {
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

    const std::vector<formats::Image> uneven{plain(2, 255, 0, 0), plain(1, 255, 0, 0)};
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
    auto& tile_centre = mesh.points[terrain::GroundMesh::centre_of(4, 0)];
    SUBCASE("a tile with a texture that was not set") {
        tile_centre.texture = 2;
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
        scene.renderer.load({2, 2, {}, nullptr});
        scene.renderer.set_texture(1, std::vector<std::uint16_t>(4, green565));
        tile_centre.texture = 0;
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
        CHECK_FALSE(scene.renderer.has_block(0));
        return;
    }
    SUBCASE("only the centre point of a tile says what covers it") {
        mesh.points[terrain::GroundMesh::centre_of(4, 0) - 1].texture = 2;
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
    SUBCASE("water that is not whole quads") {
        mesh.water.resize(3);
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    CHECK(scene.renderer.block_count() == 1);
    check_quarters(scene.draw(), as_set);
}

namespace {

// What the ground shows of a point without noise under a white texture, as the rules have it.
Rgb lit_ground(const render::GroundLights& lights, const std::array<float, 3>& day, const formats::Vec3& point,
               std::uint8_t shade) {
    const auto lit = terrain::lit(lights.rules, lights.sources, point, shade);
    const auto colour = terrain::ground_colour(lights.rules, terrain::colour_of(lit.shade, {128, 128, 128}), day,
                                               lit.light, lights.hour);
    return {static_cast<int>(colour[0]), static_cast<int>(colour[1]), static_cast<int>(colour[2])};
}

} // namespace

TEST_CASE("a light source raises the shade of the ground that it reaches and shows the ground's own colour there") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    constexpr float ground_height = 50.0F;
    TerrainScene scene(*graphics);
    scene.load({white565});
    scene.set_block(level_ground(100, ground_height), tiles_of_one_texture());
    scene.renderer.day.ground = {128.0F, 255.0F, 64.0F};
    // 300 world units over the grid's point (4, 4).
    scene.renderer.lights = {terrain::collectors_rules,
                             {{{4096.0F, 350.0F, 4096.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}},
                             0.0F};
    glm::dvec3 origin{0.0};
    const auto shown_at = [&](std::size_t x, std::size_t z) {
        scene.look_straight_at(origin.x + static_cast<double>(x) * cell_size,
                               origin.z + static_cast<double>(z) * cell_size, 256.0F);
        return colour_at(scene.draw(), 0.0F, 0.0F);
    };
    const auto expected_at = [&](std::size_t x, std::size_t z) {
        return lit_ground(scene.renderer.lights, scene.renderer.day.ground,
                          {static_cast<float>(origin.x) + static_cast<float>(x) * 1024.0F, ground_height,
                           static_cast<float>(origin.z) + static_cast<float>(z) * 1024.0F},
                          100);
    };
    const auto check_points = [&] {
        for (const auto& [x, z] : {std::pair{4, 4}, std::pair{5, 4}, std::pair{4, 6}, std::pair{6, 6}, std::pair{1, 4},
                                   std::pair{3, 2}, std::pair{8, 4}}) {
            CAPTURE(x);
            CAPTURE(z);
            const auto shown = shown_at(static_cast<std::size_t>(x), static_cast<std::size_t>(z));
            const auto expected = expected_at(static_cast<std::size_t>(x), static_cast<std::size_t>(z));
            for (std::size_t part = 0; part < 3; ++part) {
                CHECK(std::abs(shown[part] - expected[part]) <= slack);
            }
        }
    };

    // Under the light the shade is 185 and 235 of 255 is the ground's own colour.
    CHECK(expected_at(4, 4) == Rgb{177, 185, 174});
    // Beyond the light's radius the ground is in the light of the day alone.
    CHECK(expected_at(8, 4) == Rgb{50, 100, 25});
    CHECK(expected_at(5, 4) != expected_at(6, 6));
    check_points();

    SUBCASE("the Steam release tints it a pale blue, and leaves its shade") {
        scene.renderer.lights.rules = terrain::steam_rules;
        CHECK(expected_at(4, 4) == Rgb{78, 92, 178});
        check_points();
    }
    SUBCASE("half as much at noon") {
        scene.renderer.lights.rules = terrain::steam_rules;
        scene.renderer.lights.hour = 12.0F;
        CHECK(expected_at(4, 4) == Rgb{64, 96, 101});
        check_points();
    }
    SUBCASE("the light is where it is in the world, wherever the block and the camera are") {
        origin = {14.0 * double{Terrain::block_size}, 0.0, 12.0 * double{Terrain::block_size}};
        scene.set_block(level_ground(100, ground_height), tiles_of_one_texture(), origin);
        scene.renderer.lights.sources[0].position.x += static_cast<float>(origin.x);
        scene.renderer.lights.sources[0].position.z += static_cast<float>(origin.z);
        CHECK(expected_at(4, 4) == Rgb{177, 185, 174});
        check_points();
    }
    SUBCASE("the distance to the light counts the height of the ground") {
        scene.set_block(level_ground(100, -1950.0F), tiles_of_one_texture());
        // 2300 units under the light, of its 4000.
        CHECK(shown_at(4, 4) != Rgb{177, 185, 174});
        check_colour(scene.draw(), 0.0F, 0.0F, lit_ground(scene.renderer.lights, scene.renderer.day.ground,
                                                           {4096.0F, -1950.0F, 4096.0F}, 100));
    }
    SUBCASE("a point takes the most that any of the lights gives it") {
        scene.renderer.lights.sources.push_back({{5120.0F, 150.0F, 4096.0F}, 2000.0F, {0.0F, 250.0F, 0.0F}});
        CHECK(expected_at(5, 4) == lit_ground({terrain::collectors_rules, {scene.renderer.lights.sources[1]}, 0.0F},
                                              scene.renderer.day.ground, {5120.0F, ground_height, 4096.0F}, 100));
        check_points();
    }
    SUBCASE("a frame shows the first sixteen lights") {
        const auto over_the_point = scene.renderer.lights.sources[0];
        scene.renderer.lights.sources.assign(render::GroundLightsData::max_lights,
                                             {{90000.0F, 0.0F, 90000.0F}, 1000.0F, {255.0F, 255.0F, 255.0F}});
        scene.renderer.lights.sources.push_back(over_the_point);
        check_colour((shown_at(4, 4), scene.draw()), 0.0F, 0.0F, {50, 100, 25});
        scene.renderer.lights.sources.erase(scene.renderer.lights.sources.begin());
        check_colour(scene.draw(), 0.0F, 0.0F, {177, 185, 174});
    }
    SUBCASE("unlit ground takes none of it") {
        scene.renderer.lit = false;
        CHECK(shown_at(4, 4) == white);
    }
    SUBCASE("without lights the ground is as the day lights it") {
        scene.renderer.lights.sources.clear();
        CHECK(shown_at(4, 4) == Rgb{50, 100, 25});
    }
}

TEST_CASE("the water is brighter over ground whose shade a light source raises") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    const level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    TerrainScene scene(*graphics);
    // Under black ground, which shows nothing through the water.
    scene.load({black565}, {}, &water);
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size) / 2.0F);
    const auto over_ground_of = [&](std::uint8_t shade, float ground_height = 0.0F) {
        scene.set_block(level_ground(shade, ground_height, 100.0F), tree);
        return colour_at(scene.draw_with_water(), 0.0F, 0.0F);
    };
    const auto unlit_100 = over_ground_of(100);
    const auto unlit_127 = over_ground_of(127);
    CHECK(unlit_127[1] > unlit_100[1] + 5);

    // Over the middle of the tile, on the ground: 0.638 of it reaches each corner of the quad.
    scene.renderer.lights = {terrain::collectors_rules,
                             {{{1024.0F, 0.0F, 1024.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}},
                             0.0F};
    CHECK(over_ground_of(100) == unlit_127);

    SUBCASE("by the height of the ground under it, not by its own") {
        // 3331 units from the corners of the ground, which leaves a shade of 33.
        CHECK(over_ground_of(100, -3000.0F) == unlit_100);
    }
    SUBCASE("a shade above what the light raises it to stays") {
        CHECK(over_ground_of(127) == unlit_127);
        const auto unlit_200 = (scene.renderer.lights.sources.clear(), over_ground_of(200));
        scene.renderer.lights.sources = {{{1024.0F, 0.0F, 1024.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}};
        CHECK(over_ground_of(200) == unlit_200);
    }
    SUBCASE("in the Steam release, where a light leaves the shade, it is as without the light") {
        scene.renderer.lights.rules = terrain::steam_rules;
        CHECK(over_ground_of(100) == unlit_100);
    }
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
    CHECK(scene.renderer.visible_blocks() == 0);
}

TEST_CASE("a tile's texture coordinates are inset from the texture's edges, the rest stretched over the tile") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    // 4x4 texels, the left half red and the right half green.
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, in_quarters<std::uint16_t>({red565, green565, red565, green565}));
    scene.set_block(level_ground(), tiles_of_one_texture());
    // One tile fills the frame.
    scene.look_straight_at(tile_size / 2.0, tile_size / 2.0, static_cast<float>(tile_size / 2.0));

    // Between the centres of the texture's second and third texels the red blends to green.
    const auto expected_at = [](float x, float inset) {
        const auto width = static_cast<float>(frame_size.width);
        const float across = (std::floor((x + 1.0F) / 2.0F * width) + 0.5F) / width;
        const float in_texture = inset + across * (1.0F - 2.0F * inset);
        const float green_share = std::clamp((in_texture - 0.375F) / 0.25F, 0.0F, 1.0F);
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
// Far enough from the world origin that a float resolves only eighths of a world unit there.
constexpr double far_east = 1.9e6;
constexpr double far_north = 1.7e6;

struct SceneryScene {
    explicit SceneryScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        renderer.lit = false;
        renderer.view_distance = 1.0e7F;
    }
    ~SceneryScene() { CHECK(device_.validation_messages() == 0); }

    // As the terrain's scene looks: x to the right and z up the frame.
    void look_straight_at(double x, double z, float half) {
        constexpr double away = 1.0e6;
        camera_position = {x, away, z};
        auto projection = glm::orthoLH_ZO(-half, half, -half, half, 1.0F, static_cast<float>(2.0 * away));
        projection[1][1] = -projection[1][1];
        view_projection =
            projection * glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    void look_down_from(double x, double height, double z) {
        camera_position = {x, height, z};
        view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    // A 90-degree field of view: what is `deep` ahead of the camera shows `deep` to each side of
    // the centre. Yawed from world +z towards +x, and pitched up from the horizontal.
    void look_from(const glm::dvec3& from, float turned = 0.0F, float up = 0.0F) {
        camera_position = from;
        const glm::vec3 ahead{std::sin(turned) * std::cos(up), std::sin(up), std::cos(turned) * std::cos(up)};
        view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), ahead, glm::vec3(0.0F, 1.0F, 0.0F));
    }

    formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view_projection, camera_position);
            },
            blue);
    }

    render::OffscreenTarget target;
    render::SceneryRenderer renderer;
    glm::mat4 view_projection{1.0F};
    glm::dvec3 camera_position{0.0};

private:
    const render::Device& device_;
};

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

formats::Vec3 from_far(float x, float y, float z) {
    return {static_cast<float>(far_east) + x, y, static_cast<float>(far_north) + z};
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
    SUBCASE("with a special light a prop has the others too") {
        auto red = over(near, false);
        red.colour = {0.3F, 0.0F, 0.0F};
        auto green = red;
        green.colour = {0.0F, 0.15F, 0.0F};
        scene.renderer.set_block(0, {near, apart, dull}, std::vector{green, red});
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

TEST_CASE("a scenery monster is posed by its body's animation, and all monsters of one body share the pose") {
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

    // The sliding ones are this far to the right of their positions.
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

    // The sliding ones are this far to the right of their positions.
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
    SUBCASE("and follows a monster in a pose of its own, which the others of its body are not in") {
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

TEST_CASE("a scenery renderer rejects a monster of a body and an item of a model it was not given") {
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
                         "the scenery has body 7 with those textures already", render::RenderError);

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
                             "block 40 has a monster that wears textures on body 7 that the scenery was not given",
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

namespace {

// The block that `far_east`, `far_north` lies in.
constexpr std::uint32_t far_block = 12 * 16 + 14;
constexpr float camera_height = 5000.0F;

// Red and green above white and black, each `side / 2` texels wide and high and of that alpha.
formats::Image quarters_of(std::uint32_t side, std::uint8_t alpha = 255) {
    formats::Image quarters{side, side, true, {}};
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

// A scene with one sprite 1000 wide and high, and the camera 1000 from its centre whatever
// direction it looks at it from: the sprite reaches halfway to each edge of the frame.
struct CoverScene : SceneryScene {
    explicit CoverScene(const render::Device& graphics) : SceneryScene(graphics) {}

    void stand(const formats::Image& image, float sway = 0.0F, bool mirrored = false) {
        renderer.set_sprite_kind(1, image, sway);
        auto sprite = sprite_at(centre, 1000.0F, 1000.0F);
        sprite.mirrored = mirrored;
        renderer.set_cover(far_block, std::vector{sprite});
    }

    void look_at_it(float turned = 0.0F, float up = 0.0F, double from = 1000.0) {
        const glm::dvec3 ahead{std::sin(turned) * std::cos(up), std::sin(up), std::cos(turned) * std::cos(up)};
        look_from(glm::dvec3{centre.x, centre.y, centre.z} - from * ahead, turned, up);
    }

    formats::Vec3 centre = from_far(0.0F, camera_height, 0.0F);
};

// The projected corners of a convex quad: the paint is just inside each and the background just outside it.
void check_corners(const formats::Image& drawn, const std::array<glm::vec2, 4>& corners, const Rgb& colour) {
    const glm::vec2 centre = (corners[0] + corners[1] + corners[2] + corners[3]) / 4.0F;
    for (const auto& corner : corners) {
        const glm::vec2 inwards = glm::sign(centre - corner) * 0.05F;
        check_colour(drawn, corner.x + inwards.x, corner.y + inwards.y, colour);
        check_colour(drawn, corner.x - inwards.x, corner.y + inwards.y, background);
        check_colour(drawn, corner.x + inwards.x, corner.y - inwards.y, background);
    }
}

// Top left, top right, bottom left and bottom right of a sprite 1000 wide and high that is
// 1000 ahead, with its top edge that far to the right and that much deeper into the view.
std::array<glm::vec2, 4> swayed_corners(float aside, float deeper) {
    const float top = 1000.0F + deeper;
    return {{{(-500.0F + aside) / top, 500.0F / top},
             {(500.0F + aside) / top, 500.0F / top},
             {-0.5F, -0.5F},
             {0.5F, -0.5F}}};
}

} // namespace

TEST_CASE("a ground-cover sprite is a vertical billboard, perpendicular to the camera's horizontal view direction") {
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
        CHECK(scene.renderer.visible_sprites() == 1);
    }

    SUBCASE("it does not tilt back for a camera that pitches down at it") {
        const float down = glm::radians(30.0F);
        scene.look_at_it(0.4F, -down);
        const auto drawn = scene.draw();
        // Its top is nearer than its centre and its base farther.
        const float top = 500.0F * std::cos(down) / (1000.0F - 500.0F * std::sin(down));
        const float foot = -500.0F * std::cos(down) / (1000.0F + 500.0F * std::sin(down));
        check_colour(drawn, 0.2F, top - 0.12F, green);
        check_colour(drawn, 0.2F, top + 0.06F, background);
        check_colour(drawn, 0.2F, foot + 0.06F, black);
        check_colour(drawn, 0.2F, foot - 0.06F, background);
        check_colour(drawn, -0.2F, 0.2F, red);
    }
    SUBCASE("its texture wraps at its edges, where the top row is filtered with the bottom one") {
        scene.look_at_it();
        const auto drawn = scene.draw();
        // A frame pixel is 7/32 of a texel: the centre of the first is half of that past the edge.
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
    SUBCASE("nor does it roll with a camera that rolls: its width stays horizontal") {
        const float rolled = glm::radians(30.0F);
        scene.camera_position = glm::dvec3{scene.centre.x, scene.centre.y, scene.centre.z} -
            glm::dvec3{0.0, 0.0, 1000.0};
        scene.view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                            glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F),
                                          glm::vec3(std::sin(rolled), std::cos(rolled), 0.0F));
        const auto drawn = scene.draw();
        // The frame coordinates of a point that many units east of the sprite's centre and above it.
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
    SUBCASE("seen from straight above it is edge-on, and covers no pixels") {
        scene.look_down_from(far_east, double{camera_height} + 1000.0, far_north);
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
    SUBCASE("it is dropped with its block") {
        scene.look_at_it();
        scene.renderer.drop_block(far_block);
        CHECK(scene.renderer.sprite_count() == 0);
        check_colour(scene.draw(), -0.25F, 0.25F, background);
        CHECK(scene.renderer.visible_sprites() == 0);
    }
}

TEST_CASE("a ground-cover sprite's texture coordinates run from the first texel to the last, not past it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    // One texel of each colour: the sprite's centre is the centre of the first, and its far
    // corner is where the four meet.
    scene.stand(quarters_of(2));
    scene.look_at_it();
    const auto drawn = scene.draw();
    const auto expected = [](glm::vec2 at) {
        // The distance from the centre of the first texel, in texels.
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
        check_colour(drawn, x * pixel, y * pixel, expected(pixel_centre(x * pixel, y * pixel)));
    }
    // Red but for the half of a pixel of the frame.
    check_colour(drawn, 0.0F, 0.0F, {251, 8, 4});
}

TEST_CASE("every second sprite of a cell shows its texture mirrored") {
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

TEST_CASE("a block's ground cover is drawn kind by kind, each sprite with its own size at its position") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 200, 100, 50), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 0, 255, 0), 0.0F);
    CHECK(scene.renderer.has_sprite_kind(2));
    CHECK(!scene.renderer.has_sprite_kind(3));
    // 1000 ahead of a camera that looks north: one to the left, two to the right, one above the other.
    scene.renderer.set_cover(far_block,
                             std::vector{
                                 sprite_at(from_far(400.0F, camera_height + 300.0F, 1000.0F), 400.0F, 200.0F, 2),
                                 sprite_at(from_far(-500.0F, camera_height, 1000.0F), 200.0F, 800.0F, 1),
                                 sprite_at(from_far(400.0F, camera_height - 300.0F, 1000.0F), 200.0F, 400.0F, 2),
                             });
    CHECK(scene.renderer.sprite_count() == 3);
    scene.look_from({far_east, double{camera_height}, far_north});
    const auto drawn = scene.draw();
    CHECK(scene.renderer.visible_sprites() == 3);
    check_corners(drawn, {{{-0.6F, 0.4F}, {-0.4F, 0.4F}, {-0.6F, -0.4F}, {-0.4F, -0.4F}}}, paint);
    check_corners(drawn, {{{0.2F, 0.4F}, {0.6F, 0.4F}, {0.2F, 0.2F}, {0.6F, 0.2F}}}, green);
    check_corners(drawn, {{{0.3F, -0.1F}, {0.5F, -0.1F}, {0.3F, -0.5F}, {0.5F, -0.5F}}}, green);

    SUBCASE("a block that is set again has what it was set to") {
        scene.renderer.set_cover(far_block,
                                 std::vector{sprite_at(from_far(0.0F, camera_height, 1000.0F), 400.0F, 400.0F, 1)});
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
    SUBCASE("a kind is set once, with a non-empty image, before the sprites of that kind") {
        CHECK_THROWS_AS(scene.renderer.set_sprite_kind(1, plain(4, 1, 2, 3), 0.0F), render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_sprite_kind(5, formats::Image{}, 0.0F), render::RenderError);
        CHECK(!scene.renderer.has_sprite_kind(5));
        CHECK_THROWS_AS(
            scene.renderer.set_cover(3, std::vector{sprite_at(from_far(0.0F, 0.0F, 0.0F), 1.0F, 1.0F, 7)}),
            render::RenderError);
        CHECK(scene.renderer.sprite_count() == 3);
        check_colour(scene.draw(), -0.5F, 0.0F, paint);
    }
}

TEST_CASE("a ground-cover sprite is alpha-tested: drawn opaque where the alpha of its texture is 40 of 255 or more") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    // The left half just under the alpha-test threshold, the right half just at it.
    formats::Image image{8, 8, true, {}};
    for (std::uint32_t at = 0; at < 64; ++at) {
        for (const int part : {200, 100, 50, at % 8 < 4 ? 39 : 40}) {
            image.rgba.push_back(static_cast<std::byte>(part));
        }
    }
    scene.stand(image);
    scene.look_at_it();
    const auto drawn = scene.draw();
    for (const float y : {-0.4F, 0.0F, 0.4F}) {
        check_colour(drawn, -0.25F, y, background);
        check_colour(drawn, 0.3F, y, paint);
        check_colour(drawn, 0.45F, y, paint);
    }
}

TEST_CASE("the ground cover is lit by the day's ground colour, scaled by the shade of each sprite") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 255, 255, 255), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 200, 100, 50), 0.0F);
    auto sunlit = sprite_at(from_far(-500.0F, camera_height, 1000.0F), 400.0F, 400.0F, 1);
    auto in_the_shade = sprite_at(from_far(0.0F, camera_height, 1000.0F), 400.0F, 400.0F, 1);
    in_the_shade.shade = 128;
    auto painted = sprite_at(from_far(500.0F, camera_height, 1000.0F), 400.0F, 400.0F, 2);
    painted.shade = 128;
    scene.renderer.set_cover(far_block, std::vector{sunlit, in_the_shade, painted});
    scene.look_from({far_east, double{camera_height}, far_north});
    scene.renderer.lit = true;
    scene.renderer.day.ground = {200.0F, 100.0F, 51.0F};
    scene.renderer.day.water = {7.0F, 7.0F, 7.0F};

    const auto drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.0F, {200, 100, 51});
    // Each channel is the integer part of the day's times 128 of 255.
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

TEST_CASE("a light source on the ground lights the ground cover as it lights the ground at a sprite's foot") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 255, 255, 255), 0.0F);
    // Its foot is 200 under its centre.
    const auto centre = from_far(0.0F, camera_height, 1000.0F);
    auto sprite = sprite_at(centre, 400.0F, 400.0F);
    sprite.shade = 128;
    auto beyond = sprite_at(from_far(600.0F, camera_height, 1000.0F), 400.0F, 400.0F);
    beyond.shade = 128;
    scene.renderer.set_cover(far_block, std::vector{sprite, beyond});
    scene.look_from({far_east, double{camera_height}, far_north});
    scene.renderer.lit = true;
    scene.renderer.day.ground = {128.0F, 255.0F, 64.0F};
    scene.renderer.hour = 0.0F;
    // 300 over the corner of the sprite's cell, as high as its foot. The other sprite is in the
    // next cell along x.
    const formats::Vec3 corner{std::floor(centre.x / 1024.0F) * 1024.0F, centre.y - 200.0F,
                               std::floor(centre.z / 1024.0F) * 1024.0F};
    REQUIRE(std::floor(beyond.position.x / 1024.0F) * 1024.0F == corner.x + 1024.0F);
    scene.renderer.ground_lights = {{{corner.x, corner.y + 300.0F, corner.z}, 4096.0F, {255.0F, 255.0F, 255.0F}}};
    const auto expected = [&](const terrain::CoverSprite& of) {
        const auto lit = terrain::lit_under(scene.renderer.rules, scene.renderer.ground_lights, of.position.x,
                                            of.position.z, of.position.y - of.height / 2.0F, of.shade);
        const auto colour =
            terrain::cover_colour(scene.renderer.rules, lit.shade, scene.renderer.day.ground, lit.light,
                                  scene.renderer.hour);
        return Rgb{static_cast<int>(colour[0]), static_cast<int>(colour[1]), static_cast<int>(colour[2])};
    };

    // The shade under it is raised to 205, and 236 of 255 is that grey.
    CHECK(expected(sprite) == Rgb{197, 205, 193});
    CHECK(expected(beyond) != expected(sprite));
    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, expected(sprite));
    check_colour(drawn, 0.6F, 0.0F, expected(beyond));

    SUBCASE("wherever in its cell the sprite is") {
        auto moved = sprite;
        moved.position.x = corner.x + 1000.0F;
        scene.renderer.set_cover(far_block, std::vector{moved});
        CHECK(expected(moved) == Rgb{197, 205, 193});
        check_colour(scene.draw(), (moved.position.x - centre.x) / 1000.0F, 0.0F, {197, 205, 193});
    }
    SUBCASE("the Steam release tints it a pale blue, by the hour") {
        scene.renderer.rules = terrain::steam_rules;
        CHECK(expected(sprite) == Rgb{79, 94, 179});
        drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, expected(sprite));
        check_colour(drawn, 0.6F, 0.0F, expected(beyond));
        scene.renderer.hour = 12.0F;
        CHECK(expected(sprite) != Rgb{79, 94, 179});
        check_colour(scene.draw(), 0.0F, 0.0F, expected(sprite));
    }
    SUBCASE("a light that does not reach the foot of a sprite leaves it in the light of the day") {
        scene.renderer.ground_lights[0].position.y = corner.y + 5000.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 128, 32});
    }
    SUBCASE("an unlit sprite takes none of it") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.0F, 0.0F, white);
    }
}

TEST_CASE("fog is applied to the ground cover as to the ground, by the view depth of a sprite") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(plain(4, 200, 100, 50));
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    const level::Colour own{200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F};
    // The ranges for objects are not the ground's.
    scene.renderer.fog = level::Fog{haze, 500.0F, 1500.0F, 0.0F, 1.0F};

    for (const float turned : {0.0F, 1.1F}) {
        CAPTURE(turned);
        scene.look_at_it(turned);
        const auto drawn = scene.draw();
        // The same view depth at its edges as at its centre, though farther from the camera there.
        for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.45F, 0.45F}, std::pair{-0.45F, -0.3F}}) {
            check_colour(drawn, x, y, as_drawn(mixed(haze, own, 0.5F)));
        }
        check_colour(drawn, 0.0F, 0.0F, {100, 114, 25});
    }

    SUBCASE("and by the view depth of each of its corners, when they differ") {
        // From above, the top of the sprite is 250 nearer than its centre and its base 250 farther.
        const float down = glm::radians(30.0F);
        scene.look_at_it(0.0F, -down);
        const auto drawn = scene.draw();
        const auto left_at = [&](float y) {
            const float above_centre = 1000.0F * y / (std::cos(down) + y * std::sin(down));
            return level::Fog::factor(500.0F, 1500.0F, 1000.0F - above_centre * std::sin(down));
        };
        CHECK(left_at(500.0F * std::cos(down) / 750.0F) == doctest::Approx(0.75));
        CHECK(left_at(-500.0F * std::cos(down) / 1250.0F) == doctest::Approx(0.25));
        for (const float y : {0.5F, 0.3125F, 0.0F, -0.3125F}) {
            check_colour(drawn, 0.0F, y, as_drawn(mixed(haze, own, left_at(pixel_centre(0.0F, y).y))));
        }
    }
    SUBCASE("from the fog end on, a sprite is drawn in the fog colour alone") {
        scene.renderer.fog = level::Fog{haze, 500.0F, 900.0F, 0.0F, 1.0F};
        scene.look_at_it();
        check_colour(scene.draw(), 0.0F, 0.0F, as_drawn(haze));
    }
}

TEST_CASE("a ground-cover sprite fades out with its distance from the camera, and is gone before the view distance") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    const level::Colour own{200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F};
    const level::Colour behind{0.0F, 0.0F, 1.0F};
    const auto faded = [&](float view_distance, float distance, float alpha = 1.0F) {
        const float kept = static_cast<float>(terrain::cover_opacity(terrain::cover_draw_distance(view_distance),
                                                                     distance));
        return as_drawn(mixed(behind, own, alpha * kept / 255.0F));
    };

    SUBCASE("from 0.66 of the view distance to 0.85 of it") {
        scene.stand(plain(4, 200, 100, 50));
        scene.look_at_it();
        for (const float view_distance : {1600.0F, 1500.0F, 1400.0F, 1300.0F, 1250.0F}) {
            CAPTURE(view_distance);
            scene.renderer.view_distance = view_distance;
            const auto drawn = scene.draw();
            check_colour(drawn, 0.0F, 0.0F, faded(view_distance, 1000.0F));
            // The whole sprite fades by the distance of its centre.
            check_colour(drawn, 0.45F, 0.45F, faded(view_distance, 1000.0F));
            CHECK(scene.renderer.visible_sprites() == 1);
        }
        scene.renderer.view_distance = 1600.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        scene.renderer.view_distance = 1400.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {144, 72, 108});

        // The distance is the same whatever direction the camera looks from: from above, its centre is 1000 away.
        scene.look_at_it(0.9F, -1.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, faded(1400.0F, 1000.0F));
        // And off to the side of the view, at the same distance but a smaller view depth.
        const glm::dvec3 centre{scene.centre.x, scene.centre.y, scene.centre.z};
        scene.look_from(centre - glm::dvec3{0.0, 0.0, 1000.0}, 0.5F);
        check_colour(scene.draw(), -0.5F, 0.0F, faded(1400.0F, 1000.0F));

        // Its remaining opacity is an integer of 255: at 40 it is drawn, where 39.3 would not be.
        scene.look_at_it();
        scene.renderer.view_distance = 1218.4F;
        REQUIRE(terrain::cover_opacity(terrain::cover_draw_distance(1218.4F), 1000.0F) == 40);
        check_colour(scene.draw(), 0.0F, 0.0F, faded(1218.4F, 1000.0F));
        check_colour(scene.draw(), 0.0F, 0.0F, {31, 16, 223});

        // With less than 40 of 255 left of its alpha, nothing of it is drawn.
        scene.renderer.view_distance = 1210.0F;
        REQUIRE(terrain::cover_opacity(terrain::cover_draw_distance(1210.0F), 1000.0F) < 40);
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        scene.renderer.view_distance = 1170.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
    }
    SUBCASE("only then is it alpha-blended with what is behind it, by the alpha of its texture") {
        scene.stand(quarters_of(8, 128));
        scene.look_at_it();
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);
        scene.renderer.view_distance = 1450.0F;
        const float kept = static_cast<float>(terrain::cover_opacity(terrain::cover_draw_distance(1450.0F), 1000.0F));
        REQUIRE(kept < 255.0F);
        REQUIRE(kept * 128.0F / 255.0F > 60.0F);
        const float left = kept / 255.0F * 128.0F / 255.0F;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.25F, 0.25F, as_drawn(mixed(behind, {1.0F, 0.0F, 0.0F}, left)));
        check_colour(drawn, -0.25F, -0.25F, as_drawn(mixed(behind, {1.0F, 1.0F, 1.0F}, left)));
    }
    SUBCASE("a view distance that ends where the fade would start shows no ground cover") {
        scene.stand(plain(4, 200, 100, 50));
        scene.look_at_it();
        scene.renderer.view_distance = 0.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        CHECK(scene.renderer.visible_sprites() == 0);
    }
}

TEST_CASE("the wind displaces the top of a ground-cover sprite sideways and in view depth, its base stays fixed") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    const float turn = 2.0F * std::numbers::pi_v<float> / 1024.0F;
    // Where the sway is 32/1024 of a turn further on.
    scene.centre = from_far(390.0F, camera_height, 0.0F);
    REQUIRE(terrain::cover_phase_lead(scene.centre) == 0.0F);
    // For a kind that takes half of the wind's sway: the sideways and the view-depth displacement.
    const auto half = [&](float seconds) {
        const auto sway = terrain::cover_sway_at(scene.renderer.rules, double{seconds});
        return std::pair{0.5F * sway.amplitude * std::sin(sway.phase * turn),
                         0.5F * sway.amplitude * 1.5F * std::sin((sway.phase + 768.0F) * turn)};
    };

    SUBCASE("a kind that does not sway stands still") {
        scene.stand(plain(4, 200, 100, 50), 0.0F);
        scene.look_at_it();
        scene.renderer.advance(3.3F);
        check_corners(scene.draw(), swayed_corners(0.0F, 0.0F), paint);
    }
    SUBCASE("a kind sways by its share of the wind's amplitude, which depends on the release") {
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_it();
        // As the wind starts the top is at its nearest: by half of one and a half times 256.
        CHECK(half(0.0F).first == 0.0F);
        CHECK(half(0.0F).second == doctest::Approx(-192.0));
        check_corners(scene.draw(), swayed_corners(0.0F, -192.0F), paint);

        scene.renderer.rules = terrain::steam_rules;
        check_corners(scene.draw(), swayed_corners(0.0F, -96.0F), paint);
    }
    SUBCASE("a sprite's phase lead on the wind depends on its position") {
        // A quarter of a turn further on: 256 steps of 12 units.
        scene.centre = from_far(390.0F + 3072.0F, camera_height, 0.0F);
        REQUIRE(terrain::cover_phase_lead(scene.centre) == 256.0F);
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_it();
        check_corners(scene.draw(), swayed_corners(128.0F, 0.0F), paint);
    }
    SUBCASE("sideways is to the camera's right, and deeper is along its view direction, wherever that points") {
        scene.centre = from_far(390.0F + 3072.0F, camera_height, 0.0F);
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        for (const float turned : {1.3F, -2.6F}) {
            CAPTURE(turned);
            scene.look_at_it(turned);
            check_corners(scene.draw(), swayed_corners(128.0F, 0.0F), paint);
        }
        scene.centre = from_far(390.0F, camera_height, 0.0F);
        scene.renderer.set_cover(far_block, std::vector{sprite_at(scene.centre, 1000.0F, 1000.0F)});
        scene.look_at_it(2.2F);
        check_corners(scene.draw(), swayed_corners(0.0F, -192.0F), paint);
    }
    SUBCASE("the time advanced drives the wind") {
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_it();
        // A time at which the wind displaces the top well to one side.
        float seconds = 0.5F;
        while (std::abs(half(seconds).first) < 100.0F && seconds < 60.0F) {
            seconds += 0.0625F;
        }
        REQUIRE(std::abs(half(seconds).first) >= 100.0F);
        scene.renderer.advance(seconds);
        check_corners(scene.draw(), swayed_corners(half(seconds).first, half(seconds).second), paint);
    }
}

TEST_CASE("the ground cover of a block outside the view frustum, or wholly beyond the fade end, is not drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 200, 100, 50), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 200, 100, 50), 1.0F);
    const auto two_of = [](std::uint16_t kind) {
        return std::vector{sprite_at(from_far(0.0F, camera_height, 1000.0F), 400.0F, 400.0F, kind),
                           sprite_at(from_far(300.0F, camera_height, 1300.0F), 400.0F, 400.0F, kind)};
    };
    scene.renderer.set_cover(far_block, two_of(1));
    const glm::dvec3 camera_position{far_east, double{camera_height}, far_north};
    scene.look_from(camera_position);
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 2);
    // Behind the camera.
    scene.look_from(camera_position, std::numbers::pi_v<float>);
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 0);

    // The nearest of the block is 800 from the camera, and a sprite's fade ends at 0.85 of the view distance.
    scene.look_from(camera_position);
    scene.renderer.view_distance = 1000.0F;
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 2);
    scene.renderer.view_distance = 900.0F;
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 0);

    SUBCASE("it is drawn while the wind may bring the top of one of its sprites near enough") {
        // By one and a half times 256 for a kind that sways fully.
        scene.renderer.set_cover(far_block, two_of(2));
        scene.renderer.view_distance = 500.0F;
        scene.draw();
        CHECK(scene.renderer.visible_sprites() == 2);
        scene.renderer.view_distance = 480.0F;
        scene.draw();
        CHECK(scene.renderer.visible_sprites() == 0);
    }
}

namespace {

using render::SkyRenderer;

// The sky as a frame draws it, with a 90-degree vertical field of view.
struct SkyScene {
    explicit SkyScene(const render::Device& graphics, VkExtent2D size = frame_size)
        : target(graphics, size), renderer(graphics, target.render_pass()), device_(graphics) {
        look({0.0F, 0.0F, 1.0F});
    }
    ~SkyScene() { CHECK(device_.validation_messages() == 0); }

    void look(const glm::vec3& ahead, const glm::vec3& up = {0.0F, 1.0F, 0.0F}, float far_plane = 1.0e5F) {
        const auto size = target.extent();
        const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
        view.view_projection = ModelRenderer::perspective(glm::half_pi<float>(), aspect, 1.0F, far_plane) *
                           glm::lookAtLH(glm::vec3(0.0F), ahead, up);
    }
    // Straight up, with north at the top of the frame: east is on its left.
    void look_up() { look({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}); }

    formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, view); }, blue);
    }

    render::OffscreenTarget target;
    SkyRenderer renderer;
    SkyRenderer::View view;

private:
    const render::Device& device_;
};

// The view direction through a point of the frame, in pixels from its top left, for a scene that looks north.
formats::Vec3 towards(float column, float row, VkExtent2D size = frame_size) {
    const auto width = static_cast<float>(size.width);
    const auto height = static_cast<float>(size.height);
    const auto way =
        glm::normalize(glm::vec3{(column / width * 2.0F - 1.0F) * width / height, 1.0F - row / height * 2.0F, 1.0F});
    return {way.x, way.y, way.z};
}

using Pixel = std::array<std::uint32_t, 2>;

Rgb pixel_at(const formats::Image& drawn, const Pixel& pixel) {
    const std::size_t at = (std::size_t{pixel[1]} * drawn.width + pixel[0]) * 4;
    return {std::to_integer<int>(drawn.rgba[at]), std::to_integer<int>(drawn.rgba[at + 1]),
            std::to_integer<int>(drawn.rgba[at + 2])};
}

// The pixels that are not the clear colour, row by row, each as its column and its row.
std::vector<Pixel> painted(const formats::Image& drawn) {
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

formats::Image square_of(std::uint32_t side, const Rgb& colour, std::uint8_t alpha = 255) {
    formats::Image made{side, side, true, {}};
    made.rgba.reserve(std::size_t{side} * side * 4);
    for (std::uint32_t i = 0; i < side * side; ++i) {
        for (const int part : {colour[0], colour[1], colour[2], int{alpha}}) {
            made.rgba.push_back(static_cast<std::byte>(part));
        }
    }
    return made;
}

// At 12 units to a texel and 16,384 units away, a moon texture of this size reaches three eighths
// of the way from the centre of the frame to its edges when it is looked at.
constexpr std::uint32_t moon_size = 1024;
constexpr float moon_half_extent = 0.375F;
// Its texture is seen mirrored left to right.
constexpr Quarters moon_quarters{green, red, black, white};

// A horizontal cloud quad, `size` wide and deep, with its centre that high above the camera.
sky::CloudQuad cloud_over(float size, float height, std::size_t image = 0, std::uint8_t opacity = 255) {
    const float half = size / 2.0F;
    return {{{{-half, height, -half}, {half, height, -half}, {half, height, half}, {-half, height, half}}},
            image,
            opacity};
}

// A cloud's texture seen from below, north at the top: its first row is in the south, and its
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

TEST_CASE("a star is one pixel of the frame, in the colour its brightness and the fog give it") {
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

    SUBCASE("by the stars' intensity, and against the fog of the frame") {
        scene.view.stars = SkyRenderer::Stars{0.5F, {48, 108, 120}, 0.0};
        CHECK(pixel_at(scene.draw(), {40, 20}) == star_colour(200, 0, 0, 0.5F, {48, 108, 120}));
        CHECK(star_colour(200, 0, 0, 0.5F, {48, 108, 120}) != star_colour(200, 0, 0));
    }
    SUBCASE("not when the stars' intensity is zero, nor when the frame has none") {
        scene.view.stars = stars_at(0.0, 0.0F);
        CHECK(painted(scene.draw()).empty());
        scene.view.stars.reset();
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("the stars it is given replace those it had") {
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(10.5F, 50.5F), 90}});
        CHECK(painted(scene.draw()) == std::vector<Pixel>{{10, 50}});
        scene.renderer.set_stars({});
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("wherever the camera looks, a star keeps its direction in the sky") {
        const formats::Vec3 east{1.0F, 0.0F, 0.0F};
        scene.renderer.set_stars(std::vector<sky::Star>{{east, 200}});
        CHECK(painted(scene.draw()).empty());
        // A little to the left of the star and under it, so that it is right of the centre and above it.
        scene.look({1.0F, -0.1F, 0.1F});
        const auto pixels = painted(scene.draw());
        REQUIRE(pixels.size() == 1);
        CHECK(pixels[0][0] > 32);
        CHECK(pixels[0][0] < 40);
        CHECK(pixels[0][1] < 32);
        CHECK(pixels[0][1] > 24);
    }
}

TEST_CASE("the stars behind the camera and those outside the frame's edges are not drawn") {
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

    SUBCASE("for as long as the clock runs, which wraps after its last part") {
        // 2 to the power of 32 parts are 838,860.8 seconds.
        check_at(838860.8 + 0.11, 563);
    }
    SUBCASE("and is clamped between zero and full brightness") {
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

TEST_CASE("a star is one pixel at the frame heights the game was played at, and larger in a taller frame") {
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
    SUBCASE("two pixels wide and high from 1,440 lines, around its position") {
        const VkExtent2D tall_extent{64, 1440};
        SkyScene scene(*graphics, tall_extent);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.7F, 700.7F, tall_extent), 200}});
        scene.view.stars = stars_at(0.0);
        const auto drawn = scene.draw();
        CHECK(painted(drawn) == std::vector<Pixel>{{40, 700}, {41, 700}, {40, 701}, {41, 701}});
        CHECK(pixel_at(drawn, {41, 701}) == star_colour(200, 0, 0));
    }
    SUBCASE("three from 2,160 lines, centred on the pixel it falls in") {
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

TEST_CASE("the moon is a view-plane-aligned quad that shows its texture mirrored left to right") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Textures images;
    images.moon = quarters_of(moon_size);
    scene.renderer.set_textures(images);
    scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
    check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);

    SUBCASE("with the red sky's clouds as with the usual ones") {
        scene.view.red_sky_clouds = true;
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
    }
    SUBCASE("upright for the camera wherever in the sky it is") {
        const glm::vec3 rising = glm::normalize(glm::vec3{1.0F, 0.6F, 0.0F});
        scene.view.moon = rising;
        scene.look(rising);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        scene.look_up();
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
    }
    SUBCASE("off-centre it does not turn to face the camera: it keeps its width and height on the view plane") {
        // Half as far to the right as ahead.
        const glm::vec3 aside = glm::normalize(glm::vec3{0.5F, 0.0F, 1.0F});
        scene.view.moon = aside;
        const auto drawn = scene.draw();
        const float ahead = sky::moon_distance * aside.z;
        const float half = static_cast<float>(moon_size) * sky::moon_units_a_pixel / 2.0F / ahead;
        check_colour(drawn, 0.5F + half - 0.04F, 0.1F, red);
        check_colour(drawn, 0.5F + half + 0.04F, 0.1F, background);
        check_colour(drawn, 0.5F - half + 0.04F, 0.1F, green);
        check_colour(drawn, 0.5F - half - 0.04F, 0.1F, background);
        check_colour(drawn, 0.6F, half - 0.04F, red);
        check_colour(drawn, 0.6F, half + 0.04F, background);
        check_colour(drawn, 0.6F, -half + 0.04F, white);
        check_colour(drawn, 0.6F, -half - 0.04F, background);
    }
    SUBCASE("as large as its texture is, at twelve units to a texel") {
        images.moon = quarters_of(moon_size / 2);
        scene.renderer.set_textures(images);
        check_quarters(scene.draw(), {0.0F, 0.0F}, moon_half_extent, moon_quarters);
    }
    SUBCASE("alpha-blended with the sky behind it by the alpha of its texture") {
        images.moon = quarters_of(moon_size, 128);
        scene.renderer.set_textures(images);
        const auto drawn = scene.draw();
        const float share = 128.0F / 255.0F;
        check_colour(drawn, -0.2F, 0.2F, mixed(green, share));
        check_colour(drawn, 0.2F, 0.2F, mixed(red, share));
        check_colour(drawn, 0.2F, -0.2F, mixed(white, share));
        images.moon = quarters_of(moon_size, 0);
        scene.renderer.set_textures(images);
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("it is never clipped by the far plane") {
        scene.look({0.0F, 0.0F, 1.0F}, {0.0F, 1.0F, 0.0F}, 100.0F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
    }
    SUBCASE("not when the frame has none, nor without a texture for it") {
        scene.view.moon.reset();
        CHECK(painted(scene.draw()).empty());
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        scene.renderer.set_textures({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a cloud is a quad with its texture mapped to its four corners, seen from below") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Textures images;
    images.clouds = {quarters_of(4), square_of(1, {200, 100, 50})};
    images.red_sky_clouds = {square_of(1, {90, 20, 10}), quarters_of(4)};
    scene.renderer.set_textures(images);
    scene.look_up();
    // 1,000 wide and 1,000 above the camera: it reaches halfway to each edge of the frame.
    std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F)};
    scene.view.clouds = clouds;
    check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);

    SUBCASE("each corner at its own position: an edge that is twice as high projects half as far from the centre") {
        clouds[0].corners[2].y = 2000.0F;
        clouds[0].corners[3].y = 2000.0F;
        const auto drawn = scene.draw();
        // The centres of the texture's quarters are 1,750 and 1,250 above the camera.
        check_colour(drawn, 250.0F / 1750.0F, 250.0F / 1750.0F, black);
        check_colour(drawn, -250.0F / 1750.0F, 250.0F / 1750.0F, white);
        check_colour(drawn, 0.2F, -0.2F, green);
        check_colour(drawn, -0.2F, -0.2F, red);
        // Where the cloud is 1,800 above the camera, its edge is 500 of 1,800 from the centre.
        check_colour(drawn, 300.0F / 1800.0F, 300.0F / 1800.0F, black);
        check_colour(drawn, 0.3F, 300.0F / 1800.0F, background);
        check_colour(drawn, 0.0F, 0.3F, background);
        check_colour(drawn, 350.0F / 1150.0F, -350.0F / 1150.0F, green);
        check_colour(drawn, 0.4F, 0.1F, background);
    }
    SUBCASE("with the small texture when it is of the small kind") {
        clouds[0].texture = 1;
        const auto drawn = scene.draw();
        check_colour(drawn, 0.25F, 0.25F, {200, 100, 50});
        check_colour(drawn, -0.25F, -0.25F, {200, 100, 50});
        check_colour(drawn, 0.6F, 0.0F, background);
    }
    SUBCASE("with the red sky's textures under the red sky") {
        scene.view.red_sky_clouds = true;
        check_colour(scene.draw(), 0.25F, 0.25F, {90, 20, 10});
        clouds[0].texture = 1;
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
    }
    SUBCASE("its texture wraps at its edges, where the last row is filtered with the first") {
        // A frame pixel is an eighth of a texel: the centre of the first is half of that past the edge.
        const float of_the_edge = 0.5F + 0.5F / 8.0F;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.25F, 0.49F, mixed(white, of_the_edge, red));
        check_colour(drawn, 0.25F, 0.49F, mixed(black, of_the_edge, green));
    }
    SUBCASE("never clipped by the far plane, nor by the near plane") {
        scene.look({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, 100.0F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
        clouds[0] = cloud_over(0.5F, 0.5F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
    }
    SUBCASE("the textures it is given replace those it had") {
        images.clouds[0] = square_of(2, {10, 200, 30});
        scene.renderer.set_textures(images);
        check_colour(scene.draw(), 0.25F, 0.25F, {10, 200, 30});
        scene.renderer.set_textures({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a cloud is modulated by the day's light, and blended by its opacity") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    SkyRenderer::Textures images;
    images.clouds = {square_of(1, white), square_of(1, {255, 128, 0}, 128)};
    scene.renderer.set_textures(images);
    scene.look_up();
    std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F)};
    scene.view.clouds = clouds;

    SUBCASE("its texture times the light, which is truncated to integers of 255") {
        scene.view.cloud_light = {200.9F, 100.2F, 50.7F};
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 100, 50});
        CHECK(pixel_at(scene.draw(), {32, 32}) == Rgb{200, 100, 50});
    }
    SUBCASE("alpha-blended with the sky behind it by its opacity of 255") {
        scene.view.cloud_light = {200.0F, 100.0F, 50.0F};
        clouds[0].opacity = sky::Clouds::full_opacity;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 48.0F / 255.0F));
        clouds[0].opacity = 7;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 7.0F / 255.0F));
    }
    SUBCASE("and by the alpha of its texture with it") {
        clouds[0].texture = 1;
        clouds[0].opacity = 128;
        const float share = 128.0F / 255.0F * 128.0F / 255.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({255, 128, 0}, share));
    }
    SUBCASE("the moon is not modulated by that light") {
        images.moon = square_of(moon_size, {250, 240, 230});
        scene.renderer.set_textures(images);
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
    SkyRenderer::Textures images;
    images.moon = square_of(moon_size, {250, 240, 230});
    images.clouds = {square_of(1, red), square_of(1, green)};
    scene.renderer.set_textures(images);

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

TEST_CASE("the sky writes no depth: what is drawn after it is in front of it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_it();
    SkyRenderer sky_renderer(*graphics, scene.target.render_pass());
    SkyRenderer::Textures images;
    images.moon = square_of(moon_size, {250, 240, 230});
    images.clouds = {square_of(1, {90, 90, 90}), square_of(1, {90, 90, 90})};
    sky_renderer.set_textures(images);

    SkyRenderer::View view;
    view.view_projection = scene.view_projection;
    view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
    // A cloud quad perpendicular to the view axis, nearer than the sprite.
    const std::vector<sky::CloudQuad> clouds{
        {{{{-300.0F, 300.0F, 500.0F}, {300.0F, 300.0F, 500.0F}, {300.0F, -300.0F, 500.0F}, {-300.0F, -300.0F, 500.0F}}},
         0,
         255}};
    view.clouds = clouds;

    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            sky_renderer.draw(commands, extent, view);
            scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, 0.25F, 0.25F, green);
    check_colour(drawn, -0.25F, -0.25F, white);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.55F, 0.55F, {90, 90, 90});
    check_colour(drawn, 0.7F, 0.0F, background);

    SUBCASE("nor does it test depth: drawn last, it is over what is right in front of the camera") {
        scene.look_at_it(0.0F, 0.0F, 1.5);
        view.view_projection = scene.view_projection;
        const auto alone = scene.draw();
        const auto over = scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
                sky_renderer.draw(commands, extent, view);
            },
            blue);
        // The sprite fills the view, and the cloud lies over the centre of it.
        for (const float side : {-0.8F, 0.8F}) {
            CHECK(colour_at(alone, side, side) != background);
            CHECK(colour_at(over, side, side) == colour_at(alone, side, side));
        }
        check_colour(over, 0.25F, 0.25F, {90, 90, 90});
        check_colour(over, -0.25F, -0.25F, {90, 90, 90});
    }
}

namespace {

// A wall that faces the viewer from the north, `distance` away: a quad of that half size with
// its texture upright, wound clockwise for the viewer.
sky::Dome wall_in_the_north(float half, float distance, const formats::Vec3& normal = {0.0F, 0.0F, -1.0F}) {
    sky::Dome dome;
    dome.vertices = {
        {{-half, -half, distance}, normal, {0.0F, 1.0F}},
        {{-half, half, distance}, normal, {0.0F, 0.0F}},
        {{half, half, distance}, normal, {1.0F, 0.0F}},
        {{half, -half, distance}, normal, {1.0F, 1.0F}},
    };
    dome.indices = {0, 1, 2, 0, 2, 3};
    dome.parts = {{0, 6, 0}};
    return dome;
}

// As far as the frame of a `SkyScene` reaches at that distance.
sky::Dome wall_over_the_frame(const formats::Vec3& normal = {0.0F, 0.0F, -1.0F}) {
    return wall_in_the_north(2000.0F, 1000.0F, normal);
}

terrain::Sunlight light_at_the_viewer(const level::Colour& colour, float range = 1.0e9F) {
    terrain::Sunlight light;
    light.range = range;
    light.colour = colour;
    return light;
}

// From so far behind the viewer that every point of a wall in the north takes all of it.
terrain::Sunlight even_light(const level::Colour& colour = {1.0F, 1.0F, 1.0F}) {
    terrain::Sunlight light;
    light.position = {0.0F, 0.0F, -1.0e7F};
    light.range = 1.0e10F;
    light.colour = colour;
    return light;
}

std::vector<model::Texture> textures_of(std::initializer_list<formats::Image> images) {
    std::vector<model::Texture> textures;
    for (const auto& image : images) {
        textures.push_back(texture("sky", 0, image));
    }
    return textures;
}

} // namespace

TEST_CASE("a model of the sky is drawn around the viewer with its texture, behind the rest of the sky") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto wall = wall_in_the_north(500.0F, 1000.0F);
    const auto textures = textures_of({quarters_of(4)});
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    scene.view.domes = domes;

    check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);

    SUBCASE("a star, the moon and a cloud are over it") {
        const auto sky_textures = textures_of({square_of(1, {60, 70, 80})});
        const auto whole = wall_over_the_frame();
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&whole, sky_textures}});
        SkyRenderer::Textures images;
        images.moon = square_of(moon_size, {250, 240, 230});
        images.clouds = {square_of(1, red), square_of(1, green)};
        scene.renderer.set_textures(images);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(4.5F, 4.5F), 255}});
        scene.view.stars = stars_at(0.0);
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        const std::vector<sky::CloudQuad> clouds{
            {{{{500.0F, 900.0F, 1000.0F}, {900.0F, 900.0F, 1000.0F}, {900.0F, 500.0F, 1000.0F}, {500.0F, 500.0F, 1000.0F}}},
             0,
             255}};
        scene.view.clouds = clouds;
        const auto drawn = scene.draw();
        CHECK(pixel_at(drawn, {4, 4}) == star_colour(255, 0, 0));
        check_colour(drawn, 0.0F, 0.0F, {250, 240, 230});
        check_colour(drawn, 0.7F, 0.7F, red);
        check_colour(drawn, -0.7F, -0.7F, {60, 70, 80});
        CHECK(painted(drawn).size() == std::size_t{frame_size.width} * frame_size.height);
    }

    SUBCASE("without a model for the view, or without the model that the view names, the rest is drawn alone") {
        scene.view.domes = {};
        CHECK(painted(scene.draw()).empty());
        const std::vector<SkyRenderer::Dome> missing{{1, 1.0F, even_light()}};
        scene.view.domes = missing;
        CHECK(painted(scene.draw()).empty());
        scene.view.domes = domes;
        scene.renderer.set_domes({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a model of the sky is lit by one light at the viewer: by the distance to it and the angle to the normal") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto textures = textures_of({square_of(1, white)});
    constexpr level::Colour colour{0.8F, 0.4F, 0.2F};
    const auto draw = [&](const sky::Dome& dome, const terrain::Sunlight& light) {
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&dome, textures}});
        const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, light}};
        scene.view.domes = domes;
        return scene.draw();
    };

    SUBCASE("a face that looks at the light, well within its range, takes all of it") {
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour)), 0.0F, 0.0F, {204, 102, 51});
    }
    SUBCASE("the light fades linearly to nothing at its range") {
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 4000.0F)), 0.0F, 0.0F, {153, 77, 38});
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 1250.0F)), 0.0F, 0.0F, {41, 20, 10});
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 900.0F)), 0.0F, 0.0F, black);
    }
    SUBCASE("it is scaled by the cosine of the angle between the normal and the way to the light") {
        check_colour(draw(wall_over_the_frame({0.0F, 0.6F, -0.8F}), light_at_the_viewer(colour)), 0.0F, 0.0F,
                     {163, 82, 41});
        // The normal of a model's vertex need not be of unit length.
        check_colour(draw(wall_over_the_frame({0.0F, 6.0F, -8.0F}), light_at_the_viewer(colour)), 0.0F, 0.0F,
                     {163, 82, 41});
    }
    SUBCASE("a face that looks away from the light is black") {
        check_colour(draw(wall_over_the_frame({0.0F, 0.0F, 1.0F}), light_at_the_viewer(colour)), 0.0F, 0.0F, black);
    }
    SUBCASE("away from the centre the wall is farther and at an angle") {
        // Through the centre of that pixel the wall is 1125 units away, at 27 degrees.
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 4000.0F)), 0.5F, 0.0F, {130, 65, 33});
    }
    SUBCASE("what the light brings is capped at full before the angle is counted") {
        // Half of it, and a little more where the centre of that pixel is, just below the view axis.
        const auto drawn = draw(wall_over_the_frame({0.0F, 0.866025F, -0.5F}), light_at_the_viewer({2.0F, 4.0F, 1.0F}));
        check_colour(drawn, 0.0F, 0.0F, {131, 131, 131});
    }
    SUBCASE("it is modulated by the texture") {
        const auto tinted = textures_of({square_of(1, {100, 200, 50})});
        const auto whole = wall_over_the_frame();
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&whole, tinted}});
        const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, light_at_the_viewer(colour)}};
        scene.view.domes = domes;
        check_colour(scene.draw(), 0.0F, 0.0F, {80, 80, 10});
    }
}

TEST_CASE("a model of the sky shows the faces that are wound clockwise for the viewer, and not their backs") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto textures = textures_of({square_of(1, white)});
    auto wall = wall_over_the_frame();
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    scene.view.domes = domes;

    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    CHECK(painted(scene.draw()).size() == std::size_t{frame_size.width} * frame_size.height);

    wall.indices = {2, 1, 0, 3, 2, 0};
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    CHECK(painted(scene.draw()).empty());
}

TEST_CASE("the models of the sky are drawn in their order, each blended by its opacity over what is behind it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto wall = wall_over_the_frame();
    const auto in_place = textures_of({square_of(1, {200, 100, 50})});
    const auto incoming = textures_of({square_of(1, {0, 200, 100})});
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, in_place}, {&wall, incoming}});
    std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}, {1, 0.25F, even_light()}};
    scene.view.domes = domes;

    check_colour(scene.draw(), 0.0F, 0.0F, mixed({0, 200, 100}, 0.25F, {200, 100, 50}));

    SUBCASE("more of it the further its fade has gone") {
        domes[1].opacity = 0.75F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({0, 200, 100}, 0.75F, {200, 100, 50}));
    }
    SUBCASE("one without opacity is not drawn, and one of more than all of it is opaque") {
        domes[1].opacity = 0.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 100, 50});
        domes[1].opacity = 3.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {0, 200, 100});
    }
    SUBCASE("each by its own light") {
        domes[0].light = even_light({0.5F, 0.5F, 0.5F});
        domes[1].opacity = 0.5F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({0, 200, 100}, 0.5F, {100, 50, 25}));
    }
    SUBCASE("the first over the clear colour") {
        domes[0].opacity = 0.5F;
        domes.pop_back();
        scene.view.domes = domes;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 0.5F));
    }
}

TEST_CASE("a model of the sky is clipped neither by the far plane nor by the near one") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto textures = textures_of({square_of(1, {60, 70, 80})});
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    scene.view.domes = domes;
    const auto fills_the_frame = [&](const sky::Dome& dome) {
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&dome, textures}});
        const auto drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, {60, 70, 80});
        return painted(drawn).size() == std::size_t{frame_size.width} * frame_size.height;
    };

    // The scene's planes are 1 and 100,000 units away.
    CHECK(fills_the_frame(wall_in_the_north(1.0e7F, 5.0e6F)));
    CHECK(fills_the_frame(wall_in_the_north(1.0F, 0.5F)));
}

TEST_CASE("a model of the sky is around the viewer, which lights it, wherever the camera is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto wall = wall_in_the_north(250.0F, 1000.0F);
    const auto textures = textures_of({square_of(1, white)});
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    // Half of it reaches the middle of the wall.
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, light_at_the_viewer({0.8F, 0.4F, 0.2F}, 2000.0F)}};
    scene.view.domes = domes;

    check_colour(scene.draw(), 0.0F, 0.0F, {102, 51, 26});

    // The viewer is 500 units to the right of the camera and 250 above it.
    scene.view.viewer = {500.0F, 250.0F, 0.0F};
    const auto drawn = scene.draw();
    check_colour(drawn, 0.5F, 0.25F, {102, 51, 26});
    check_colour(drawn, 0.0F, 0.0F, background);
    check_colour(drawn, 0.2F, 0.25F, background);
    check_colour(drawn, 0.8F, 0.25F, background);
}

TEST_CASE("each part of a model of the sky has its texture, and a part without one is drawn white") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    // Two walls side by side, each half of the frame.
    sky::Dome walls;
    const formats::Vec3 normal{0.0F, 0.0F, -1.0F};
    for (const float left : {-2000.0F, 0.0F}) {
        const auto first = static_cast<std::uint32_t>(walls.vertices.size());
        walls.vertices.push_back({{left, -2000.0F, 1000.0F}, normal, {0.0F, 1.0F}});
        walls.vertices.push_back({{left, 2000.0F, 1000.0F}, normal, {0.0F, 0.0F}});
        walls.vertices.push_back({{left + 2000.0F, 2000.0F, 1000.0F}, normal, {1.0F, 0.0F}});
        walls.vertices.push_back({{left + 2000.0F, -2000.0F, 1000.0F}, normal, {1.0F, 1.0F}});
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            walls.indices.push_back(first + corner);
        }
    }
    auto textures = textures_of({square_of(1, red), square_of(1, green)});
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light({0.5F, 0.5F, 0.5F})}};
    scene.view.domes = domes;
    const auto draw = [&] {
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&walls, textures}});
        return scene.draw();
    };

    walls.parts = {{0, 6, 1}, {6, 6, 0}};
    auto drawn = draw();
    check_colour(drawn, -0.5F, 0.0F, {0, 128, 0});
    check_colour(drawn, 0.5F, 0.0F, {128, 0, 0});

    SUBCASE("white, in the light, without a texture") {
        walls.parts = {{0, 6, std::nullopt}, {6, 6, 0}};
        drawn = draw();
        check_colour(drawn, -0.5F, 0.0F, {128, 128, 128});
        check_colour(drawn, 0.5F, 0.0F, {128, 0, 0});
    }
    SUBCASE("and with a texture that the file does not have, or that has no pixels") {
        walls.parts = {{0, 6, 7}, {6, 6, 1}};
        textures[1].image = {};
        drawn = draw();
        check_colour(drawn, -0.5F, 0.0F, {128, 128, 128});
        check_colour(drawn, 0.5F, 0.0F, {128, 128, 128});
    }
    SUBCASE("a model without triangles draws nothing") {
        const sky::Dome empty;
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&empty, textures}});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a model of the sky writes no depth either") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_it();
    SkyRenderer sky_renderer(*graphics, scene.target.render_pass());
    // Nearer than the sprite.
    const auto wall = wall_in_the_north(1.0e4F, 100.0F);
    const auto textures = textures_of({square_of(1, {60, 70, 80})});
    sky_renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    SkyRenderer::View view;
    view.view_projection = scene.view_projection;
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    view.domes = domes;

    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            sky_renderer.draw(commands, extent, view);
            scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.7F, 0.0F, {60, 70, 80});
}

namespace {

// A camera at the origin with a 90-degree field of view: what is `deep` ahead of it shows `deep`
// to each side of the centre.
struct BillboardScene {
    explicit BillboardScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        look();
    }
    ~BillboardScene() { CHECK(device_.validation_messages() == 0); }

    // Yawed from world +z towards +x.
    void look(float turned = 0.0F) {
        const glm::vec3 ahead{std::sin(turned), 0.0F, std::cos(turned)};
        view.view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                               glm::lookAtLH(glm::vec3(0.0F), ahead, glm::vec3(0.0F, 1.0F, 0.0F));
    }

    formats::Image draw(const std::vector<effects::Billboard>& billboards, const render::Colour& over = blue,
                        const std::vector<effects::Lightning>& lightning = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view, billboards, lightning);
            },
            over);
    }

    render::OffscreenTarget target;
    render::BillboardRenderer renderer;
    render::BillboardRenderer::View view;

private:
    const render::Device& device_;
};

formats::Image tinted(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t alpha) {
    formats::Image made{4, 4, true, {}};
    for (int i = 0; i < 16; ++i) {
        made.rgba.insert(made.rgba.end(), {std::byte{r}, std::byte{g}, std::byte{b}, std::byte{alpha}});
    }
    return made;
}

effects::Billboard billboard(const formats::Vec3& centre, float half_width, float half_height, std::uint16_t texture,
                             effects::Blend blend = effects::Blend::Alpha, float opacity = 1.0F) {
    return {centre, half_width, half_height, texture, 0, opacity, blend, false};
}

} // namespace

TEST_CASE("a billboard is a quad on the view plane, of its half extents at its depth, with a frame of its texture") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(7, std::vector{quarters_of(32), plain(32, 200, 100, 50)});
    CHECK(scene.renderer.has_texture(7));
    CHECK(!scene.renderer.has_texture(8));

    auto upright = billboard({-400.0F, 300.0F, 1000.0F}, 200.0F, 400.0F, 7);
    auto second_frame = upright;
    second_frame.frame = 1;
    check_corners(scene.draw({second_frame}), {{{-0.6F, 0.7F}, {-0.2F, 0.7F}, {-0.6F, -0.1F}, {-0.2F, -0.1F}}}, paint);
    const auto drawn = scene.draw({upright});
    CHECK(scene.renderer.drawn() == 1);
    check_colour(drawn, -0.5F, 0.5F, red);
    check_colour(drawn, -0.3F, 0.5F, green);
    check_colour(drawn, -0.5F, 0.1F, white);
    check_colour(drawn, -0.3F, 0.1F, black);

    SUBCASE("it faces the view plane wherever the camera looks, not the camera") {
        // 30 degrees: the billboard is as far ahead of the camera and 300 to the right of its axis.
        scene.look(glm::pi<float>() / 6.0F);
        const float cosine = std::cos(glm::pi<float>() / 6.0F);
        const float sine = 0.5F;
        const formats::Vec3 centre{300.0F * cosine + 1000.0F * sine, 0.0F, -300.0F * sine + 1000.0F * cosine};
        second_frame.centre = centre;
        second_frame.half_height = 200.0F;
        const auto turned = scene.draw({second_frame});
        check_corners(turned, {{{0.1F, 0.2F}, {0.5F, 0.2F}, {0.1F, -0.2F}, {0.5F, -0.2F}}}, paint);
    }
    SUBCASE("in the units of the view, by the length it is given for a world unit") {
        scene.view.world_unit = 1.0F / 16.0F;
        scene.view.camera_position = {100.0, 0.0, 0.0};
        // In level units: 1000 ahead and 200 to the right of a camera that is 100 to the right.
        const auto scaled = scene.draw({billboard({4800.0F, 0.0F, 16000.0F}, 3200.0F, 3200.0F, 7)});
        check_colour(scaled, 0.1F, 0.1F, red);
        check_colour(scaled, 0.3F, -0.1F, black);
        check_colour(scaled, -0.05F, 0.0F, background);
        check_colour(scaled, 0.45F, 0.0F, background);
    }
    SUBCASE("one of a texture not set or of a frame its texture lacks is left out") {
        auto third_frame = billboard({0.0F, 0.0F, 1000.0F}, 500.0F, 500.0F, 7);
        third_frame.frame = 2;
        const auto without =
            scene.draw({third_frame, billboard({0.0F, 0.0F, 1000.0F}, 500.0F, 500.0F, 8)});
        CHECK(scene.renderer.drawn() == 0);
        check_colour(without, 0.0F, 0.0F, background);
        check_colour(scene.draw({}), 0.0F, 0.0F, background);
    }
    SUBCASE("a texture is set once, with frames of one size") {
        CHECK_THROWS_AS(scene.renderer.set_texture(7, std::vector{plain(4, 1, 2, 3)}), render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_texture(9, std::vector{plain(4, 1, 2, 3), plain(8, 1, 2, 3)}),
                        render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_texture(9, std::vector<formats::Image>{}), render::RenderError);
        CHECK(!scene.renderer.has_texture(9));
    }
}

TEST_CASE("a billboard given two axes lies along them, each corner at its own depth, and texture 0 is its colour") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(7, std::vector{quarters_of(32)});
    // On the ground 500 under the camera, from 500 to 1,500 ahead: its far edge is a third as wide in the view.
    auto flat = billboard({0.0F, -500.0F, 1000.0F}, 500.0F, 500.0F, 0);
    flat.colour = {1.0F, 0.0F, 0.0F};
    flat.across = {1.0F, 0.0F, 0.0F};
    flat.up = {0.0F, 0.0F, 1.0F};
    auto drawn = scene.draw({flat});
    CHECK(scene.renderer.drawn() == 1);
    check_colour(drawn, 0.0F, -0.5F, red);
    check_colour(drawn, 0.4F, -0.5F, red);
    check_colour(drawn, -0.4F, -0.5F, red);
    check_colour(drawn, 0.6F, -0.5F, background);
    check_colour(drawn, 0.25F, -0.4F, red);
    check_colour(drawn, 0.45F, -0.4F, background);
    check_colour(drawn, 0.0F, -0.3F, background);
    check_colour(drawn, 0.0F, 0.0F, background);

    SUBCASE("the top of its texture is where its second axis points, the left where its first comes from") {
        flat.texture = 7;
        flat.colour = {1.0F, 1.0F, 1.0F};
        drawn = scene.draw({flat});
        check_colour(drawn, -0.2F, -0.4F, red);
        check_colour(drawn, 0.2F, -0.4F, green);
        check_colour(drawn, -0.2F, -0.7F, white);
        check_colour(drawn, 0.2F, -0.7F, black);
    }
    SUBCASE("one whose centre is beside or behind the camera is drawn where it is in view") {
        flat.centre = {0.0F, -500.0F, 0.0F};
        flat.half_width = 2000.0F;
        flat.half_height = 2000.0F;
        drawn = scene.draw({flat});
        CHECK(scene.renderer.drawn() == 1);
        check_colour(drawn, 0.0F, -0.5F, red);
        check_colour(drawn, 0.9F, -0.5F, red);
        check_colour(drawn, 0.0F, -0.2F, background);
    }
}

TEST_CASE("a billboard is blended over what is drawn already: by its alpha, added to it, or multiplied with it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(1, std::vector{tinted(200, 100, 50, 128)});
    scene.renderer.set_texture(2, std::vector{tinted(255, 255, 255, 0)});
    const render::Colour grey{0.4F, 0.4F, 0.4F, 1.0F};
    const formats::Vec3 left{-500.0F, 0.0F, 1000.0F};
    const formats::Vec3 middle{0.0F, 0.0F, 1000.0F};
    const formats::Vec3 right{500.0F, 0.0F, 1000.0F};
    using effects::Blend;

    const auto drawn = scene.draw({billboard(left, 200.0F, 200.0F, 1, Blend::Alpha),
                                   billboard(middle, 200.0F, 200.0F, 1, Blend::Additive),
                                   billboard(right, 200.0F, 200.0F, 1, Blend::Multiply)},
                                  grey);
    CHECK(scene.renderer.drawn() == 3);
    // 102 of 255 behind, and an alpha of 128 of 255.
    check_colour(drawn, -0.5F, 0.0F, {151, 101, 76});
    check_colour(drawn, 0.0F, 0.0F, {202, 152, 127});
    // The colour times what is behind it, and what is behind it times what the alpha leaves.
    check_colour(drawn, 0.5F, 0.0F, {131, 91, 71});
    check_colour(drawn, 0.25F, 0.0F, {102, 102, 102});

    SUBCASE("its opacity scales the alpha of its texture") {
        const auto fainter = scene.draw({billboard(left, 200.0F, 200.0F, 1, Blend::Alpha, 0.5F),
                                         billboard(middle, 200.0F, 200.0F, 1, Blend::Additive, 0.5F)},
                                        grey);
        check_colour(fainter, -0.5F, 0.0F, {127, 102, 89});
        check_colour(fainter, 0.0F, 0.0F, {152, 127, 115});
    }
    SUBCASE("its colour multiplies the colour of its texture") {
        auto lit = billboard(left, 200.0F, 200.0F, 1, Blend::Alpha);
        lit.colour = {0.5F, 1.0F, 0.0F};
        check_colour(scene.draw({lit}, grey), -0.5F, 0.0F, {101, 101, 51});
    }
    SUBCASE("a pixel whose alpha rounds to nothing is not drawn at all") {
        // Multiplied in, it would double what is behind it.
        const auto unseen = scene.draw({billboard(middle, 200.0F, 200.0F, 2, Blend::Multiply),
                                        billboard(left, 200.0F, 200.0F, 1, Blend::Multiply, 0.003F)},
                                       grey);
        check_colour(unseen, 0.0F, 0.0F, {102, 102, 102});
        check_colour(unseen, -0.5F, 0.0F, {102, 102, 102});
    }
    SUBCASE("billboards are drawn in the order given, whichever is nearer, since none writes its depth") {
        scene.renderer.set_texture(3, std::vector{plain(4, 0, 255, 0)});
        scene.renderer.set_texture(4, std::vector{plain(4, 255, 0, 0)});
        const auto near_one = billboard({0.0F, 0.0F, 500.0F}, 100.0F, 100.0F, 3);
        const auto far_one = billboard(middle, 200.0F, 200.0F, 4);
        check_colour(scene.draw({near_one, far_one}), 0.0F, 0.0F, red);
        check_colour(scene.draw({far_one, near_one}), 0.0F, 0.0F, green);
    }
}

TEST_CASE("a billboard is drawn between 256 and 49,152 world units ahead, and a particle fades out over the last "
          "fifth") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(1, std::vector{plain(4, 255, 255, 255)});
    const auto ahead = [](float depth, bool particle = false) {
        auto made = billboard({0.0F, 0.0F, depth}, depth * 0.5F, depth * 0.5F, 1);
        made.fades_far_away = particle;
        return made;
    };
    check_colour(scene.draw({ahead(255.0F)}), 0.0F, 0.0F, background);
    CHECK(scene.renderer.drawn() == 0);
    check_colour(scene.draw({ahead(257.0F)}), 0.0F, 0.0F, white);
    check_colour(scene.draw({ahead(49000.0F)}), 0.0F, 0.0F, white);
    check_colour(scene.draw({ahead(49300.0F)}), 0.0F, 0.0F, background);
    // Behind the camera.
    check_colour(scene.draw({ahead(-1000.0F)}), 0.0F, 0.0F, background);

    check_colour(scene.draw({ahead(39000.0F, true)}), 0.0F, 0.0F, white);
    // Half way through the last fifth.
    check_colour(scene.draw({ahead(0.9F * 49152.0F, true)}), 0.0F, 0.0F, {127, 127, 255});
    check_colour(scene.draw({ahead(49100.0F, true)}), 0.0F, 0.0F, background);

    SUBCASE("the depths are in world units whatever the units of the view") {
        scene.view.world_unit = 1.0F / 16.0F;
        check_colour(scene.draw({ahead(255.0F)}), 0.0F, 0.0F, background);
        check_colour(scene.draw({ahead(300.0F)}), 0.0F, 0.0F, white);
        check_colour(scene.draw({ahead(49300.0F)}), 0.0F, 0.0F, background);
    }
}

namespace {

// The texture of lightning, each half of one alpha, and nothing over the right half when it has a gap.
formats::Image lightning_halves(std::uint8_t core, std::uint8_t glow, bool gap = false) {
    constexpr int side = 64;
    formats::Image made{side, side, true, {}};
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const auto alpha = gap && x >= side / 2 ? std::uint8_t{0} : y < side / 2 ? core : glow;
            made.rgba.insert(made.rgba.end(), {std::byte{255}, std::byte{255}, std::byte{255}, std::byte{alpha}});
        }
    }
    return made;
}

// Straight across the view from 0.8 to the left of its centre to 0.8 to the right, red at its
// start and with a glow that is blue at its end. The texture covers it once.
effects::Lightning straight_bolt() {
    const formats::Vec3 way{1600.0F, 0.0F, 0.0F};
    return {{-800.0F, 0.0F, 1000.0F}, {800.0F, 0.0F, 1000.0F}, way, way, 1600.0F, 0.0F, 1.0F, {1.0F, 0.0F, 0.0F},
            {0.0F, 0.0F, 1.0F}};
}

constexpr render::Colour unlit{0.0F, 0.0F, 0.0F, 1.0F};

} // namespace

TEST_CASE("lightning is a strip along its curve that adds the core and the glow of its texture to what is there") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    auto bolt = straight_bolt();

    SUBCASE("its glow goes from one colour to the other and to half its opacity, and its width varies") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(0, 255)});
        // The same in level units.
        for (const float unit : {1.0F, 1.0F / 16.0F}) {
            CAPTURE(unit);
            scene.view.world_unit = unit;
            const auto drawn = scene.draw({}, unlit, {bolt});
            // At a fifth of its length, half a pixel past its middle and at four fifths.
            check_colour(drawn, -0.48F, 0.0F, {184, 0, 46});
            check_colour(drawn, 0.0F, 0.0F, {93, 0, 97});
            check_colour(drawn, 0.48F, 0.0F, {31, 0, 123});
            for (const float side : {-1.0F, 1.0F}) {
                check_colour(drawn, -0.48F, side * 0.2F, {184, 0, 46});
                check_colour(drawn, -0.48F, side * 0.32F, black);
                check_colour(drawn, 0.0F, side * 0.14F, {93, 0, 97});
                check_colour(drawn, 0.0F, side * 0.25F, black);
                check_colour(drawn, 0.48F, side * 0.45F, {31, 0, 123});
                check_colour(drawn, 0.48F, side * 0.65F, black);
            }
            check_colour(drawn, -0.85F, 0.0F, black);
            check_colour(drawn, 0.85F, 0.0F, black);
        }
        CHECK(scene.renderer.drawn() == 0);
        // Added to what is there, by its opacity.
        bolt.opacity = 0.5F;
        check_colour(scene.draw({}, {0.0F, 1.0F, 0.0F, 1.0F}, {bolt}), 0.0F, 0.0F, {48, 255, 48});
        // The billboards are drawn over it.
        scene.renderer.set_texture(7, std::vector{plain(4, 200, 100, 50)});
        check_colour(scene.draw({billboard({0.0F, 0.0F, 2000.0F}, 100.0F, 100.0F, 7)}, unlit, {bolt}), 0.0F, 0.0F,
                     paint);
    }
    SUBCASE("its core is as white as its texture is opaque, and one colour from end to end") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(128, 0)});
        const auto drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, -0.48F, 0.0F, {128, 64, 64});
        check_colour(drawn, 0.48F, 0.0F, {128, 64, 64});
    }
    SUBCASE("a pixel of an alpha below 25 of 255 is left out") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(40, 0)});
        check_colour(scene.draw({}, unlit, {bolt}), 0.0F, 0.0F, {40, 6, 6});
        bolt.opacity = 0.5F;
        check_colour(scene.draw({}, unlit, {bolt}), 0.0F, 0.0F, black);
    }
    SUBCASE("its texture repeats along it, from where it is said to start") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(255, 0, true)});
        bolt.texture_length = 800.0F;
        auto drawn = scene.draw({}, unlit, {bolt});
        const auto check_quarters = [&](const std::array<Rgb, 4>& expected) {
            for (std::size_t i = 0; i < expected.size(); ++i) {
                check_colour(drawn, -0.6F + 0.4F * static_cast<float>(i), 0.0F, expected[i]);
            }
        };
        check_quarters({white, black, white, black});
        // The same in level units.
        scene.view.world_unit = 1.0F / 16.0F;
        bolt.texture_start = -2.5F;
        drawn = scene.draw({}, unlit, {bolt});
        check_quarters({black, white, black, white});
    }
    SUBCASE("the top of its texture is up when it runs from left to right, and down when it runs back") {
        auto texture = lightning_halves(255, 0);
        // Nothing in the lower half of the core.
        for (std::size_t texel = 64 * 16; texel < 64 * 32; ++texel) {
            texture.rgba[texel * 4 + 3] = std::byte{0};
        }
        scene.renderer.set_texture(effects::lightning_texture, std::vector{texture});
        auto drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, 0.0F, 0.1F, white);
        check_colour(drawn, 0.0F, -0.1F, black);
        std::swap(bolt.start, bolt.end);
        bolt.start_tangent.x = bolt.end_tangent.x = -1600.0F;
        drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, 0.0F, 0.1F, black);
        check_colour(drawn, 0.0F, -0.1F, white);
    }
    SUBCASE("it bends along its tangents") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(255, 0)});
        bolt.start_tangent.y = 4000.0F;
        auto drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, -0.48F, 0.5F, white);
        check_colour(drawn, -0.48F, 0.0F, black);
        bolt.start_tangent.y = 0.0F;
        bolt.end_tangent.y = 4000.0F;
        drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, 0.48F, -0.5F, white);
        check_colour(drawn, 0.48F, 0.3F, black);
    }
    SUBCASE("without its texture nothing is drawn, nor of one that is a point or runs straight at the camera") {
        check_colour(scene.draw({}, unlit, {bolt}), 0.0F, 0.0F, black);
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(255, 255)});
        auto point = bolt;
        point.end = point.start;
        point.start_tangent = {};
        point.end_tangent = {};
        auto ahead = bolt;
        ahead.start = {0.0F, 0.0F, 1000.0F};
        ahead.end = {0.0F, 0.0F, 3000.0F};
        ahead.start_tangent = {0.0F, 0.0F, 2000.0F};
        ahead.end_tangent = ahead.start_tangent;
        const auto drawn = scene.draw({}, unlit, {point, ahead});
        check_colour(drawn, 0.0F, 0.0F, black);
        check_colour(drawn, -0.8F, 0.0F, black);
    }
}

TEST_CASE("a billboard is hidden by what is nearer in the depth buffer") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_it();
    render::BillboardRenderer billboards(*graphics, scene.target.render_pass());
    billboards.set_texture(1, std::vector{plain(4, 200, 100, 50)});
    // One behind the sprite and wider than it, one before its top right quarter.
    const formats::Vec3 behind{scene.centre.x, scene.centre.y, scene.centre.z + 500.0F};
    const formats::Vec3 before{scene.centre.x + 125.0F, scene.centre.y + 125.0F, scene.centre.z - 500.0F};
    const std::vector<effects::Billboard> both{billboard(behind, 1200.0F, 600.0F, 1),
                                               billboard(before, 50.0F, 50.0F, 1)};
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
            billboards.draw(commands, extent, {scene.view_projection, scene.camera_position, 1.0F}, both);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, -0.25F, -0.25F, white);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.25F, 0.25F, paint);
    check_colour(drawn, 0.65F, 0.0F, paint);
    check_colour(drawn, -0.65F, 0.0F, paint);
    CHECK(graphics->validation_messages() == 0);
}
