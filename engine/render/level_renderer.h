#pragma once

#include "engine/formats/image.h"
#include "engine/level/fog.h"
#include "engine/level/level_mesh.h"
#include "engine/level/moving_light.h"
#include "engine/level/water.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <glm/glm.hpp>

#include <optional>
#include <span>
#include <vector>

namespace odl::render {

// Draws the walls of a level, each batch with its texture modulated by the level's lightmap,
// and its water, lit by the level's moving lights and in its fog. World space is the game's:
// left-handed with Y up. The walls are back-face culled, with clockwise front faces.
class LevelRenderer {
public:
    LevelRenderer(const Device& device, VkRenderPass render_pass);
    ~LevelRenderer();
    LevelRenderer(const LevelRenderer&) = delete;
    LevelRenderer& operator=(const LevelRenderer&) = delete;

    // Replaces the level loaded before. `textures[i]` holds the mip levels of texture i, largest
    // first; one that no batch uses may be empty. Throws a RenderError, and keeps the level it
    // has, when the parts do not fit together. Without `water` the level's water is not drawn.
    void load(const level::LevelMesh& mesh, std::span<const std::vector<formats::Image>> textures,
              const level::WaterTextures* water = nullptr);

    // To be called inside the render pass, once per frame. `to_clip` transforms level space
    // to Vulkan's clip space, and leaves the view depth in w. `model_transforms[i]` moves
    // model i of the level from its position in the file to its current one; a model without
    // one stays as the file has it.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
              std::span<const glm::mat4> model_transforms = {});

    // To be called inside the render pass, after everything that is to be seen through the
    // water. `camera_position` is the camera position.
    void draw_water(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
                    const glm::vec3& camera_position,
                    const level::WaterMotion& motion = {});

    // Without the one the walls are white, without the other at full brightness.
    bool textured = true;
    bool lit = true;
    // The offset of the lightmap from where the game maps it, in texels, along both of a face's
    // lightmap axes. `level::lightmap_correction` puts the samples where they were taken.
    float lightmap_offset = 0.0F;
    // Each applies wherever it is brighter than the lightmap. Those past
    // `level::max_moving_lights` are ignored.
    std::vector<level::MovingLight> lights;
    std::optional<level::Fog> fog;

private:
    struct LoadedTexture {
        Image image;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    void make_samplers();
    void make_frame_data();
    void write_frame_data();
    VkDescriptorSet make_set(VkDescriptorSetLayout layout, std::span<const VkDescriptorImageInfo> images);
    void unload();
    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout frame_layout_ = VK_NULL_HANDLE;
    VkDescriptorPool frame_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet frame_set_ = VK_NULL_HANDLE;
    Buffer frame_data_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout water_set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout water_layout_ = VK_NULL_HANDLE;
    VkPipeline water_pipeline_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkSampler lightmap_sampler_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::vector<LoadedTexture> textures_;
    Image lightmap_;
    std::vector<level::Batch> batches_;
    Image waves_;
    Image mirrored_;
    VkDescriptorSet water_set_ = VK_NULL_HANDLE;
    std::uint32_t first_water_index_ = 0;
    std::uint32_t water_index_count_ = 0;
    Buffer vertices_;
    Buffer indices_;
};

} // namespace odl::render
