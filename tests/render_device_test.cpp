#include "drawing.h"
#include "render_scenes.h"

#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/model_renderer.h"
#include "engine/render/culling.h"
#include "engine/render/targets.h"
#include "engine/render/texture_upload.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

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

} // namespace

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
    CHECK(nearest.z / nearest.w == doctest::Approx(1.0F));
    CHECK(farthest.z / farthest.w == doctest::Approx(0.0F));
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

TEST_CASE("a target that stores blue before red, as a window does, is read back with red first") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    render::OffscreenTarget target(*graphics, {4, 4}, VK_FORMAT_B8G8R8A8_UNORM);
    const auto orange = target.render([](VkCommandBuffer, VkExtent2D) {}, {1.0F, 0.5F, 0.0F, 1.0F});
    REQUIRE(orange.rgba.size() == 4 * 4 * 4);
    CHECK(orange.rgba[0] == std::byte{255});
    CHECK(orange.rgba[2] == std::byte{0});
    CHECK(graphics->validation_messages() == 0);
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
        constexpr std::uint32_t count_each = 100;
        constexpr VkDeviceSize bytes = 4096;
        std::vector<render::Buffer> buffers;
        std::vector<render::Image> images;
        for (std::uint32_t i = 0; i < count_each; ++i) {
            buffers.emplace_back(*graphics, bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            buffers.emplace_back(*graphics, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 render::Buffer::Memory::device_local);
            images.emplace_back(*graphics, VkExtent2D{16, 16}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT);
        }
        const auto held = graphics->memory_use();
        CHECK(held.allocation_count == before.allocation_count + 3 * count_each);
        // At most one more for each of the three memory types requested.
        CHECK(held.blocks <= before.blocks + 3);
        CHECK(held.allocation_bytes >= before.allocation_bytes + 2 * count_each * bytes);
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
