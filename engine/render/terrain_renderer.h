#pragma once

#include "engine/formats/picture.h"
#include "engine/level/fog.h"
#include "engine/level/water.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/sight.h"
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
// in the light of the day, and their water. The world is the game's, left-handed with Y up and
// in world units. A block is drawn from where the eye is, so that a place far from the world's
// origin is drawn as finely as one near it.
class TerrainRenderer {
public:
    struct Pictures {
        // The ground has this many textures, each a square of `texture_side` pixels. They are
        // given one at a time, as blocks come to need them.
        std::uint32_t texture_count = 0;
        std::uint32_t texture_side = 0;
        // The pieces of road, all of one size. Without any no road is drawn.
        std::span<const formats::Picture> roads;
        // Without it no water is drawn.
        const level::WaterPictures* water = nullptr;
    };

    TerrainRenderer(const Device& device, VkRenderPass render_pass);
    ~TerrainRenderer();
    TerrainRenderer(const TerrainRenderer&) = delete;
    TerrainRenderer& operator=(const TerrainRenderer&) = delete;

    // Takes the place of what was loaded before, blocks and textures too. Throws a RenderError,
    // and keeps nothing, for pictures that do not fit together or more textures than the device
    // can stack.
    void load(const Pictures& pictures);

    // Giving a texture or a block and dropping a block wait for nothing: the device has what
    // it was given from the next frame on.

    bool has_texture(std::uint32_t number) const;
    // By its levels of detail, as `terrain::texture_levels` gives them, or by its pixels alone,
    // RGB565 by rows from the top, whose levels are then made here.
    void set_texture(std::uint32_t number, std::span<const std::vector<std::uint16_t>> levels);
    void set_texture(std::uint32_t number, std::span<const std::uint16_t> pixels);

    // `origin` is the block's corner of lowest x and z. Takes the place of a block of the same
    // number. A mesh without points is a block without ground. Throws a RenderError, and keeps
    // the block it has, for a mesh that is not a block's whole grid and whole sheets or that
    // names a texture not given.
    void set_block(std::uint32_t number, const glm::dvec3& origin, const terrain::GroundMesh& mesh);
    void drop_block(std::uint32_t number);
    bool has_block(std::uint32_t number) const { return blocks_.contains(number); }
    std::size_t block_count() const { return blocks_.size(); }

    // To be called inside the render pass, once for a frame. `eye_to_clip` takes a place counted
    // from the eye to Vulkan's screen and leaves in w how deep into the view the place lies; `eye`
    // is where in the world the eye is. Blocks whose ground is out of sight are left out.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip, const glm::dvec3& eye);
    // How many blocks the last `draw` drew the ground of.
    std::size_t blocks_in_sight() const { return blocks_in_sight_; }
    // To be called inside the render pass, after everything that is to be seen through the water.
    void draw_water(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip, const glm::dvec3& eye,
                    const level::WaterMotion& motion = {});

    // Without the one the ground is white, without the other ground and water are at full
    // brightness.
    bool textured = true;
    bool lit = true;
    bool roads = true;
    // How far short of each of its edges a tile's picture is cut, of the picture's side.
    float texture_inset = 0.0F;
    terrain::DayColours day;
    // In world units.
    std::optional<level::Fog> fog;

private:
    struct Block {
        glm::dvec3 origin{0.0};
        Buffer vertices;
        std::uint32_t index_count = 0;
        Box ground_box;
        Buffer water;
        std::uint32_t water_index_count = 0;
        Box water_box;
    };

    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    void make_samplers();
    void make_frame_data();
    void make_indices();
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
    VkPipeline water_pipeline_ = VK_NULL_HANDLE;
    VkSampler ground_sampler_ = VK_NULL_HANDLE;
    VkSampler water_sampler_ = VK_NULL_HANDLE;
    Buffer indices_;
    Buffer water_indices_;
    std::size_t blocks_in_sight_ = 0;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    Image ground_;
    Image roads_;
    Image waves_;
    Image mirrored_;
    VkDescriptorSet ground_set_ = VK_NULL_HANDLE;
    VkDescriptorSet water_set_ = VK_NULL_HANDLE;
    std::vector<bool> textures_given_;
    std::map<std::uint32_t, Block> blocks_;
};

} // namespace odl::render
