#include "engine/render/level_renderer.h"

#include "engine/formats/mip_levels.h"
#include "engine/render/texture_upload.h"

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
constexpr std::uint32_t water_vertex_code[] = {
#include "water.vert.inc"
};
constexpr std::uint32_t water_fragment_code[] = {
#include "water.frag.inc"
};

static_assert(sizeof(level::Vertex) == 44);

constexpr std::uint32_t wall_textures = 2;
constexpr std::uint32_t water_textures = 3;

struct LightData {
    glm::vec4 place;
    glm::vec4 colour;
};

// As std140 lays out `Frame` of level_frame.glsl.
struct FrameData {
    glm::vec4 fog_colour{0.0F};
    glm::vec4 fog{0.0F};
    glm::vec2 lightmap_texel{0.0F};
    float lightmap_offset = 0;
    float textured = 0;
    float lit = 0;
    std::uint32_t light_count = 0;
    std::array<std::uint32_t, 2> unused{};
    std::array<LightData, level::max_moving_lights> lights{};
};

static_assert(offsetof(FrameData, lights) == 64);
static_assert(sizeof(FrameData) == 64 + 32 * level::max_moving_lights);

struct ModelData {
    glm::mat4 to_clip;
    glm::mat4 place;
};

struct WaterData {
    glm::mat4 to_clip;
    glm::vec4 camera_position;
    glm::vec2 slide;
    glm::vec2 turn;
};

void draw_on_all_of(VkCommandBuffer commands, VkExtent2D extent) {
    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height),
                              0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
}

bool in_the_mesh(const level::LevelMesh& mesh, std::uint32_t first_index, std::uint32_t index_count) {
    return index_count % 3 == 0 && first_index <= mesh.indices.size() &&
           index_count <= mesh.indices.size() - first_index;
}

bool nothing_to_draw(const level::LevelMesh& mesh, const level::WaterTextures* water) {
    const bool no_water = water == nullptr || mesh.water_index_count == 0;
    return mesh.indices.empty() || (mesh.batches.empty() && no_water);
}

bool fits_together(const level::LevelMesh& mesh, std::span<const std::vector<formats::Image>> textures,
                   const level::WaterTextures* water) {
    const auto vertex_count = mesh.vertices.size();
    if (std::any_of(mesh.indices.begin(), mesh.indices.end(),
                    [vertex_count](std::uint32_t index) { return index >= vertex_count; })) {
        return false;
    }
    if (!nothing_to_draw(mesh, water) && !can_upload(std::span(&mesh.lightmap, 1))) {
        return false;
    }
    if (!in_the_mesh(mesh, mesh.first_water_index, mesh.water_index_count)) {
        return false;
    }
    if (water != nullptr && mesh.water_index_count != 0) {
        const auto& waves = water->bump_map;
        const bool sound_waves = waves.width != 0 && waves.height != 0 &&
            waves.width <= formats::Image::max_dimension &&
                                 waves.height <= formats::Image::max_dimension &&
                                 waves.slopes.size() == std::size_t{waves.width} * waves.height * 2;
        if (!sound_waves || !can_upload(std::span(&water->reflection, 1))) {
            return false;
        }
    }
    return std::all_of(mesh.batches.begin(), mesh.batches.end(), [&](const level::Batch& batch) {
        return in_the_mesh(mesh, batch.first_index, batch.index_count) && batch.texture < textures.size() &&
               can_upload(textures[batch.texture]);
    });
}

} // namespace

LevelRenderer::LevelRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipelines(render_pass);
        make_samplers();
        make_frame_data();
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
    for (const auto pipeline : {pipeline_, water_pipeline_}) {
        if (pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline, nullptr);
        }
    }
    for (const auto layout : {layout_, water_layout_}) {
        if (layout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, layout, nullptr);
        }
    }
    if (frame_pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, frame_pool_, nullptr);
    }
    for (const auto layout : {set_layout_, water_set_layout_, frame_layout_}) {
        if (layout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, layout, nullptr);
        }
    }
}

void LevelRenderer::make_layouts() {
    VkDescriptorSetLayoutBinding frame_data{};
    frame_data.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    frame_data.descriptorCount = 1;
    frame_data.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo frame_sets{};
    frame_sets.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    frame_sets.bindingCount = 1;
    frame_sets.pBindings = &frame_data;
    check(vkCreateDescriptorSetLayout(device_.handle(), &frame_sets, nullptr, &frame_layout_),
          "create the descriptor set layout");

    const auto lay_out = [this](std::uint32_t texture_count, std::uint32_t pushed_size,
                                VkDescriptorSetLayout& set_layout, VkPipelineLayout& layout) {
        std::vector<VkDescriptorSetLayoutBinding> images(texture_count);
        for (std::uint32_t binding = 0; binding < images.size(); ++binding) {
            images[binding].binding = binding;
            images[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            images[binding].descriptorCount = 1;
            images[binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        VkDescriptorSetLayoutCreateInfo sets{};
        sets.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        sets.bindingCount = texture_count;
        sets.pBindings = images.data();
        check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout),
              "create the descriptor set layout");

        VkPushConstantRange pushed{};
        pushed.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pushed.size = pushed_size;
        const std::array set_layouts{set_layout, frame_layout_};
        VkPipelineLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        info.setLayoutCount = static_cast<std::uint32_t>(set_layouts.size());
        info.pSetLayouts = set_layouts.data();
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &pushed;
        check(vkCreatePipelineLayout(device_.handle(), &info, nullptr, &layout), "create the pipeline layouts");
    };
    lay_out(wall_textures, sizeof(ModelData), set_layout_, layout_);
    lay_out(water_textures, sizeof(WaterData), water_set_layout_, water_layout_);
}

void LevelRenderer::make_frame_data() {
    frame_data_ = Buffer(device_, sizeof(FrameData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = 1;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &frame_pool_), "create the descriptor pool");
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = frame_pool_;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &frame_layout_;
    check(vkAllocateDescriptorSets(device_.handle(), &allocate, &frame_set_), "allocate a descriptor set");
    const VkDescriptorBufferInfo buffer{frame_data_.handle(), 0, sizeof(FrameData)};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = frame_set_;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pBufferInfo = &buffer;
    vkUpdateDescriptorSets(device_.handle(), 1, &write, 0, nullptr);
}

// The walls and the water of a frame share one uniform buffer.
void LevelRenderer::write_frame_data() {
    FrameData frame;
    if (fog) {
        frame.fog_colour = {fog->colour[0], fog->colour[1], fog->colour[2], 1.0F};
        frame.fog = {fog->wall_start, fog->wall_end, fog->start, fog->end};
    }
    const auto size = lightmap_.extent();
    frame.lightmap_texel = {1.0F / static_cast<float>(size.width), 1.0F / static_cast<float>(size.height)};
    frame.lightmap_offset = lightmap_offset;
    frame.textured = textured ? 1.0F : 0.0F;
    frame.lit = lit ? 1.0F : 0.0F;
    frame.light_count = static_cast<std::uint32_t>(std::min(lights.size(), level::max_moving_lights));
    for (std::size_t i = 0; i < frame.light_count; ++i) {
        const auto& light = lights[i];
        frame.lights[i] = {{light.position.x, light.position.y, light.position.z, light.radius},
                           {light.colour[0], light.colour[1], light.colour[2], light.extra}};
    }
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));
}

void LevelRenderer::make_pipelines(VkRenderPass render_pass) {
    // Water is double-sided and alpha-blended, and it writes depth.
    const auto make = [&](std::span<const std::uint32_t> vertex_shader, std::span<const std::uint32_t> fragment_shader,
                          VkPipelineLayout layout, bool water, VkPipeline& pipeline) {
        const auto vertex = make_shader(device_, vertex_shader);
        VkShaderModule fragment = VK_NULL_HANDLE;
        const auto drop_shaders = [&] {
            vkDestroyShaderModule(device_.handle(), vertex, nullptr);
            vkDestroyShaderModule(device_.handle(), fragment, nullptr);
        };
        try {
            fragment = make_shader(device_, fragment_shader);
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
            const std::array<VkVertexInputAttributeDescription, 5> attributes{{
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(level::Vertex, position)},
                {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(level::Vertex, texture_coordinates)},
                {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(level::Vertex, lightmap_coordinates)},
                {3, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(level::Vertex, normal)},
                {4, 0, VK_FORMAT_R16G16_UINT, offsetof(level::Vertex, lightmap_axes)},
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
            raster.cullMode = water ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
            raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
            raster.lineWidth = 1.0F;

            VkPipelineMultisampleStateCreateInfo samples{};
            samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
            samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

            VkPipelineDepthStencilStateCreateInfo depth{};
            depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
            depth.depthTestEnable = VK_TRUE;
            depth.depthWriteEnable = VK_TRUE;
            depth.depthCompareOp = water ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_LESS_OR_EQUAL;

            VkPipelineColorBlendAttachmentState attachment{};
            attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                                        VK_COLOR_COMPONENT_A_BIT;
            if (water) {
                attachment.blendEnable = VK_TRUE;
                attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                attachment.colorBlendOp = VK_BLEND_OP_ADD;
                attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                attachment.alphaBlendOp = VK_BLEND_OP_ADD;
            }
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
            info.layout = layout;
            info.renderPass = render_pass;
            check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline),
                  "make a pipeline");
        } catch (...) {
            drop_shaders();
            throw;
        }
        drop_shaders();
    };
    make(vertex_code, fragment_code, layout_, false, pipeline_);
    make(water_vertex_code, water_fragment_code, water_layout_, true, water_pipeline_);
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
    // The game asks Direct3D for the device's maximum anisotropy, whenever it supports any.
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
    waves_ = Image();
    mirrored_ = Image();
    water_set_ = VK_NULL_HANDLE;
    first_water_index_ = 0;
    water_index_count_ = 0;
    vertices_ = Buffer();
    indices_ = Buffer();
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_.handle(), pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
}

VkDescriptorSet LevelRenderer::make_set(VkDescriptorSetLayout layout, std::span<const VkDescriptorImageInfo> images) {
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pool_;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device_.handle(), &allocate, &set), "allocate a descriptor set");
    std::vector<VkWriteDescriptorSet> writes(images.size());
    for (std::uint32_t binding = 0; binding < writes.size(); ++binding) {
        writes[binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[binding].dstSet = set;
        writes[binding].dstBinding = binding;
        writes[binding].descriptorCount = 1;
        writes[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[binding].pImageInfo = &images[binding];
    }
    vkUpdateDescriptorSets(device_.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

void LevelRenderer::load(const level::LevelMesh& mesh, std::span<const std::vector<formats::Image>> textures,
                         const level::WaterTextures* water) {
    if (!fits_together(mesh, textures, water)) {
        throw RenderError("a level whose parts do not fit together");
    }
    device_.wait_idle();
    unload();
    if (nothing_to_draw(mesh, water)) {
        return;
    }
    const bool with_water = water != nullptr && mesh.water_index_count != 0;
    try {
        // Only the textures that a batch uses are uploaded.
        std::vector<bool> used(textures.size(), false);
        for (const auto& batch : mesh.batches) {
            used[batch.texture] = true;
        }
        const auto wall_sets = static_cast<std::uint32_t>(std::count(used.begin(), used.end(), true));
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                        wall_textures * wall_sets + water_textures};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = wall_sets + 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &pool_), "create the descriptor pool");

        lightmap_ = upload_texture(device_, std::span(&mesh.lightmap, 1));
        const VkDescriptorImageInfo light{lightmap_sampler_, lightmap_.view(),
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        textures_.resize(textures.size());
        for (std::size_t i = 0; i < textures.size(); ++i) {
            if (!used[i]) {
                continue;
            }
            textures_[i].image = upload_texture(device_, textures[i]);
            const VkDescriptorImageInfo image{sampler_, textures_[i].image.view(),
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            textures_[i].set = make_set(set_layout_, std::array{image, light});
        }
        if (with_water) {
            waves_ = upload_rg8_snorm(device_, {water->bump_map.width, water->bump_map.height}, water->bump_map.slopes);
            mirrored_ = upload_texture(device_, formats::mip_levels(water->reflection));
            const VkDescriptorImageInfo waves{sampler_, waves_.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkDescriptorImageInfo mirrored{sampler_, mirrored_.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            water_set_ = make_set(water_set_layout_, std::array{waves, mirrored, light});
            first_water_index_ = mesh.first_water_index;
            water_index_count_ = mesh.water_index_count;
        }

        vertices_ = device_local_buffer(device_, std::as_bytes(std::span(mesh.vertices)),
                                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        indices_ = device_local_buffer(device_, std::as_bytes(std::span(mesh.indices)),
                                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        batches_ = mesh.batches;
    } catch (...) {
        unload();
        throw;
    }
}

void LevelRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
                         std::span<const glm::mat4> model_transforms) {
    if (batches_.empty()) {
        return;
    }
    write_frame_data();
    draw_on_all_of(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &frame_set_, 0, nullptr);
    const VkBuffer vertex_buffer = vertices_.handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &offset);
    vkCmdBindIndexBuffer(commands, indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    const glm::mat4 as_in_the_file(1.0F);
    const glm::mat4* placed = nullptr;
    for (const auto& batch : batches_) {
        const glm::mat4* place = batch.model < model_transforms.size() ? &model_transforms[batch.model]
                                                                       : &as_in_the_file;
        if (place != placed) {
            const ModelData model{to_clip, *place};
            vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               sizeof(model), &model);
            placed = place;
        }
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &textures_[batch.texture].set,
                                0, nullptr);
        vkCmdDrawIndexed(commands, batch.index_count, 1, batch.first_index, 0, 0);
    }
}

void LevelRenderer::draw_water(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& to_clip,
                               const glm::vec3& camera_position, const level::WaterMotion& motion) {
    if (water_set_ == VK_NULL_HANDLE) {
        return;
    }
    write_frame_data();
    draw_on_all_of(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, water_pipeline_);
    const WaterData water{to_clip,
                          glm::vec4(camera_position, 1.0F),
                          {motion.scroll[0], motion.scroll[1]},
                          {motion.rotation[0], motion.rotation[1]}};
    vkCmdPushConstants(commands, water_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(water), &water);
    const VkBuffer vertex_buffer = vertices_.handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &offset);
    vkCmdBindIndexBuffer(commands, indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    const std::array sets{water_set_, frame_set_};
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, water_layout_, 0,
                            static_cast<std::uint32_t>(sets.size()), sets.data(), 0, nullptr);
    vkCmdDrawIndexed(commands, water_index_count_, 1, first_water_index_, 0, 0);
}

} // namespace odl::render
