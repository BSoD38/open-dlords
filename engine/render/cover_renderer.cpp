#include "engine/render/cover_renderer.h"

#include "engine/formats/mip_levels.h"
#include "engine/render/culling.h"
#include "engine/render/texture_upload.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "cover.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "cover.frag.inc"
};

// Out of 255: the alpha-test reference from which the game draws a pixel of a sprite.
constexpr std::uint8_t drawn_from = 40;
constexpr std::uint32_t kinds_a_pool = 32;
// The farthest the top of a sprite moves for each unit the wind sways it: along the view
// direction, when it is not displaced sideways.
constexpr double swayed_by = 1.5;

// cover_frame.glsl
struct FrameData {
    glm::mat4 view_projection;
    glm::vec4 side;
    glm::vec4 right;
    glm::vec4 ahead;
    glm::vec4 day;
    glm::vec4 fog_colour;
    glm::vec4 distances;
    glm::vec4 sway;
    GroundLightsData ground_lights;
};

struct BatchData {
    glm::vec3 origin;
    float sway;
    glm::vec2 shown;
};

// cover.vert
struct SpriteData {
    glm::vec3 place;
    float lead;
    float half_width;
    float half_height;
    float shade;
    float mirrored;
};

glm::dvec3 in_doubles(const formats::Vec3& place) {
    return {place.x, place.y, place.z};
}

glm::vec3 normalized_or(const glm::vec3& way, const glm::vec3& otherwise) {
    const float length = glm::length(way);
    return length > 0.0F ? way / length : otherwise;
}

} // namespace

CoverRenderer::CoverRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipeline(render_pass);
        VkSamplerCreateInfo sampler{};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.magFilter = VK_FILTER_LINEAR;
        sampler.minFilter = VK_FILTER_LINEAR;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler.maxLod = VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(device_.handle(), &sampler, nullptr, &sampler_), "make a sampler");
        frame_data_ = Buffer(device, sizeof(FrameData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    } catch (...) {
        destroy();
        throw;
    }
}

CoverRenderer::~CoverRenderer() {
    destroy();
}

void CoverRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    const auto device = device_.handle();
    kinds_.clear();
    blocks_.clear();
    for (const auto pool : pools_) {
        vkDestroyDescriptorPool(device, pool, nullptr);
    }
    pools_.clear();
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device, sampler_, nullptr);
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

void CoverRenderer::make_layouts() {
    std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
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
    batch.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    batch.size = sizeof(BatchData);
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set_layout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &batch;
    check(vkCreatePipelineLayout(device_.handle(), &layout, nullptr, &layout_), "create the pipeline layout");
}

void CoverRenderer::make_pipeline(VkRenderPass render_pass) {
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

        // One instance per sprite: the vertex shader generates its four corners.
        const VkVertexInputBindingDescription binding{0, sizeof(SpriteData), VK_VERTEX_INPUT_RATE_INSTANCE};
        const std::array<VkVertexInputAttributeDescription, 2> attributes{{
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteData, place)},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteData, half_width)},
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
        depth.depthWriteEnable = VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        // A sprite that does not fade outputs an alpha of 1, which blends as opaque.
        VkPipelineColorBlendAttachmentState attachment{};
        attachment.blendEnable = VK_TRUE;
        attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorBlendOp = VK_BLEND_OP_ADD;
        attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.alphaBlendOp = VK_BLEND_OP_ADD;
        attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                                    VK_COLOR_COMPONENT_A_BIT;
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
        let_go();
        throw;
    }
    let_go();
}

VkDescriptorSet CoverRenderer::make_set(VkImageView view) {
    if (sets_made_ == pools_.size() * kinds_a_pool) {
        const std::array<VkDescriptorPoolSize, 2> sizes{{
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kinds_a_pool},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kinds_a_pool},
        }};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = kinds_a_pool;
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

void CoverRenderer::set_kind(std::size_t number, const formats::Image& image, float sway) {
    if (has_kind(number)) {
        throw RenderError("the ground cover has sprite kind " + std::to_string(number) + " already");
    }
    Kind kind;
    // The game gives a sprite's texture one mip level, which shimmers in the distance: see
    // docs/systems/model-drawing.md#leaves.
    kind.image = upload_texture(device_, formats::alpha_tested_mip_levels(image, drawn_from));
    kind.set = make_set(kind.image.view());
    kind.sway = sway;
    // The game's corners are at the first and the last texel of the texture, not past the last.
    const auto width = static_cast<float>(image.width);
    const auto height = static_cast<float>(image.height);
    kind.uv_extent = {(width - 1.0F) / width, (height - 1.0F) / height};
    kinds_.emplace(number, std::move(kind));
}

void CoverRenderer::set_block(std::uint32_t number, std::span<const terrain::CoverSprite> sprites) {
    constexpr double block_size = formats::Terrain::block_size;
    Block block;
    block.origin = {static_cast<double>(number % formats::Terrain::blocks_per_side) * block_size, 0.0,
                    static_cast<double>(number / formats::Terrain::blocks_per_side) * block_size};
    block.low = glm::dvec3(std::numeric_limits<double>::max());
    block.high = glm::dvec3(std::numeric_limits<double>::lowest());

    std::vector<std::size_t> by_kind(sprites.size());
    for (std::size_t i = 0; i < sprites.size(); ++i) {
        by_kind[i] = i;
    }
    std::stable_sort(by_kind.begin(), by_kind.end(),
                     [&](std::size_t a, std::size_t b) { return sprites[a].kind < sprites[b].kind; });
    std::vector<SpriteData> data;
    data.reserve(sprites.size());
    for (const std::size_t i : by_kind) {
        const auto& sprite = sprites[i];
        const auto kind = kinds_.find(sprite.kind);
        if (kind == kinds_.end()) {
            throw RenderError("a sprite of block " + std::to_string(number) + " is of kind " +
                              std::to_string(sprite.kind) + ", which the ground cover was not given");
        }
        if (block.batches.empty() || block.batches.back().kind != sprite.kind) {
            block.batches.push_back({sprite.kind, static_cast<std::uint32_t>(data.size()), 0});
        }
        ++block.batches.back().count;
        const auto centre = in_doubles(sprite.position);
        data.push_back({glm::vec3(centre - block.origin), terrain::cover_phase_lead(sprite.position),
                        sprite.width * 0.5F, sprite.height * 0.5F, static_cast<float>(sprite.shade),
                        sprite.mirrored ? 1.0F : 0.0F});
        const glm::dvec3 half_extent(double{sprite.width} * 0.5, double{sprite.height} * 0.5,
                                     double{sprite.width} * 0.5);
        block.low = glm::min(block.low, centre - half_extent);
        block.high = glm::max(block.high, centre + half_extent);
        block.max_sway = std::max(block.max_sway, kind->second.sway);
    }
    block.count = static_cast<std::uint32_t>(data.size());
    if (!data.empty()) {
        block.sprites = device_local_buffer(device_, std::as_bytes(std::span(data)), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    blocks_.insert_or_assign(number, std::move(block));
}

void CoverRenderer::drop_block(std::uint32_t number) {
    blocks_.erase(number);
}

std::size_t CoverRenderer::sprite_count() const {
    std::size_t count = 0;
    for (const auto& block : blocks_) {
        count += block.second.count;
    }
    return count;
}

void CoverRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view) {
    visible_ = 0;
    if (!(view.draw_distance.fade_end > view.draw_distance.fade_start)) {
        return;
    }
    const auto& to_clip = view.view_projection;
    // The rows of a perspective projection: the camera's right axis, and its view direction.
    const glm::vec3 right = normalized_or({to_clip[0][0], to_clip[1][0], to_clip[2][0]}, {1.0F, 0.0F, 0.0F});
    const glm::vec3 ahead = normalized_or({to_clip[0][3], to_clip[1][3], to_clip[2][3]}, {0.0F, 0.0F, 0.0F});
    // The game orients a sprite by the camera's view direction projected onto the horizontal
    // plane (1.5C `0052ac20`).
    const glm::vec3 side = normalized_or({-ahead.z, 0.0F, ahead.x}, -right);

    FrameData frame{};
    frame.view_projection = to_clip;
    frame.side = glm::vec4(side, 0.0F);
    frame.right = glm::vec4(right, 0.0F);
    frame.ahead = glm::vec4(ahead, 0.0F);
    if (view.day) {
        frame.day = glm::vec4(glm::make_vec3(view.day->data()), 1.0F);
    }
    if (view.fog) {
        frame.fog_colour = glm::vec4(view.fog->colour, 1.0F);
        frame.distances.x = view.fog->start;
        frame.distances.y = view.fog->end;
    }
    frame.distances.z = view.draw_distance.fade_start;
    frame.distances.w = view.draw_distance.fade_end;
    frame.sway = glm::vec4(view.sway.amplitude, view.sway.phase, 0.0F, 0.0F);
    if (view.lights != nullptr) {
        frame.ground_lights = ground_lights_data(*view.lights, view.camera_position);
    }
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));

    bool bound = false;
    const double fade_end = view.draw_distance.fade_end;
    for (const auto& held : blocks_) {
        const auto& block = held.second;
        if (block.count == 0) {
            continue;
        }
        const double swayed = swayed_by * double{view.sway.amplitude} * double{block.max_sway};
        const glm::dvec3 low = block.low - swayed - view.camera_position;
        const glm::dvec3 high = block.high + swayed - view.camera_position;
        const glm::dvec3 nearest = glm::clamp(glm::dvec3(0.0), low, high);
        if (glm::dot(nearest, nearest) > fade_end * fade_end ||
            outside_frustum(to_clip, {glm::vec3(low), glm::vec3(high)})) {
            continue;
        }
        if (!bound) {
            const VkViewport viewport{
                0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
            const VkRect2D scissor{{0, 0}, extent};
            vkCmdSetViewport(commands, 0, 1, &viewport);
            vkCmdSetScissor(commands, 0, 1, &scissor);
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
            bound = true;
        }
        const VkBuffer sprites = block.sprites.handle();
        const VkDeviceSize from_the_start = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &sprites, &from_the_start);
        for (const auto& batch : block.batches) {
            const Kind& kind = kinds_.at(batch.kind);
            const BatchData constants{glm::vec3(block.origin - view.camera_position), kind.sway, kind.uv_extent};
            vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               sizeof(constants), &constants);
            vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &kind.set, 0, nullptr);
            vkCmdDraw(commands, 4, batch.count, 0, batch.first);
        }
        visible_ += block.count;
    }
}

} // namespace odl::render
