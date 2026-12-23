#pragma once

#include "odl/formats/picture.h"
#include "odl/level/level_mesh.h"
#include "odl/render/device.h"
#include "odl/render/gpu_memory.h"

#include <glm/glm.hpp>

#include <span>
#include <vector>

namespace odl::render {

// Draws the walls of a level, each batch with its texture times the level's lightmap. The world
// is the game's: left-handed with Y up. Only the triangles that turn clockwise on the screen are
// drawn.
class LevelRenderer {
public:
    LevelRenderer(const Device& device, VkRenderPass render_pass);
    ~LevelRenderer();
    LevelRenderer(const LevelRenderer&) = delete;
    LevelRenderer& operator=(const LevelRenderer&) = delete;

    // Takes the place of the level loaded before. `textures[i]` holds the levels of detail of
    // texture i, largest first; one that no batch is drawn with may be empty. Throws a
    // RenderError, and keeps the level it has, when the parts do not fit together.
    void load(const level::LevelMesh& mesh, std::span<const std::vector<formats::Picture>> textures);

    // To be called inside the render pass, once for a frame. `to_clip` takes a place in the
    // level to Vulkan's screen. `model_places[i]` takes model i of the level from where the file
    // has it to where it stands; a model without one stands as the file has it.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
              std::span<const glm::mat4> model_places = {});

    // Without the one the walls are white, without the other at full brightness.
    bool textured = true;
    bool lit = true;
    // How far the lightmap is moved from where the game lays it, in samples, along both of a
    // face's lightmap axes. `level::lightmap_correction` puts the samples where they were taken.
    float lightmap_shift = 0.0F;

private:
    struct LoadedTexture {
        Image image;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    void make_layouts();
    void make_pipeline(VkRenderPass render_pass);
    void make_samplers();
    void unload();
    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkSampler lightmap_sampler_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::vector<LoadedTexture> textures_;
    Image lightmap_;
    std::vector<level::Batch> batches_;
    Buffer vertices_;
    Buffer indices_;
};

} // namespace odl::render
