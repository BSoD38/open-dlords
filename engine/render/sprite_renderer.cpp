#include "engine/render/sprite_renderer.h"

#include "engine/formats/mip_levels.h"
#include "engine/render/texture_upload.h"

#include <cstddef>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "sprite.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "sprite.frag.inc"
};

constexpr std::size_t fewest_instances = 256;

// sprite.vert
struct FrameData {
    glm::vec2 clip_per_pixel;
};

struct InstanceData {
    glm::vec4 target;
    glm::vec4 source;
    glm::vec4 bounds;
    glm::vec4 tint;
};

struct Batch {
    VkDescriptorSet set;
    std::uint32_t first;
    std::uint32_t count;
};

VkPipelineColorBlendAttachmentState over_what_is_drawn() {
    // The alpha of the render target stays as it is.
    auto state = alpha_blended(VK_BLEND_FACTOR_ZERO);
    state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    // The colours of a texture are multiplied by their alpha already.
    state.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    return state;
}

} // namespace

SpriteRenderer::SpriteRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        set_layout_ = make_set_layout(device_, 0, 1);
        layout_ = make_pipeline_layout(device_, {set_layout_}, VK_SHADER_STAGE_VERTEX_BIT, sizeof(FrameData));
        // One instance per sprite: the vertex shader generates its four corners.
        const VkVertexInputBindingDescription binding{0, sizeof(InstanceData), VK_VERTEX_INPUT_RATE_INSTANCE};
        const std::array<VkVertexInputAttributeDescription, 4> attributes{{
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, target)},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, source)},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, bounds)},
            {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, tint)},
        }};
        pipeline_ = make_pipeline(device_, {.vertex_shader = vertex_code,
                                            .fragment_shader = fragment_code,
                                            .bindings = std::span(&binding, 1),
                                            .attributes = attributes,
                                            .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
                                            .cull_mode = VK_CULL_MODE_NONE,
                                            .depth_test = false,
                                            .depth_write = false,
                                            .blend = over_what_is_drawn(),
                                            .layout = layout_,
                                            .render_pass = render_pass});
        VkSamplerCreateInfo sampler{};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        for (const auto filter : {ui::Filter::Nearest, ui::Filter::Linear, ui::Filter::Trilinear}) {
            sampler.magFilter = filter == ui::Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
            sampler.minFilter = sampler.magFilter;
            sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sampler.maxLod = filter == ui::Filter::Trilinear ? VK_LOD_CLAMP_NONE : 0.0F;
            check(vkCreateSampler(device_.handle(), &sampler, nullptr, &samplers_[static_cast<std::size_t>(filter)]),
                  "make a sampler");
        }
        instances_ = Buffer(device, fewest_instances * sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    } catch (...) {
        destroy();
        throw;
    }
}

SpriteRenderer::~SpriteRenderer() {
    destroy();
}

void SpriteRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    const auto device = device_.handle();
    textures_.clear();
    for (const auto pool : pool_.pools) {
        vkDestroyDescriptorPool(device, pool, nullptr);
    }
    for (const auto sampler : samplers_) {
        if (sampler != VK_NULL_HANDLE) {
            vkDestroySampler(device, sampler, nullptr);
        }
    }
    if (pipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, pipeline_, nullptr);
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, layout_, nullptr);
    }
    if (set_layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, set_layout_, nullptr);
    }
}

void SpriteRenderer::set_texture(std::uint32_t number, const formats::Image& image) {
    auto uploaded = upload_texture(device_, formats::mip_levels(image));
    const bool replaces = has_texture(number);
    if (replaces) {
        // The frame in flight may draw with the sets.
        device_.await_frame();
    }
    auto& texture = textures_[number];
    for (std::size_t filter = 0; filter < samplers_.size(); ++filter) {
        const auto sampled_as = sampled(samplers_[filter], uploaded);
        if (!replaces) {
            texture.sets[filter] = make_set(device_, pool_, set_layout_, VK_NULL_HANDLE, sampled_as);
            continue;
        }
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = texture.sets[filter];
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &sampled_as;
        vkUpdateDescriptorSets(device_.handle(), 1, &write, 0, nullptr);
    }
    texture.image = std::move(uploaded);
    texture.size = {static_cast<float>(image.width), static_cast<float>(image.height)};
}

void SpriteRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, std::span<const ui::Sprite> sprites) {
    std::vector<InstanceData> instances;
    std::vector<Batch> batches;
    instances.reserve(sprites.size());
    for (const auto& sprite : sprites) {
        const auto texture = textures_.find(sprite.texture);
        if (texture == textures_.end()) {
            continue;
        }
        const VkDescriptorSet set = texture->second.sets[static_cast<std::size_t>(sprite.filter)];
        if (batches.empty() || batches.back().set != set) {
            batches.push_back({set, static_cast<std::uint32_t>(instances.size()), 0});
        }
        ++batches.back().count;
        const glm::vec2 texel = 1.0F / texture->second.size;
        const glm::vec2 corner = glm::vec2(sprite.source.x, sprite.source.y) * texel;
        const glm::vec2 size = glm::vec2(sprite.source.width, sprite.source.height) * texel;
        const glm::vec2 first_texel = corner + 0.5F * texel;
        const glm::vec2 last_texel = corner + size - 0.5F * texel;
        const auto& [red, green, blue, alpha] = sprite.colour;
        instances.push_back({{sprite.target.x, sprite.target.y, sprite.target.width, sprite.target.height},
                             {corner, size},
                             {glm::min(first_texel, last_texel), glm::max(first_texel, last_texel)},
                             {red * alpha, green * alpha, blue * alpha, alpha}});
    }
    if (instances.empty()) {
        return;
    }
    const auto bytes = std::as_bytes(std::span(instances));
    make_room(device_, instances_, bytes.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    std::memcpy(instances_.data(), bytes.data(), bytes.size());

    set_viewport(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    const FrameData frame{{2.0F / static_cast<float>(extent.width), 2.0F / static_cast<float>(extent.height)}};
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(frame), &frame);
    const VkBuffer buffer = instances_.handle();
    const VkDeviceSize from_the_start = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &from_the_start);
    for (const auto& batch : batches) {
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &batch.set, 0, nullptr);
        vkCmdDraw(commands, 4, batch.count, 0, batch.first);
    }
}

} // namespace odl::render
