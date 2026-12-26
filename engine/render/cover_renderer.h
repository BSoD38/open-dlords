#pragma once

#include "engine/formats/image.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/ground_lights.h"
#include "engine/render/model_renderer.h"
#include "engine/terrain/cover.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace odl::render {

// Draws the ground cover of the overworld, block by block: vertical billboard sprites aligned
// to the camera's view direction, in the daylight on the ground and in the ground's fog, swaying
// in the wind and fading out before the view distance
// (docs/systems/terrain-drawing.md#the-ground-cover). The sprites of a kind in a block are one
// instanced draw call, and the GPU expands each into its quad.
class CoverRenderer {
public:
    CoverRenderer(const Device& device, VkRenderPass render_pass);
    ~CoverRenderer();
    CoverRenderer(const CoverRenderer&) = delete;
    CoverRenderer& operator=(const CoverRenderer&) = delete;

    // Setting a kind or a block and dropping a block wait for nothing.
    // `number` is the kind's among the game's sprite kinds, and `sway` the fraction of the
    // wind's sway that the top of a sprite of it takes. A kind cannot be set twice.
    void set_kind(std::size_t number, const formats::Image& image, float sway);
    bool has_kind(std::size_t number) const { return kinds_.contains(number); }
    // Replaces the sprites of a block of the same number. Throws a RenderError, and keeps what
    // the block has, for a sprite of a kind not set.
    void set_block(std::uint32_t number, std::span<const terrain::CoverSprite> sprites);
    void drop_block(std::uint32_t number);
    // Of the blocks held.
    std::size_t sprite_count() const;

    struct View {
        // As `TerrainRenderer::draw` takes them: a camera-relative perspective projection that
        // leaves the view depth in w.
        glm::mat4 view_projection{1.0F};
        glm::dvec3 camera_position{0.0};
        // The daylight on the ground, out of 255. Without it a sprite is unlit.
        std::optional<std::array<float, 3>> day;
        // By view depth, in world units.
        std::optional<Fog> fog;
        terrain::CoverDrawDistance draw_distance;
        terrain::CoverSway sway;
        // They light a sprite as they light the ground at its foot. Null for none.
        const GroundLights* lights = nullptr;
    };
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);
    // How many sprites the blocks hold that the last `draw` did not cull.
    std::size_t visible_sprites() const { return visible_; }

private:
    struct Kind {
        Image image;
        VkDescriptorSet set = VK_NULL_HANDLE;
        float sway = 0;
        // How far across and down the texture a sprite's texture coordinates extend.
        glm::vec2 uv_extent{1.0F};
    };
    struct Batch {
        std::size_t kind = 0;
        std::uint32_t first = 0;
        std::uint32_t count = 0;
    };
    struct Block {
        Buffer sprites;
        // A kind's sprites are contiguous.
        std::vector<Batch> batches;
        std::uint32_t count = 0;
        // What the positions of its sprites are relative to.
        glm::dvec3 origin{0.0};
        // The bounding box of its sprites in no wind.
        glm::dvec3 low{0.0};
        glm::dvec3 high{0.0};
        // The most that a kind of its sprites takes of the wind's sway.
        float max_sway = 0;
    };

    void destroy();
    void make_layouts();
    void make_pipeline(VkRenderPass render_pass);
    VkDescriptorSet make_set(VkImageView view);

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    // Each has room for a number of kinds.
    std::vector<VkDescriptorPool> pools_;
    std::size_t sets_made_ = 0;
    Buffer frame_data_;
    std::map<std::size_t, Kind> kinds_;
    std::map<std::uint32_t, Block> blocks_;
    std::size_t visible_ = 0;
};

} // namespace odl::render
