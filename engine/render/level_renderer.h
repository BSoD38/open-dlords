#pragma once

#include "engine/formats/picture.h"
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

// Draws the walls of a level, each batch with its texture times the level's lightmap, and its
// water, in the light of what moves through the level and in its fog. The world is the game's:
// left-handed with Y up. Of the walls only the triangles that turn clockwise on the screen are
// drawn.
class LevelRenderer {
public:
    LevelRenderer(const Device& device, VkRenderPass render_pass);
    ~LevelRenderer();
    LevelRenderer(const LevelRenderer&) = delete;
    LevelRenderer& operator=(const LevelRenderer&) = delete;

    // Takes the place of the level loaded before. `textures[i]` holds the levels of detail of
    // texture i, largest first; one that no batch is drawn with may be empty. Throws a
    // RenderError, and keeps the level it has, when the parts do not fit together. Without
    // `water` the level's water is not drawn.
    void load(const level::LevelMesh& mesh, std::span<const std::vector<formats::Picture>> textures,
              const level::WaterPictures* water = nullptr);

    // To be called inside the render pass, once for a frame. `to_clip` takes a place in the
    // level to Vulkan's screen, and leaves in w how deep into the view the place lies.
    // `model_places[i]` takes model i of the level from where the file has it to where it
    // stands; a model without one stands as the file has it.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
              std::span<const glm::mat4> model_places = {});

    // To be called inside the render pass, after everything that is to be seen through the
    // water. `eye` is where the level is looked at from.
    void draw_water(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip, const glm::vec3& eye,
                    const level::WaterMotion& motion = {});

    // Without the one the walls are white, without the other at full brightness.
    bool textured = true;
    bool lit = true;
    // How far the lightmap is moved from where the game lays it, in samples, along both of a
    // face's lightmap axes. `level::lightmap_correction` puts the samples where they were taken.
    float lightmap_shift = 0.0F;
    // Each is shown wherever it gives more than the lightmap does. Those past
    // `level::most_moving_lights` are left out.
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
    VkDescriptorSet make_set(VkDescriptorSetLayout layout, std::span<const VkDescriptorImageInfo> pictures);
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
