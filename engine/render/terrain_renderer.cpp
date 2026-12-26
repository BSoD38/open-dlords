#include "engine/render/terrain_renderer.h"

#include "engine/formats/mip_levels.h"
#include "engine/render/texture_upload.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>

namespace odl::render {

namespace {

using formats::Terrain;
using terrain::GroundMesh;
using terrain::GroundPoint;
using terrain::WaterVertex;

constexpr std::uint32_t vertex_code[] = {
#include "terrain.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "terrain.frag.inc"
};
constexpr std::uint32_t water_vertex_code[] = {
#include "terrain_water.vert.inc"
};
constexpr std::uint32_t water_fragment_code[] = {
#include "terrain_water.frag.inc"
};

static_assert(sizeof(GroundPoint) == 12);
static_assert(sizeof(WaterVertex) == 20);
// terrain.vert positions a point by its vertex index, and reads what covers a tile in this layout.
static_assert(Terrain::points_per_side == 129 && Terrain::cell_size == 1024.0F);
static_assert(offsetof(GroundPoint, road) == offsetof(GroundPoint, texture) + 2 &&
              offsetof(GroundPoint, orientation) == offsetof(GroundPoint, texture) + 3);
static_assert(GroundPoint::mirrored == 4 && GroundPoint::road_shift == 3 && GroundPoint::no_road == 255);

constexpr std::size_t points_in_a_block = GroundMesh::points_per_side * GroundMesh::points_per_side;
constexpr std::size_t tiles_per_side = formats::TerrainQuadtree::tiles_per_side;

constexpr std::uint32_t textures_per_set = 2;

// As std140 lays out `Frame` of terrain_frame.glsl.
struct FrameData {
    glm::vec4 fog_colour{0.0F};
    glm::vec4 fog{0.0F};
    glm::vec4 day{0.0F};
    glm::vec4 water_day{0.0F};
    glm::vec4 shown{0.0F};
    glm::vec4 water{0.0F};
    GroundLightsData ground_lights;
};

// The ground's shaders read the first two of these alone.
struct BlockData {
    glm::mat4 to_clip;
    glm::vec4 from_camera;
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

template <typename Element>
Buffer buffer_of(const Device& device, std::span<const Element> elements, VkBufferUsageFlags usage) {
    return device_local_buffer(device, std::as_bytes(elements), usage);
}

BoundingBox bounding_box_around(std::span<const GroundPoint> points) {
    const auto [lowest, highest] = std::minmax_element(
        points.begin(), points.end(), [](const GroundPoint& a, const GroundPoint& b) { return a.height < b.height; });
    return {{0.0F, lowest->height, 0.0F}, {Terrain::block_size, highest->height, Terrain::block_size}};
}

BoundingBox bounding_box_around(std::span<const WaterVertex> vertices) {
    BoundingBox box{glm::vec3(std::numeric_limits<float>::max()), glm::vec3(std::numeric_limits<float>::lowest())};
    for (const auto& vertex : vertices) {
        const glm::vec3 at(vertex.position.x, vertex.position.y, vertex.position.z);
        box.low = glm::min(box.low, at);
        box.high = glm::max(box.high, at);
    }
    return box;
}

template <typename Covered>
bool every_tile(const GroundMesh& mesh, Covered&& covered) {
    for (std::size_t z = 0; z < tiles_per_side; ++z) {
        for (std::size_t x = 0; x < tiles_per_side; ++x) {
            if (!covered(mesh.tile(x, z))) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

TerrainRenderer::TerrainRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipelines(render_pass);
        make_samplers();
        make_frame_data();
        make_indices();
    } catch (...) {
        destroy();
        throw;
    }
}

TerrainRenderer::~TerrainRenderer() {
    destroy();
}

void TerrainRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    unload();
    const auto device = device_.handle();
    for (const auto sampler : {ground_sampler_, water_sampler_}) {
        if (sampler != VK_NULL_HANDLE) {
            vkDestroySampler(device, sampler, nullptr);
        }
    }
    for (const auto pipeline : {pipeline_, water_pipeline_}) {
        if (pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline, nullptr);
        }
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, layout_, nullptr);
    }
    if (frame_pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, frame_pool_, nullptr);
    }
    for (const auto layout : {set_layout_, frame_layout_}) {
        if (layout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, layout, nullptr);
        }
    }
}

void TerrainRenderer::make_layouts() {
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

    std::array<VkDescriptorSetLayoutBinding, textures_per_set> images{};
    for (std::uint32_t binding = 0; binding < images.size(); ++binding) {
        images[binding].binding = binding;
        images[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        images[binding].descriptorCount = 1;
        images[binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo sets{};
    sets.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    sets.bindingCount = textures_per_set;
    sets.pBindings = images.data();
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_),
          "create the descriptor set layout");

    VkPushConstantRange pushed{};
    pushed.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pushed.size = sizeof(BlockData);
    const std::array set_layouts{set_layout_, frame_layout_};
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = static_cast<std::uint32_t>(set_layouts.size());
    info.pSetLayouts = set_layouts.data();
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &pushed;
    check(vkCreatePipelineLayout(device_.handle(), &info, nullptr, &layout_), "create the pipeline layouts");
}

void TerrainRenderer::make_frame_data() {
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

void TerrainRenderer::make_indices() {
    indices_ = buffer_of<std::uint16_t>(device_, GroundMesh::indices(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    water_indices_ = buffer_of<std::uint16_t>(device_, GroundMesh::water_indices(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
}

// The ground and the water of a frame share one uniform buffer.
void TerrainRenderer::write_frame_data(const glm::dvec3& camera_position) {
    FrameData frame;
    if (fog) {
        frame.fog_colour = {fog->colour[0], fog->colour[1], fog->colour[2], 1.0F};
        frame.fog = {fog->wall_start, fog->wall_end, fog->start, fog->end};
    }
    frame.day = {day.ground[0], day.ground[1], day.ground[2], lit ? 1.0F : 0.0F};
    frame.water_day = {day.water[0], day.water[1], day.water[2], 0.0F};
    frame.shown = {textured ? 1.0F : 0.0F, roads ? 1.0F : 0.0F, texture_inset, 0.0F};
    const auto water = terrain::water_colour(255);
    frame.water = {static_cast<float>(water[0]), static_cast<float>(water[1]), static_cast<float>(water[2]), 0.0F};
    frame.ground_lights = ground_lights_data(lights, camera_position);
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));
}

void TerrainRenderer::make_pipelines(VkRenderPass render_pass) {
    // Water is double-sided and alpha-blended, and it writes depth.
    const auto make = [&](std::span<const std::uint32_t> vertex_shader, std::span<const std::uint32_t> fragment_shader,
                          bool water, VkPipeline& pipeline) {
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

            const VkVertexInputBindingDescription binding{
                0, static_cast<std::uint32_t>(water ? sizeof(WaterVertex) : sizeof(GroundPoint)),
                VK_VERTEX_INPUT_RATE_VERTEX};
            const std::array<VkVertexInputAttributeDescription, 3> ground_attributes{{
                {0, 0, VK_FORMAT_R32_SFLOAT, offsetof(GroundPoint, height)},
                {1, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(GroundPoint, noise)},
                {2, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(GroundPoint, texture)},
            }};
            const std::array<VkVertexInputAttributeDescription, 3> water_attributes{{
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WaterVertex, position)},
                {1, 0, VK_FORMAT_R32_SFLOAT, offsetof(WaterVertex, ground)},
                {2, 0, VK_FORMAT_R8_UINT, offsetof(WaterVertex, shade)},
            }};
            VkPipelineVertexInputStateCreateInfo input{};
            input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
            input.vertexBindingDescriptionCount = 1;
            input.pVertexBindingDescriptions = &binding;
            input.vertexAttributeDescriptionCount =
                static_cast<std::uint32_t>(water ? water_attributes.size() : ground_attributes.size());
            input.pVertexAttributeDescriptions = water ? water_attributes.data() : ground_attributes.data();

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
            info.layout = layout_;
            info.renderPass = render_pass;
            check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline),
                  "make a pipeline");
        } catch (...) {
            drop_shaders();
            throw;
        }
        drop_shaders();
    };
    make(vertex_code, fragment_code, false, pipeline_);
    make(water_vertex_code, water_fragment_code, true, water_pipeline_);
}

void TerrainRenderer::make_samplers() {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.maxLod = VK_LOD_CLAMP_NONE;
    // The game asks Direct3D for the device's maximum anisotropy, whenever it supports any.
    info.anisotropyEnable = device_.max_anisotropy() > 1.0F ? VK_TRUE : VK_FALSE;
    info.maxAnisotropy = device_.max_anisotropy();
    // A tile samples its own texture up to its edges, without wrapping to the opposite edge.
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device_.handle(), &info, nullptr, &ground_sampler_), "make a sampler");
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    check(vkCreateSampler(device_.handle(), &info, nullptr, &water_sampler_), "make a sampler");
}

void TerrainRenderer::unload() {
    blocks_.clear();
    textures_set_.clear();
    ground_ = Image();
    roads_ = Image();
    waves_ = Image();
    mirrored_ = Image();
    ground_set_ = VK_NULL_HANDLE;
    water_set_ = VK_NULL_HANDLE;
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_.handle(), pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
}

VkDescriptorSet TerrainRenderer::make_set(VkDescriptorSetLayout layout,
                                          std::span<const VkDescriptorImageInfo> images) {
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

void TerrainRenderer::load(const Textures& images) {
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device_.physical(), &properties);
    if (images.texture_count == 0 || images.texture_count > properties.limits.maxImageArrayLayers ||
        images.roads.size() > properties.limits.maxImageArrayLayers) {
        throw RenderError("terrain with no textures, or with more than the device's texture arrays hold");
    }
    device_.wait_idle();
    unload();
    try {
        constexpr std::uint32_t sets = 2;
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets * textures_per_set};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = sets;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &pool_), "create the descriptor pool");

        ground_ = make_rgb565_texture_array(device_, images.texture_size, images.texture_count);
        // Where no piece of road was given, one transparent pixel stands in for them all.
        const formats::Image nothing{1, 1, true, std::vector<std::byte>(4)};
        roads_ = upload_texture_array(device_, images.roads.empty() ? std::span(&nothing, 1) : images.roads);
        const auto shown = [](VkSampler sampler, const Image& image) {
            return VkDescriptorImageInfo{sampler, image.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        };
        ground_set_ =
            make_set(set_layout_, std::array{shown(ground_sampler_, ground_), shown(ground_sampler_, roads_)});
        if (images.water != nullptr) {
            const auto& waves = images.water->bump_map;
            waves_ = upload_rg8_snorm(device_, {waves.width, waves.height}, waves.slopes);
            mirrored_ = upload_texture(device_, formats::mip_levels(images.water->reflection));
            water_set_ =
                make_set(set_layout_, std::array{shown(water_sampler_, waves_), shown(water_sampler_, mirrored_)});
        }
        textures_set_.assign(images.texture_count, false);
    } catch (...) {
        unload();
        throw;
    }
}

bool TerrainRenderer::has_texture(std::uint32_t number) const {
    return number < textures_set_.size() && textures_set_[number];
}

void TerrainRenderer::set_texture(std::uint32_t number, std::span<const std::vector<std::uint16_t>> levels) {
    if (number >= textures_set_.size()) {
        throw RenderError("a texture that the terrain was not loaded with");
    }
    fill_rgb565(device_, ground_, number, levels);
    textures_set_[number] = true;
}

void TerrainRenderer::set_texture(std::uint32_t number, std::span<const std::uint16_t> pixels) {
    const auto side = ground_.extent().width;
    if (number >= textures_set_.size() || pixels.size() != std::size_t{side} * side) {
        throw RenderError("a texture that does not fit the terrain it was loaded with");
    }
    set_texture(number, terrain::ground_mip_levels(pixels));
}

void TerrainRenderer::set_block(std::uint32_t number, const glm::dvec3& origin, const GroundMesh& mesh) {
    const bool with_ground = !mesh.points.empty();
    const bool whole = (!with_ground || mesh.points.size() == points_in_a_block) &&
                       mesh.water.size() % GroundMesh::vertices_per_water_quad == 0;
    const std::size_t sheets = mesh.water.size() / GroundMesh::vertices_per_water_quad;
    const bool fits = sheets * GroundMesh::indices_per_water_quad * sizeof(std::uint16_t) <= water_indices_.size();
    if (!whole || !fits ||
        (with_ground && !every_tile(mesh, [this](const GroundPoint& tile) { return has_texture(tile.texture); }))) {
        throw RenderError("a block of terrain that does not fit what was loaded");
    }
    Block block;
    block.origin = origin;
    if (with_ground) {
        block.vertices = buffer_of<GroundPoint>(device_, mesh.points, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        block.index_count = static_cast<std::uint32_t>(indices_.size() / sizeof(std::uint16_t));
        block.ground_bounds = bounding_box_around(mesh.points);
    }
    if (sheets != 0) {
        block.water = buffer_of<WaterVertex>(device_, mesh.water, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        block.water_index_count = static_cast<std::uint32_t>(sheets * GroundMesh::indices_per_water_quad);
        block.water_bounds = bounding_box_around(mesh.water);
    }
    blocks_.insert_or_assign(number, std::move(block));
}

void TerrainRenderer::drop_block(std::uint32_t number) {
    blocks_.erase(number);
}

void TerrainRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
                           const glm::dvec3& camera_position) {
    visible_blocks_ = 0;
    if (ground_set_ == VK_NULL_HANDLE || blocks_.empty()) {
        return;
    }
    write_frame_data(camera_position);
    draw_on_all_of(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    const std::array sets{ground_set_, frame_set_};
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0,
                            static_cast<std::uint32_t>(sets.size()), sets.data(), 0, nullptr);
    vkCmdBindIndexBuffer(commands, indices_.handle(), 0, VK_INDEX_TYPE_UINT16);
    for (const auto& [number, block] : blocks_) {
        if (block.index_count == 0) {
            continue;
        }
        const glm::vec3 from_camera(block.origin - camera_position);
        const glm::mat4 to_clip = view_projection * glm::translate(glm::mat4(1.0F), from_camera);
        if (outside_frustum(to_clip, block.ground_bounds)) {
            continue;
        }
        ++visible_blocks_;
        const BlockData data{to_clip, glm::vec4(from_camera, 0.0F), {}, {}};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           offsetof(BlockData, slide), &data);
        const VkBuffer vertex_buffer = block.vertices.handle();
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &offset);
        vkCmdDrawIndexed(commands, block.index_count, 1, 0, 0, 0);
    }
}

void TerrainRenderer::draw_water(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
                                 const glm::dvec3& camera_position, const level::WaterMotion& motion) {
    if (water_set_ == VK_NULL_HANDLE || blocks_.empty()) {
        return;
    }
    write_frame_data(camera_position);
    draw_on_all_of(commands, extent);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, water_pipeline_);
    const std::array sets{water_set_, frame_set_};
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0,
                            static_cast<std::uint32_t>(sets.size()), sets.data(), 0, nullptr);
    vkCmdBindIndexBuffer(commands, water_indices_.handle(), 0, VK_INDEX_TYPE_UINT16);
    for (const auto& [number, block] : blocks_) {
        if (block.water_index_count == 0) {
            continue;
        }
        const glm::vec3 from_camera(block.origin - camera_position);
        const glm::mat4 to_clip = view_projection * glm::translate(glm::mat4(1.0F), from_camera);
        if (outside_frustum(to_clip, block.water_bounds)) {
            continue;
        }
        const BlockData data{to_clip,
                             glm::vec4(from_camera, 0.0F),
                             {motion.scroll[0], motion.scroll[1]},
                             {motion.rotation[0], motion.rotation[1]}};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(data), &data);
        const VkBuffer vertex_buffer = block.water.handle();
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &offset);
        vkCmdDrawIndexed(commands, block.water_index_count, 1, 0, 0, 0);
    }
}

} // namespace odl::render
