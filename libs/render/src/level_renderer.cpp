#include "odl/render/level_renderer.h"

#include "texture_upload.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "level.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "level.frag.inc"
};

static_assert(sizeof(level::Vertex) == 28);

struct FrameData {
    glm::mat4 to_clip;
    glm::vec2 lightmap_texel;
    float lightmap_shift;
    float textured;
    float lit;
};

bool fits_together(const level::LevelMesh& mesh, std::span<const std::vector<formats::Picture>> textures) {
    const auto vertex_count = mesh.vertices.size();
    if (std::any_of(mesh.indices.begin(), mesh.indices.end(),
                    [vertex_count](std::uint32_t index) { return index >= vertex_count; })) {
        return false;
    }
    const bool nothing_to_draw = mesh.batches.empty() || mesh.indices.empty();
    if (!nothing_to_draw && !can_upload(std::span(&mesh.lightmap, 1))) {
        return false;
    }
    return std::all_of(mesh.batches.begin(), mesh.batches.end(), [&](const level::Batch& batch) {
        return batch.index_count % 3 == 0 && batch.first_index <= mesh.indices.size() &&
               batch.index_count <= mesh.indices.size() - batch.first_index && batch.texture < textures.size() &&
               can_upload(textures[batch.texture]);
    });
}

} // namespace

LevelRenderer::LevelRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipeline(render_pass);
        make_samplers();
    } catch (...) {
        destroy();
        throw;
    }
}

LevelRenderer::~LevelRenderer() {
    destroy();
}

void LevelRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    unload();
    const auto device = device_.handle();
    for (const auto sampler : {sampler_, lightmap_sampler_}) {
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

void LevelRenderer::make_layouts() {
    std::array<VkDescriptorSetLayoutBinding, 2> pictures{};
    for (std::uint32_t binding = 0; binding < pictures.size(); ++binding) {
        pictures[binding].binding = binding;
        pictures[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        pictures[binding].descriptorCount = 1;
        pictures[binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo sets{};
    sets.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    sets.bindingCount = static_cast<std::uint32_t>(pictures.size());
    sets.pBindings = pictures.data();
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_), "lay out the shaders' data");

    VkPushConstantRange frame{};
    frame.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    frame.size = sizeof(FrameData);
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = 1;
    info.pSetLayouts = &set_layout_;
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &frame;
    check(vkCreatePipelineLayout(device_.handle(), &info, nullptr, &layout_), "lay out the pipelines");
}

void LevelRenderer::make_pipeline(VkRenderPass render_pass) {
    const auto vertex = make_shader(device_, vertex_code);
    VkShaderModule fragment = VK_NULL_HANDLE;
    const auto drop_shaders = [&] {
        vkDestroyShaderModule(device_.handle(), vertex, nullptr);
        vkDestroyShaderModule(device_.handle(), fragment, nullptr);
    };
    try {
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

        const VkVertexInputBindingDescription binding{0, sizeof(level::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const std::array<VkVertexInputAttributeDescription, 3> attributes{{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(level::Vertex, position)},
            {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(level::Vertex, texture_coordinates)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(level::Vertex, lightmap_coordinates)},
        }};
        VkPipelineVertexInputStateCreateInfo input{};
        input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
        input.pVertexAttributeDescriptions = attributes.data();

        VkPipelineInputAssemblyStateCreateInfo assembly{};
        assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewport{};
        viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo raster{};
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_BACK_BIT;
        raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
        raster.lineWidth = 1.0F;

        VkPipelineMultisampleStateCreateInfo samples{};
        samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depth{};
        depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkPipelineColorBlendAttachmentState attachment{};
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
        check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline_),
              "make a pipeline");
    } catch (...) {
        drop_shaders();
        throw;
    }
    drop_shaders();
}

void LevelRenderer::make_samplers() {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.maxLod = VK_LOD_CLAMP_NONE;
    // The game asks Direct3D for the most its device can do, whenever the device can do any.
    info.anisotropyEnable = device_.max_anisotropy() > 1.0F ? VK_TRUE : VK_FALSE;
    info.maxAnisotropy = device_.max_anisotropy();
    check(vkCreateSampler(device_.handle(), &info, nullptr, &sampler_), "make a sampler");

    VkSamplerCreateInfo light{};
    light.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    light.magFilter = VK_FILTER_LINEAR;
    light.minFilter = VK_FILTER_LINEAR;
    light.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    light.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    light.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    light.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device_.handle(), &light, nullptr, &lightmap_sampler_), "make a sampler");
}

void LevelRenderer::unload() {
    textures_.clear();
    lightmap_ = Image();
    batches_.clear();
    vertices_ = Buffer();
    indices_ = Buffer();
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_.handle(), pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
}

void LevelRenderer::load(const level::LevelMesh& mesh, std::span<const std::vector<formats::Picture>> textures) {
    if (!fits_together(mesh, textures)) {
        throw RenderError("a level whose parts do not fit together");
    }
    device_.wait_idle();
    unload();
    if (mesh.batches.empty() || mesh.indices.empty()) {
        return;
    }
    try {
        // Only the textures that a batch is drawn with are kept.
        std::vector<bool> used(textures.size(), false);
        for (const auto& batch : mesh.batches) {
            used[batch.texture] = true;
        }
        const auto sets = static_cast<std::uint32_t>(std::count(used.begin(), used.end(), true));
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * sets};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = sets;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &pool_), "make room for shader data");

        lightmap_ = upload_texture(device_, std::span(&mesh.lightmap, 1));
        const VkDescriptorImageInfo light{lightmap_sampler_, lightmap_.view(),
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        textures_.resize(textures.size());
        for (std::size_t i = 0; i < textures.size(); ++i) {
            if (!used[i]) {
                continue;
            }
            textures_[i].image = upload_texture(device_, textures[i]);
            VkDescriptorSetAllocateInfo allocate{};
            allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            allocate.descriptorPool = pool_;
            allocate.descriptorSetCount = 1;
            allocate.pSetLayouts = &set_layout_;
            check(vkAllocateDescriptorSets(device_.handle(), &allocate, &textures_[i].set), "make a set of shader data");
            const VkDescriptorImageInfo picture{sampler_, textures_[i].image.view(),
                                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            std::array<VkWriteDescriptorSet, 2> writes{};
            for (std::uint32_t binding = 0; binding < writes.size(); ++binding) {
                writes[binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[binding].dstSet = textures_[i].set;
                writes[binding].dstBinding = binding;
                writes[binding].descriptorCount = 1;
                writes[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[binding].pImageInfo = binding == 0 ? &picture : &light;
            }
            vkUpdateDescriptorSets(device_.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0,
                                   nullptr);
        }

        vertices_ = Buffer(device_, mesh.vertices.size() * sizeof(level::Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        indices_ = Buffer(device_, mesh.indices.size() * sizeof(std::uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        std::memcpy(vertices_.data(), mesh.vertices.data(), mesh.vertices.size() * sizeof(level::Vertex));
        std::memcpy(indices_.data(), mesh.indices.data(), mesh.indices.size() * sizeof(std::uint32_t));
        batches_ = mesh.batches;
    } catch (...) {
        unload();
        throw;
    }
}

void LevelRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
                         std::span<const glm::mat4> model_places) {
    if (batches_.empty()) {
        return;
    }
    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    const auto size = lightmap_.extent();
    const FrameData frame{to_clip, {1.0F / static_cast<float>(size.width), 1.0F / static_cast<float>(size.height)},
                          lightmap_shift, textured ? 1.0F : 0.0F, lit ? 1.0F : 0.0F};
    vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(frame),
                       &frame);
    const VkBuffer vertex_buffer = vertices_.handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &offset);
    vkCmdBindIndexBuffer(commands, indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    const glm::mat4* placed = nullptr;
    for (const auto& batch : batches_) {
        const glm::mat4* place = batch.model < model_places.size() ? &model_places[batch.model] : nullptr;
        if (place != placed) {
            const glm::mat4 model_to_clip = place != nullptr ? to_clip * *place : to_clip;
            vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               sizeof(model_to_clip), &model_to_clip);
            placed = place;
        }
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &textures_[batch.texture].set,
                                0, nullptr);
        vkCmdDrawIndexed(commands, batch.index_count, 1, batch.first_index, 0, 0);
    }
}

} // namespace odl::render
