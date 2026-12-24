#pragma once

#include "engine/formats/picture.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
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

// Draws the ground cover of the overworld, block by block: upright pictures turned to where the
// camera looks, in the light of the day on the ground and in the ground's fog, swaying in the
// wind and fading out before the view ends (docs/systems/terrain-drawing.md#the-ground-cover).
// The sprites of a kind in a block are one call, and the card stands each up.
class CoverRenderer {
public:
    CoverRenderer(const Device& device, VkRenderPass render_pass);
    ~CoverRenderer();
    CoverRenderer(const CoverRenderer&) = delete;
    CoverRenderer& operator=(const CoverRenderer&) = delete;

    // Giving a kind or a block and dropping a block wait for nothing.
    // `number` is the kind's among the game's kinds of sprite, and `sway` what the top of a
    // sprite of it takes of the wind's sway. Takes no kind twice.
    void set_kind(std::size_t number, const formats::Picture& picture, float sway);
    bool has_kind(std::size_t number) const { return kinds_.contains(number); }
    // Takes the place of the sprites of a block of the same number. Throws a RenderError, and
    // keeps what the block has, for a sprite of a kind not given.
    void set_block(std::uint32_t number, std::span<const terrain::CoverSprite> sprites);
    void drop_block(std::uint32_t number);
    // Of the blocks held.
    std::size_t sprite_count() const;

    struct View {
        // As `TerrainRenderer::draw` takes them: a perspective that leaves in w how deep into
        // the view a place lies, from where the eye is.
        glm::mat4 eye_to_clip{1.0F};
        glm::dvec3 eye{0.0};
        // The light of the day on the ground, of 255. Without it a sprite shows its picture as
        // it is.
        std::optional<std::array<float, 3>> day;
        // By how deep into the view a place lies, in world units.
        std::optional<Fog> fog;
        terrain::CoverReach reach;
        terrain::CoverSway sway;
    };
    // To be called inside the render pass, once for a frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);
    // How many sprites the blocks hold that the last `draw` did not leave out.
    std::size_t sprites_in_sight() const { return in_sight_; }

private:
    struct Kind {
        Image image;
        VkDescriptorSet set = VK_NULL_HANDLE;
        float sway = 0;
        // How far across and down the picture a sprite reaches.
        glm::vec2 shown{1.0F};
    };
    struct Batch {
        std::size_t kind = 0;
        std::uint32_t first = 0;
        std::uint32_t count = 0;
    };
    struct Block {
        Buffer sprites;
        // A kind's sprites follow one another.
        std::vector<Batch> batches;
        std::uint32_t count = 0;
        // What the places of its sprites are counted from.
        glm::dvec3 origin{0.0};
        // Around its sprites as they stand in no wind.
        glm::dvec3 low{0.0};
        glm::dvec3 high{0.0};
        // The most that a kind of its sprites takes of the wind's sway.
        float most_sway = 0;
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
    std::size_t in_sight_ = 0;
};

} // namespace odl::render
