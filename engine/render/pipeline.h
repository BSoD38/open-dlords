#pragma once

#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

namespace odl::render {

// `source_alpha` is the blend factor for the source alpha in the render target's alpha channel.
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
    // Reversed depth: a nearer fragment has a greater value.
    VkCompareOp depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
    // `make_pipeline` writes all colour channels and ignores this state's write mask.
    VkPipelineColorBlendAttachmentState blend{};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkRenderPass render_pass = VK_NULL_HANDLE;
};

// The viewport and scissor are dynamic state: set them with `set_viewport`.
VkPipeline make_pipeline(const Device& device, const PipelineInfo& info);

// Sets both the viewport and the scissor rectangle to the whole extent.
void set_viewport(VkCommandBuffer commands, VkExtent2D extent);

// Binding 0 is a uniform buffer, followed by `textures` textures that the fragment shader
// samples. If `uniform_buffer_stages` is 0 there is no uniform buffer.
VkDescriptorSetLayout make_set_layout(const Device& device, VkShaderStageFlags uniform_buffer_stages,
                                      std::uint32_t textures);

VkPipelineLayout make_pipeline_layout(const Device& device, std::initializer_list<VkDescriptorSetLayout> set_layouts,
                                      VkShaderStageFlags push_constant_stages, std::uint32_t push_constant_size);

VkDescriptorPool make_descriptor_pool(const Device& device, std::uint32_t sets,
                                      std::initializer_list<VkDescriptorPoolSize> sizes);

VkDescriptorImageInfo sampled(VkSampler sampler, const Image& image);

// Allocates and writes a descriptor set for a layout from `make_set_layout`. `uniform_buffer` is
// null for a layout without one.
VkDescriptorSet make_set(const Device& device, VkDescriptorPool pool, VkDescriptorSetLayout layout,
                         VkBuffer uniform_buffer, std::span<const VkDescriptorImageInfo> textures);

// Descriptor pools for sets with one uniform buffer and one texture. Pools are added as more sets
// are needed.
struct GrowingDescriptorPool {
    std::vector<VkDescriptorPool> pools;
    std::size_t sets = 0;
};

VkDescriptorSet make_set(const Device& device, GrowingDescriptorPool& pool, VkDescriptorSetLayout layout,
                         VkBuffer uniform_buffer, const VkDescriptorImageInfo& texture);

} // namespace odl::render
