#pragma once

#include "engine/formats/picture.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/sky/sky.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace odl::render {

// Neither tests depth nor writes it: to be drawn before everything else of a frame
// (docs/systems/sky-drawing.md).
class SkyRenderer {
public:
    SkyRenderer(const Device& device, VkRenderPass render_pass);
    ~SkyRenderer();
    SkyRenderer(const SkyRenderer&) = delete;
    SkyRenderer& operator=(const SkyRenderer&) = delete;

    void set_stars(std::span<const sky::Star> stars);

    // A picture without pixels shows nothing.
    struct Pictures {
        formats::Picture moon;
        // The large one and the small one.
        std::array<formats::Picture, 2> clouds;
        std::array<formats::Picture, 2> red_sky_clouds;
    };
    // Waits until the device has done with the pictures it had.
    void set_pictures(const Pictures& pictures);

    struct Stars {
        // As `sky::star_strength` gives it.
        float strength = 0;
        // Of 255.
        std::array<std::uint8_t, 3> fog{};
        // What the twinkling goes by.
        double seconds = 0;
    };
    struct View {
        // From places counted from the eye.
        glm::mat4 eye_to_clip{1.0F};
        std::optional<Stars> stars;
        // From the eye, one unit long.
        std::optional<glm::vec3> moon;
        // In the order they are to be drawn.
        std::span<const sky::CloudQuad> clouds;
        // Of 255.
        std::array<float, 3> cloud_light{255.0F, 255.0F, 255.0F};
        bool red_sky_clouds = false;
    };
    // To be called inside the render pass, once for a frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);

    // In pixels, in a picture of that many lines: the game's one pixel below 1,440 lines.
    static std::uint32_t star_size(std::uint32_t height);

private:
    void destroy();
    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    VkDescriptorSet make_set(const std::array<VkImageView, 3>& views);

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout star_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout picture_layout_ = VK_NULL_HANDLE;
    VkPipeline star_pipeline_ = VK_NULL_HANDLE;
    VkPipeline picture_pipeline_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    Buffer stars_;
    std::uint32_t star_count_ = 0;
    // Of the moon and the clouds of the frame in hand.
    Buffer corners_;
    Image moon_;
    std::array<Image, 2> clouds_;
    std::array<Image, 2> red_sky_clouds_;
    VkExtent2D moon_size_{};
    VkDescriptorSet usual_set_ = VK_NULL_HANDLE;
    VkDescriptorSet red_sky_set_ = VK_NULL_HANDLE;
};

} // namespace odl::render
