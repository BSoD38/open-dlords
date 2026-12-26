#pragma once

#include "engine/formats/image.h"
#include "engine/level/fog.h"
#include "engine/level/water.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/culling.h"
#include "engine/render/ground_lights.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace odl::render {

// Draws blocks of the overworld: their ground, each tile with its texture and its piece of road
// in daylight, and their water. World space is the game's, left-handed with Y up and in world
// units. A block is drawn camera-relative, so that a position far from the world's origin is
// drawn as precisely as one near it.
class TerrainRenderer {
public:
    struct Textures {
        // The ground has this many textures, each `texture_size` pixels square. They are
        // uploaded one at a time, as blocks come to need them.
        std::uint32_t texture_count = 0;
        std::uint32_t texture_size = 0;
        // The pieces of road, all of one size. Without any no road is drawn.
        std::span<const formats::Image> roads;
        // Without it no water is drawn.
        const level::WaterTextures* water = nullptr;
    };

    TerrainRenderer(const Device& device, VkRenderPass render_pass);
    ~TerrainRenderer();
    TerrainRenderer(const TerrainRenderer&) = delete;
    TerrainRenderer& operator=(const TerrainRenderer&) = delete;

    // Replaces what was loaded before, blocks and textures too. Throws a RenderError, and
    // keeps nothing, for images that do not fit together or more textures than the device's
    // limit of array layers.
    void load(const Textures& images);

    // Setting a texture or a block and dropping a block wait for nothing: the GPU has what was
    // uploaded from the next frame on.

    bool has_texture(std::uint32_t number) const;
    // By its mip levels, as `terrain::ground_mip_levels` gives them, or by its pixels alone, RGB565
    // in rows from the top, whose mip levels are then generated here.
    void set_texture(std::uint32_t number, std::span<const std::vector<std::uint16_t>> levels);
    void set_texture(std::uint32_t number, std::span<const std::uint16_t> pixels);

    // `origin` is the block's corner of lowest x and z. Replaces a block of the same number. A
    // mesh without points is a block without ground. Throws a RenderError, and keeps the block
    // it has, for a mesh that is not a block's whole grid and whole water quads or that
    // references a texture not set.
    void set_block(std::uint32_t number, const glm::dvec3& origin, const terrain::GroundMesh& mesh);
    void drop_block(std::uint32_t number);
    bool has_block(std::uint32_t number) const { return blocks_.contains(number); }
    std::size_t block_count() const { return blocks_.size(); }

    // To be called inside the render pass, once per frame. `view_projection` transforms a
    // camera-relative position to Vulkan's clip space and leaves the view depth in w; `camera_position` is
    // the camera's world position. Blocks whose ground is outside the view frustum are culled.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
              const glm::dvec3& camera_position);
    // How many blocks the last `draw` drew the ground of.
    std::size_t visible_blocks() const { return visible_blocks_; }
    // To be called inside the render pass, after everything that is to be seen through the water.
    void draw_water(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
                    const glm::dvec3& camera_position,
                    const level::WaterMotion& motion = {});

    // Without the one the ground is white, without the other ground and water are at full
    // brightness.
    bool textured = true;
    bool lit = true;
    bool roads = true;
    // How far a tile's texture is inset from each of its edges, as a fraction of its size.
    float texture_inset = 0.0F;
    terrain::DayColours day;
    // They light the ground and, where the release has them raise the ground's shade, the water.
    GroundLights lights;
    // In world units.
    std::optional<level::Fog> fog;

private:
    struct Block {
        glm::dvec3 origin{0.0};
        Buffer vertices;
        std::uint32_t index_count = 0;
        BoundingBox ground_bounds;
        Buffer water;
        std::uint32_t water_index_count = 0;
        BoundingBox water_bounds;
    };

    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    void make_samplers();
    void make_frame_data();
    void make_indices();
    void write_frame_data(const glm::dvec3& camera_position);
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
    VkPipeline water_pipeline_ = VK_NULL_HANDLE;
    VkSampler ground_sampler_ = VK_NULL_HANDLE;
    VkSampler water_sampler_ = VK_NULL_HANDLE;
    Buffer indices_;
    Buffer water_indices_;
    std::size_t visible_blocks_ = 0;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    Image ground_;
    Image roads_;
    Image waves_;
    Image mirrored_;
    VkDescriptorSet ground_set_ = VK_NULL_HANDLE;
    VkDescriptorSet water_set_ = VK_NULL_HANDLE;
    std::vector<bool> textures_set_;
    std::map<std::uint32_t, Block> blocks_;
};

} // namespace odl::render
