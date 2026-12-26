#include "engine/render/pipeline.h"

#include <array>

namespace odl::render {

namespace {

constexpr std::uint32_t sets_per_pool = 32;

struct ShaderModule {
    ShaderModule(const Device& owner, std::span<const std::uint32_t> code) : device(owner) {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = code.size_bytes();
        info.pCode = code.data();
        check(vkCreateShaderModule(device.handle(), &info, nullptr, &handle), "load a shader");
    }
    ~ShaderModule() { vkDestroyShaderModule(device.handle(), handle, nullptr); }
    ShaderModule(const ShaderModule&) = delete;
    ShaderModule& operator=(const ShaderModule&) = delete;

    const Device& device;
    VkShaderModule handle = VK_NULL_HANDLE;
};

} // namespace

VkPipelineColorBlendAttachmentState alpha_blended(VkBlendFactor source_alpha) {
    VkPipelineColorBlendAttachmentState state{};
    state.blendEnable = VK_TRUE;
    state.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    state.colorBlendOp = VK_BLEND_OP_ADD;
    state.srcAlphaBlendFactor = source_alpha;
    state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    state.alphaBlendOp = VK_BLEND_OP_ADD;
    return state;
}

VkPipeline make_pipeline(const Device& device, const PipelineInfo& info) {
    const ShaderModule vertex(device, info.vertex_shader);
    const ShaderModule fragment(device, info.fragment_shader);
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex.handle;
    stages[0].pName = "main";
    stages[0].pSpecializationInfo = info.constants;
    stages[1] = stages[0];
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment.handle;

    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = static_cast<std::uint32_t>(info.bindings.size());
    input.pVertexBindingDescriptions = info.bindings.data();
    input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(info.attributes.size());
    input.pVertexAttributeDescriptions = info.attributes.data();

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = info.topology;

    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = info.cull_mode;
    raster.frontFace = info.front_face;
    raster.lineWidth = 1.0F;

    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = info.depth_test ? VK_TRUE : VK_FALSE;
    depth.depthWriteEnable = info.depth_write ? VK_TRUE : VK_FALSE;
    depth.depthCompareOp = info.depth_compare;

    auto attachment = info.blend;
    attachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &attachment;

    const std::array<VkDynamicState, 2> dynamic_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamic_states.size());
    dynamic.pDynamicStates = dynamic_states.data();

    VkGraphicsPipelineCreateInfo create{};
    create.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    create.stageCount = static_cast<std::uint32_t>(stages.size());
    create.pStages = stages.data();
    create.pVertexInputState = &input;
    create.pInputAssemblyState = &assembly;
    create.pViewportState = &viewport;
    create.pRasterizationState = &raster;
    create.pMultisampleState = &samples;
    create.pDepthStencilState = &depth;
    create.pColorBlendState = &blend;
    create.pDynamicState = &dynamic;
    create.layout = info.layout;
    create.renderPass = info.render_pass;
    VkPipeline pipeline = VK_NULL_HANDLE;
    check(vkCreateGraphicsPipelines(device.handle(), VK_NULL_HANDLE, 1, &create, nullptr, &pipeline),
          "make a pipeline");
    return pipeline;
}

void set_viewport(VkCommandBuffer commands, VkExtent2D extent) {
    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height),
                              0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
}

VkDescriptorSetLayout make_set_layout(const Device& device, VkShaderStageFlags uniform_buffer_stages,
                                      std::uint32_t textures) {
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    if (uniform_buffer_stages != 0) {
        bindings.push_back({0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, uniform_buffer_stages, nullptr});
    }
    for (std::uint32_t i = 0; i < textures; ++i) {
        bindings.push_back({static_cast<std::uint32_t>(bindings.size()), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                            VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    }
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<std::uint32_t>(bindings.size());
    info.pBindings = bindings.data();
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    check(vkCreateDescriptorSetLayout(device.handle(), &info, nullptr, &layout), "create the descriptor set layout");
    return layout;
}

VkPipelineLayout make_pipeline_layout(const Device& device, std::initializer_list<VkDescriptorSetLayout> set_layouts,
                                      VkShaderStageFlags push_constant_stages, std::uint32_t push_constant_size) {
    const VkPushConstantRange pushed{push_constant_stages, 0, push_constant_size};
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = static_cast<std::uint32_t>(set_layouts.size());
    info.pSetLayouts = set_layouts.begin();
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &pushed;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    check(vkCreatePipelineLayout(device.handle(), &info, nullptr, &layout), "create the pipeline layout");
    return layout;
}

VkDescriptorPool make_descriptor_pool(const Device& device, std::uint32_t sets,
                                      std::initializer_list<VkDescriptorPoolSize> sizes) {
    VkDescriptorPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.maxSets = sets;
    info.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
    info.pPoolSizes = sizes.begin();
    VkDescriptorPool pool = VK_NULL_HANDLE;
    check(vkCreateDescriptorPool(device.handle(), &info, nullptr, &pool), "create the descriptor pool");
    return pool;
}

VkDescriptorImageInfo sampled(VkSampler sampler, const Image& image) {
    return {sampler, image.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
}

VkDescriptorSet make_set(const Device& device, VkDescriptorPool pool, VkDescriptorSetLayout layout,
                         VkBuffer uniform_buffer, std::span<const VkDescriptorImageInfo> textures) {
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pool;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device.handle(), &allocate, &set), "allocate a descriptor set");

    const VkDescriptorBufferInfo buffer{uniform_buffer, 0, VK_WHOLE_SIZE};
    std::vector<VkWriteDescriptorSet> writes;
    const auto write = [&](VkDescriptorType type) -> VkWriteDescriptorSet& {
        VkWriteDescriptorSet made{};
        made.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        made.dstSet = set;
        made.dstBinding = static_cast<std::uint32_t>(writes.size());
        made.descriptorCount = 1;
        made.descriptorType = type;
        return writes.emplace_back(made);
    };
    if (uniform_buffer != VK_NULL_HANDLE) {
        write(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &buffer;
    }
    for (const auto& texture : textures) {
        write(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &texture;
    }
    vkUpdateDescriptorSets(device.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

VkDescriptorSet make_set(const Device& device, GrowingDescriptorPool& pool, VkDescriptorSetLayout layout,
                         VkBuffer uniform_buffer, const VkDescriptorImageInfo& texture) {
    if (pool.sets == pool.pools.size() * sets_per_pool) {
        pool.pools.push_back(make_descriptor_pool(device, sets_per_pool,
                                                  {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets_per_pool},
                                                   {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets_per_pool}}));
    }
    const auto set = make_set(device, pool.pools.back(), layout, uniform_buffer, std::span(&texture, 1));
    ++pool.sets;
    return set;
}

} // namespace odl::render
