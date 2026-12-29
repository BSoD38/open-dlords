#pragma once

#include "engine/formats/image.h"
#include "engine/model/drawable.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/day.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace odl::render {

// Draws the sky. It neither tests nor writes depth, so it is to be drawn before everything else
// in a frame (docs/systems/sky-drawing.md).
class SkyRenderer {
public:
    SkyRenderer(const Device& device, VkRenderPass render_pass);
    ~SkyRenderer();
    SkyRenderer(const SkyRenderer&) = delete;
    SkyRenderer& operator=(const SkyRenderer&) = delete;

    void set_stars(std::span<const sky::Star> stars);

    // Waits until the GPU has finished with the previous textures.
    void set_textures(const sky::Textures& images);

    // A model of the sky and the textures of its file, which its parts index. A part whose texture
    // has no pixels is drawn white.
    struct DomeModel {
        const sky::Dome* dome = nullptr;
        std::span<const model::Texture> textures;
    };
    // Waits until the GPU has finished with the previous models.
    void set_domes(std::span<const DomeModel> models);

    struct Stars {
        // As `sky::star_intensity` gives it.
        float intensity = 0;
        // Out of 255.
        std::array<std::uint8_t, 3> fog{};
        // The time that drives the twinkling.
        double seconds = 0;
    };
    struct Dome {
        // An index into the models of `set_domes`.
        std::size_t model = 0;
        float opacity = 1.0F;
        // The only light on the model. Its position is relative to the viewer.
        terrain::Sunlight light;
    };
    struct View {
        // From camera-relative positions.
        glm::mat4 view_projection{1.0F};
        // The models of the sky, drawn before everything else and each over the one before.
        std::span<const Dome> domes;
        // The position of the viewer that the domes surround, camera-relative.
        glm::vec3 viewer{0.0F};
        std::optional<Stars> stars;
        // The unit direction from the camera to the moon.
        std::optional<glm::vec3> moon;
        // In the order they are to be drawn.
        std::span<const sky::CloudQuad> clouds;
        // Out of 255.
        std::array<float, 3> cloud_light{255.0F, 255.0F, 255.0F};
        bool red_sky_clouds = false;
    };
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);

    // The star size in pixels in a frame `height` pixels high: one pixel, as in the game, below 1,440.
    static std::uint32_t star_size(std::uint32_t height);

private:
    struct DomeBuffers {
        struct Part {
            std::uint32_t first_index = 0;
            std::uint32_t index_count = 0;
            VkDescriptorSet set = VK_NULL_HANDLE;
        };

        Buffer vertices;
        Buffer indices;
        std::vector<Image> textures;
        std::vector<Part> parts;
    };

    void destroy();
    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    void draw_domes(VkCommandBuffer commands, const View& view);

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout dome_set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout star_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout quad_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout dome_layout_ = VK_NULL_HANDLE;
    VkPipeline star_pipeline_ = VK_NULL_HANDLE;
    VkPipeline quad_pipeline_ = VK_NULL_HANDLE;
    VkPipeline dome_pipeline_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorPool dome_pool_ = VK_NULL_HANDLE;
    std::vector<DomeBuffers> domes_;
    Buffer stars_;
    std::uint32_t star_count_ = 0;
    // The quad vertices of the moon and the clouds of the current frame.
    Buffer corners_;
    Image moon_;
    std::array<Image, 2> clouds_;
    std::array<Image, 2> red_sky_clouds_;
    VkExtent2D moon_size_{};
    VkDescriptorSet usual_set_ = VK_NULL_HANDLE;
    VkDescriptorSet red_sky_set_ = VK_NULL_HANDLE;
};

} // namespace odl::render
