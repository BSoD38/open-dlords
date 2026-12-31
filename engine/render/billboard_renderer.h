#pragma once

#include "engine/effects/billboard.h"
#include "engine/effects/lightning.h"
#include "engine/formats/image.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/pipeline.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace odl::render {

// Draws the billboards of effects: quads that face the view plane or lie along the axes they are
// given, each with a frame of an effect texture, blended over what is drawn already, tested
// against the depth buffer without writing to it and not affected by fog
// (docs/systems/effect-drawing.md#billboards). A run of billboards of one texture and one blend
// mode is one instanced draw call, and the GPU expands each into its quad. A bolt of lightning is
// a draw call of its own, whose vertices the GPU places along its curve.
class BillboardRenderer {
public:
    BillboardRenderer(const Device& device, VkRenderPass render_pass);
    ~BillboardRenderer();
    BillboardRenderer(const BillboardRenderer&) = delete;
    BillboardRenderer& operator=(const BillboardRenderer&) = delete;

    // Sets the frames of effect texture `number`, all of one size. Does not wait for the GPU. A
    // texture cannot be set twice. Number 0 is already set, to one white texel.
    void set_texture(std::uint16_t number, std::span<const formats::Image> frames);
    bool has_texture(std::uint16_t number) const { return textures_.contains(number); }

    struct View {
        // A camera-relative perspective projection that leaves the view depth in w.
        glm::mat4 view_projection{1.0F};
        // In the units of the projection.
        glm::dvec3 camera_position{0.0};
        // The length of one world unit in the units of the projection.
        float world_unit = 1.0F;
    };
    // To be called inside the render pass, once per frame, after everything that the billboards
    // are drawn over. Draws the lightning first, then the billboards in the order given. Skips a
    // billboard whose texture is not set or lacks its frame, and one that faces the view plane and
    // is nearer or farther than the game draws an effect. Skips lightning while its texture is not
    // set.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view,
              std::span<const effects::Billboard> billboards, std::span<const effects::Lightning> lightning = {});
    // How many billboards the last `draw` drew.
    std::size_t drawn() const { return drawn_; }

    // The view depths, in world units, between which the game draws a billboard.
    static constexpr float min_depth = 256.0F;
    static constexpr float max_depth = 49152.0F;
    // A particle starts to fade out at this fraction of `max_depth`.
    static constexpr float fading_from = 0.8F;

private:
    struct Texture {
        Image frames;
        VkDescriptorSet set = VK_NULL_HANDLE;
        std::uint32_t count = 0;
        glm::vec2 uv_extent{1.0F};
    };

    void destroy();
    void make_pipelines(VkRenderPass render_pass);
    void draw_lightning(VkCommandBuffer commands, const View& view, std::span<const effects::Lightning> lightning);

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    // Indexed by `effects::Blend`.
    std::array<VkPipeline, 3> pipelines_{};
    VkPipeline lightning_pipeline_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    // Repeats the texture along its width.
    VkSampler repeating_sampler_ = VK_NULL_HANDLE;
    GrowingDescriptorPool pool_;
    Buffer frame_data_;
    Buffer instances_;
    std::map<std::uint16_t, Texture> textures_;
    std::size_t drawn_ = 0;
};

} // namespace odl::render
