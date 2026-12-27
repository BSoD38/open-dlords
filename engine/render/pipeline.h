#pragma once

#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

namespace odl::render {

// `source_alpha` is what the source's alpha is multiplied by in the alpha of the render target.
VkPipelineColorBlendAttachmentState alpha_blended(VkBlendFactor source_alpha = VK_BLEND_FACTOR_ONE);

struct PipelineInfo {
    std::span<const std::uint32_t> vertex_shader;
    std::span<const std::uint32_t> fragment_shader;
    // The specialization constants of both shaders.
    const VkSpecializationInfo* constants = nullptr;
    std::span<const VkVertexInputBindingDescription> bindings{};
    std::span<const VkVertexInputAttributeDescription> attributes{};
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags cull_mode = VK_CULL_MODE_BACK_BIT;
    VkFrontFace front_face = VK_FRONT_FACE_CLOCKWISE;
    bool depth_test = true;
    bool depth_write = true;
    // Depth is reversed: the nearer, the greater.
    VkCompareOp depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
    // All channels are written, whatever its write mask.
    VkPipelineColorBlendAttachmentState blend{};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkRenderPass render_pass = VK_NULL_HANDLE;
};

// Its viewport and its scissor are dynamic: `set_viewport`.
VkPipeline make_pipeline(const Device& device, const PipelineInfo& info);

// Sets the scissor rectangle as well: both are the whole of the extent.
void set_viewport(VkCommandBuffer commands, VkExtent2D extent);

// A set holds a uniform buffer at binding 0, unless there are no stages that read it, and then
// textures that the fragment shader samples.
VkDescriptorSetLayout make_set_layout(const Device& device, VkShaderStageFlags uniform_buffer_stages,
                                      std::uint32_t textures);

VkPipelineLayout make_pipeline_layout(const Device& device, std::initializer_list<VkDescriptorSetLayout> set_layouts,
                                      VkShaderStageFlags push_constant_stages, std::uint32_t push_constant_size);

VkDescriptorPool make_descriptor_pool(const Device& device, std::uint32_t sets,
                                      std::initializer_list<VkDescriptorPoolSize> sizes);

VkDescriptorImageInfo sampled(VkSampler sampler, const Image& image);

// A set of a layout of `make_set_layout`: `uniform_buffer` is null for a layout without one.
VkDescriptorSet make_set(const Device& device, VkDescriptorPool pool, VkDescriptorSetLayout layout,
                         VkBuffer uniform_buffer, std::span<const VkDescriptorImageInfo> textures);

// Pools for sets of a uniform buffer and one texture, as many as the sets come to need.
struct GrowingDescriptorPool {
    std::vector<VkDescriptorPool> pools;
    std::size_t sets = 0;
};

VkDescriptorSet make_set(const Device& device, GrowingDescriptorPool& pool, VkDescriptorSetLayout layout,
                         VkBuffer uniform_buffer, const VkDescriptorImageInfo& texture);

} // namespace odl::render
