#pragma once

#include "engine/formats/image.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/pipeline.h"
#include "engine/ui/sprite.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <span>

namespace odl::render {

// Draws the sprites of the UI: rectangles of textures over rectangles of the screen, blended over
// what is drawn already, whatever its depth. A run of sprites of one texture and one filter is one
// instanced draw call, and the GPU expands each into its quad.
class SpriteRenderer {
public:
    SpriteRenderer(const Device& device, VkRenderPass render_pass);
    ~SpriteRenderer();
    SpriteRenderer(const SpriteRenderer&) = delete;
    SpriteRenderer& operator=(const SpriteRenderer&) = delete;

    // Sets texture `number`, in place of the one that it had. The colours of `image` are multiplied by
    // their alpha, as `ui::read_art` gives them. Waits for the GPU only when it replaces a texture.
    void set_texture(std::uint32_t number, const formats::Image& image);
    bool has_texture(std::uint32_t number) const { return textures_.contains(number); }

    // To be called inside the render pass, once per frame, after everything that the sprites are
    // drawn over. Draws them in the order given, so that a later sprite covers an earlier one. Skips
    // a sprite whose texture is not set.
    void draw(VkCommandBuffer commands, VkExtent2D extent, std::span<const ui::Sprite> sprites);

private:
    struct Texture {
        Image image;
        // Indexed by `ui::Filter`.
        std::array<VkDescriptorSet, ui::filter_count> sets{};
        glm::vec2 size{1.0F};
    };

    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    // Indexed by `ui::Filter`.
    std::array<VkSampler, ui::filter_count> samplers_{};
    GrowingDescriptorPool pool_;
    Buffer instances_;
    std::map<std::uint32_t, Texture> textures_;
};

} // namespace odl::render
