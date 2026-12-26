#include "engine/render/billboard_renderer.h"

#include "engine/render/texture_upload.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "billboard.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "billboard.frag.inc"
};

constexpr std::uint32_t textures_a_pool = 32;
constexpr std::size_t fewest_instances = 1024;

// billboard.vert
struct FrameData {
    glm::mat4 view_projection;
    glm::vec4 clip_per_unit;
};

struct BatchData {
    glm::vec2 uv_extent;
};

struct InstanceData {
    glm::vec3 centre;
    float opacity;
    float half_width;
    float half_height;
    float layer;
    float unused;
};

struct Batch {
    const VkDescriptorSet set;
    glm::vec2 uv_extent;
    effects::Blend blend;
    std::uint32_t first;
    std::uint32_t count;
};

VkPipelineColorBlendAttachmentState blending(effects::Blend blend) {
    VkPipelineColorBlendAttachmentState attachment{};
    attachment.blendEnable = VK_TRUE;
    switch (blend) {
    case effects::Blend::Alpha:
        attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    case effects::Blend::Additive:
        // The game's second factor is the alpha of its render target, which has none and so
        // reads as 1.
        attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        break;
    case effects::Blend::Multiply:
        attachment.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
        attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    }
    attachment.colorBlendOp = VK_BLEND_OP_ADD;
    // The alpha of the render target stays as it is.
    attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                                VK_COLOR_COMPONENT_A_BIT;
    return attachment;
}

} // namespace

BillboardRenderer::BillboardRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipelines(render_pass);
        VkSamplerCreateInfo sampler{};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.magFilter = VK_FILTER_LINEAR;
        sampler.minFilter = VK_FILTER_LINEAR;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.maxLod = VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(device_.handle(), &sampler, nullptr, &sampler_), "make a sampler");
        frame_data_ = Buffer(device, sizeof(FrameData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    } catch (...) {
        destroy();
        throw;
    }
}

BillboardRenderer::~BillboardRenderer() {
    destroy();
}

void BillboardRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    const auto device = device_.handle();
    textures_.clear();
    for (const auto pool : pools_) {
        vkDestroyDescriptorPool(device, pool, nullptr);
    }
    pools_.clear();
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device, sampler_, nullptr);
    }
    for (const auto pipeline : pipelines_) {
        if (pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline, nullptr);
        }
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, layout_, nullptr);
    }
    if (set_layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, set_layout_, nullptr);
    }
}

void BillboardRenderer::make_layouts() {
    std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo sets{};
    sets.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    sets.bindingCount = static_cast<std::uint32_t>(bindings.size());
    sets.pBindings = bindings.data();
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_),
          "create the descriptor set layout");

    VkPushConstantRange batch{};
    batch.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    batch.size = sizeof(BatchData);
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set_layout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &batch;
    check(vkCreatePipelineLayout(device_.handle(), &layout, nullptr, &layout_), "create the pipeline layout");
}

void BillboardRenderer::make_pipelines(VkRenderPass render_pass) {
    VkShaderModule vertex = VK_NULL_HANDLE;
    VkShaderModule fragment = VK_NULL_HANDLE;
    const auto let_go = [&]() {
        vkDestroyShaderModule(device_.handle(), vertex, nullptr);
        vkDestroyShaderModule(device_.handle(), fragment, nullptr);
    };
    try {
        vertex = make_shader(device_, vertex_code);
        fragment = make_shader(device_, fragment_code);
        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertex;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fragment;
        stages[1].pName = "main";

        // One instance per billboard: the vertex shader generates its four corners.
        const VkVertexInputBindingDescription binding{0, sizeof(InstanceData), VK_VERTEX_INPUT_RATE_INSTANCE};
        const std::array<VkVertexInputAttributeDescription, 2> attributes{{
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, centre)},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, half_width)},
        }};
        VkPipelineVertexInputStateCreateInfo input{};
        input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
        input.pVertexAttributeDescriptions = attributes.data();

        VkPipelineInputAssemblyStateCreateInfo assembly{};
        assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;

        VkPipelineViewportStateCreateInfo viewport{};
        viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo raster{};
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
        raster.lineWidth = 1.0F;

        VkPipelineMultisampleStateCreateInfo samples{};
        samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depth{};
        depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = VK_FALSE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        const std::array<VkDynamicState, 2> dynamic_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{};
        dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamic_states.size());
        dynamic.pDynamicStates = dynamic_states.data();

        for (std::size_t i = 0; i < pipelines_.size(); ++i) {
            const auto attachment = blending(static_cast<effects::Blend>(i));
            VkPipelineColorBlendStateCreateInfo blend{};
            blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
            blend.attachmentCount = 1;
            blend.pAttachments = &attachment;

            VkGraphicsPipelineCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
            info.stageCount = static_cast<std::uint32_t>(stages.size());
            info.pStages = stages.data();
            info.pVertexInputState = &input;
            info.pInputAssemblyState = &assembly;
            info.pViewportState = &viewport;
            info.pRasterizationState = &raster;
            info.pMultisampleState = &samples;
            info.pDepthStencilState = &depth;
            info.pColorBlendState = &blend;
            info.pDynamicState = &dynamic;
            info.layout = layout_;
            info.renderPass = render_pass;
            check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &pipelines_[i]),
                  "make a pipeline");
        }
    } catch (...) {
        let_go();
        throw;
    }
    let_go();
}

VkDescriptorSet BillboardRenderer::make_set(VkImageView view) {
    if (sets_made_ == pools_.size() * textures_a_pool) {
        const std::array<VkDescriptorPoolSize, 2> sizes{{
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, textures_a_pool},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, textures_a_pool},
        }};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = textures_a_pool;
        pool.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
        pool.pPoolSizes = sizes.data();
        VkDescriptorPool made = VK_NULL_HANDLE;
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &made), "create the descriptor pool");
        pools_.push_back(made);
    }
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pools_.back();
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &set_layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device_.handle(), &allocate, &set), "allocate a descriptor set");
    ++sets_made_;

    const VkDescriptorBufferInfo frame{frame_data_.handle(), 0, sizeof(FrameData)};
    const VkDescriptorImageInfo image{sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    std::array<VkWriteDescriptorSet, 2> writes{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &frame;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = set;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[1].pImageInfo = &image;
    vkUpdateDescriptorSets(device_.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

void BillboardRenderer::set_texture(std::uint16_t number, std::span<const formats::Image> frames) {
    if (has_texture(number)) {
        throw RenderError("the billboards have effect texture " + std::to_string(number) + " already");
    }
    Texture texture;
    texture.frames = upload_texture_array(device_, frames);
    texture.set = make_set(texture.frames.view());
    texture.count = static_cast<std::uint32_t>(frames.size());
    // The game's corners are at the first and the last texel of the texture, not past the last.
    const auto width = static_cast<float>(frames.front().width);
    const auto height = static_cast<float>(frames.front().height);
    texture.uv_extent = {(width - 1.0F) / width, (height - 1.0F) / height};
    textures_.emplace(number, std::move(texture));
}

void BillboardRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view,
                             std::span<const effects::Billboard> billboards) {
    drawn_ = 0;
    if (billboards.empty()) {
        return;
    }
    const auto& to_clip = view.view_projection;
    const double unit = view.world_unit;
    std::vector<InstanceData> instances;
    std::vector<Batch> batches;
    instances.reserve(billboards.size());
    for (const auto& billboard : billboards) {
        const auto texture = textures_.find(billboard.texture);
        if (texture == textures_.end() || billboard.frame >= texture->second.count) {
            continue;
        }
        const glm::vec3 centre(glm::dvec3(billboard.centre.x, billboard.centre.y, billboard.centre.z) * unit -
                               view.camera_position);
        const float depth = (to_clip[0][3] * centre.x + to_clip[1][3] * centre.y + to_clip[2][3] * centre.z +
                             to_clip[3][3]) / view.world_unit;
        if (depth < nearest || depth > farthest) {
            continue;
        }
        float opacity = billboard.opacity;
        if (billboard.fades_far_away && depth > farthest * fading_from) {
            opacity *= (farthest - depth) / (farthest * (1.0F - fading_from));
        }
        const VkDescriptorSet set = texture->second.set;
        if (batches.empty() || batches.back().set != set || batches.back().blend != billboard.blend) {
            batches.push_back({set, texture->second.uv_extent, billboard.blend,
                               static_cast<std::uint32_t>(instances.size()), 0});
        }
        ++batches.back().count;
        instances.push_back({centre, opacity, billboard.half_width * view.world_unit,
                             billboard.half_height * view.world_unit, static_cast<float>(billboard.frame), 0.0F});
    }
    if (instances.empty()) {
        return;
    }
    if (instances.size() > instance_capacity_) {
        device_.wait_idle();
        instance_capacity_ = std::max(instances.size() * 2, fewest_instances);
        instances_ = Buffer(device_, instance_capacity_ * sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    std::memcpy(instances_.data(), instances.data(), instances.size() * sizeof(InstanceData));

    FrameData frame{};
    frame.view_projection = to_clip;
    // The rows of a perspective projection that give x and y hold the camera's right and up axes,
    // each times how far a unit along it moves a vertex in clip space. Vulkan's y points down.
    frame.clip_per_unit = {glm::length(glm::vec3(to_clip[0][0], to_clip[1][0], to_clip[2][0])),
                           glm::length(glm::vec3(to_clip[0][1], to_clip[1][1], to_clip[2][1])), 0.0F, 0.0F};
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));

    const VkViewport viewport{
        0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    const VkBuffer buffer = instances_.handle();
    const VkDeviceSize from_the_start = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &from_the_start);
    VkPipeline bound = VK_NULL_HANDLE;
    for (const auto& batch : batches) {
        const VkPipeline pipeline = pipelines_[static_cast<std::size_t>(batch.blend)];
        if (pipeline != bound) {
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            bound = pipeline;
        }
        const BatchData constants{batch.uv_extent};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(constants), &constants);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &batch.set, 0, nullptr);
        vkCmdDraw(commands, 4, batch.count, 0, batch.first);
    }
    drawn_ = instances.size();
}

} // namespace odl::render
