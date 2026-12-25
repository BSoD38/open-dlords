#include "engine/render/sky_renderer.h"

#include "engine/render/texture_upload.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

namespace odl::render {

namespace {

constexpr std::uint32_t star_vertex_code[] = {
#include "sky_stars.vert.inc"
};
constexpr std::uint32_t star_fragment_code[] = {
#include "sky_stars.frag.inc"
};
constexpr std::uint32_t quad_vertex_code[] = {
#include "sky_quad.vert.inc"
};
constexpr std::uint32_t quad_fragment_code[] = {
#include "sky_quad.frag.inc"
};
constexpr std::uint32_t dome_vertex_code[] = {
#include "sky_dome.vert.inc"
};
constexpr std::uint32_t dome_fragment_code[] = {
#include "sky_dome.frag.inc"
};

constexpr std::uint32_t lines_to_a_star_pixel = 720;
constexpr double clock_parts_a_twinkle = 256.0;
constexpr float whole = 255.0F;
constexpr std::size_t vertices_per_quad = 6;
// The texture index after the two of the clouds: sky_quad.frag.
constexpr float moon_texture = 2.0F;

// sky_stars.vert
struct StarFrame {
    glm::mat4 view_projection;
    glm::vec4 fog;
    glm::vec2 extent;
    float size;
    std::uint32_t clock;
};

struct StarData {
    glm::vec3 direction;
    float brightness;
};

// sky_dome.vert
struct DomeFrame {
    glm::mat4 view_projection;
    glm::vec4 viewer;
    glm::vec4 light;
    glm::vec4 colour;
};

static_assert(sizeof(model::Vertex) == 8 * sizeof(float));

// sky_quad.vert
struct Corner {
    glm::vec4 position_and_texture;
    glm::vec2 coordinates;
    glm::vec4 light;
};

glm::vec3 normalized_or(const glm::vec3& way, const glm::vec3& otherwise) {
    const float length = glm::length(way);
    return length > 0.0F ? way / length : otherwise;
}

formats::Vec3 plain(const glm::vec3& v) {
    return {v.x, v.y, v.z};
}

void add_quad(std::vector<Corner>& corners, const std::array<formats::Vec3, 4>& places, float image,
              const glm::vec4& light) {
    for (const std::size_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
        const auto& place = places[corner];
        corners.push_back({{place.x, place.y, place.z, image},
                           {sky::quad_texture_coordinates[corner][0], sky::quad_texture_coordinates[corner][1]},
                           light});
    }
}

VkPipelineShaderStageCreateInfo stage_of(VkShaderStageFlagBits stage, VkShaderModule module) {
    VkPipelineShaderStageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage = stage;
    info.module = module;
    info.pName = "main";
    return info;
}

} // namespace

std::uint32_t SkyRenderer::star_size(std::uint32_t height) {
    return std::max(1U, height / lines_to_a_star_pixel);
}

SkyRenderer::SkyRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipelines(render_pass);
        VkSamplerCreateInfo sampler{};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler.magFilter = VK_FILTER_LINEAR;
        sampler.minFilter = VK_FILTER_LINEAR;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        // The game sets no address mode, so a texture wraps at its edges.
        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        check(vkCreateSampler(device_.handle(), &sampler, nullptr, &sampler_), "make a sampler");
        const std::array<VkDescriptorPoolSize, 1> sizes{{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6}}};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = 2;
        pool.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
        pool.pPoolSizes = sizes.data();
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &pool_), "create the descriptor pool");
        corners_ = Buffer(device, (sky::Clouds::count + 1) * vertices_per_quad * sizeof(Corner),
                          VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        set_textures({});
    } catch (...) {
        destroy();
        throw;
    }
}

SkyRenderer::~SkyRenderer() {
    destroy();
}

void SkyRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    const auto device = device_.handle();
    for (const auto pool : {pool_, dome_pool_}) {
        if (pool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device, pool, nullptr);
        }
    }
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device, sampler_, nullptr);
    }
    for (const auto pipeline : {star_pipeline_, quad_pipeline_, dome_pipeline_}) {
        if (pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline, nullptr);
        }
    }
    for (const auto layout : {star_layout_, quad_layout_, dome_layout_}) {
        if (layout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, layout, nullptr);
        }
    }
    for (const auto layout : {set_layout_, dome_set_layout_}) {
        if (layout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, layout, nullptr);
        }
    }
}

void SkyRenderer::make_layouts() {
    std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
    for (std::uint32_t i = 0; i < bindings.size(); ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo sets{};
    sets.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    sets.bindingCount = static_cast<std::uint32_t>(bindings.size());
    sets.pBindings = bindings.data();
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_),
          "create the descriptor set layout");

    VkPushConstantRange frame{};
    frame.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    frame.size = sizeof(StarFrame);
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &frame;
    check(vkCreatePipelineLayout(device_.handle(), &layout, nullptr, &star_layout_), "create the pipeline layout");

    frame.size = sizeof(glm::mat4);
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set_layout_;
    check(vkCreatePipelineLayout(device_.handle(), &layout, nullptr, &quad_layout_), "create the pipeline layout");

    sets.bindingCount = 1;
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &dome_set_layout_),
          "create the descriptor set layout");
    frame.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    frame.size = sizeof(DomeFrame);
    layout.pSetLayouts = &dome_set_layout_;
    check(vkCreatePipelineLayout(device_.handle(), &layout, nullptr, &dome_layout_), "create the pipeline layout");
}

void SkyRenderer::make_pipelines(VkRenderPass render_pass) {
    std::array<VkShaderModule, 6> shaders{};
    const auto let_go = [&]() {
        for (const auto shader : shaders) {
            vkDestroyShaderModule(device_.handle(), shader, nullptr);
        }
    };
    try {
        shaders = {make_shader(device_, star_vertex_code), make_shader(device_, star_fragment_code),
                   make_shader(device_, quad_vertex_code), make_shader(device_, quad_fragment_code),
                   make_shader(device_, dome_vertex_code), make_shader(device_, dome_fragment_code)};

        VkPipelineInputAssemblyStateCreateInfo assembly{};
        assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;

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

        VkPipelineColorBlendAttachmentState attachment{};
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

        VkPipelineVertexInputStateCreateInfo input{};
        input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        input.vertexBindingDescriptionCount = 1;

        VkGraphicsPipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        info.stageCount = 2;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blend;
        info.pDynamicState = &dynamic;
        info.renderPass = render_pass;

        const std::array<VkPipelineShaderStageCreateInfo, 2> star_stages{
            stage_of(VK_SHADER_STAGE_VERTEX_BIT, shaders[0]), stage_of(VK_SHADER_STAGE_FRAGMENT_BIT, shaders[1])};
        const VkVertexInputBindingDescription star_binding{0, sizeof(StarData), VK_VERTEX_INPUT_RATE_INSTANCE};
        const VkVertexInputAttributeDescription star_attribute{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        input.pVertexBindingDescriptions = &star_binding;
        input.vertexAttributeDescriptionCount = 1;
        input.pVertexAttributeDescriptions = &star_attribute;
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        attachment.blendEnable = VK_FALSE;
        info.pStages = star_stages.data();
        info.layout = star_layout_;
        check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &star_pipeline_),
              "make a pipeline");

        const std::array<VkPipelineShaderStageCreateInfo, 2> quad_stages{
            stage_of(VK_SHADER_STAGE_VERTEX_BIT, shaders[2]), stage_of(VK_SHADER_STAGE_FRAGMENT_BIT, shaders[3])};
        const VkVertexInputBindingDescription corner_binding{0, sizeof(Corner), VK_VERTEX_INPUT_RATE_VERTEX};
        const std::array<VkVertexInputAttributeDescription, 3> corner_attributes{{
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Corner, position_and_texture)},
            {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Corner, coordinates)},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Corner, light)},
        }};
        input.pVertexBindingDescriptions = &corner_binding;
        input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(corner_attributes.size());
        input.pVertexAttributeDescriptions = corner_attributes.data();
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        attachment.blendEnable = VK_TRUE;
        info.pStages = quad_stages.data();
        info.layout = quad_layout_;
        check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &quad_pipeline_),
              "make a pipeline");

        const std::array<VkPipelineShaderStageCreateInfo, 2> dome_stages{
            stage_of(VK_SHADER_STAGE_VERTEX_BIT, shaders[4]), stage_of(VK_SHADER_STAGE_FRAGMENT_BIT, shaders[5])};
        const VkVertexInputBindingDescription dome_binding{0, sizeof(model::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const std::array<VkVertexInputAttributeDescription, 3> dome_attributes{{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, position)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, normal)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(model::Vertex, texture_coordinates)},
        }};
        input.pVertexBindingDescriptions = &dome_binding;
        input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(dome_attributes.size());
        input.pVertexAttributeDescriptions = dome_attributes.data();
        // As the game culls every model that is not mirrored: a model of the sky is seen from inside.
        raster.cullMode = VK_CULL_MODE_BACK_BIT;
        info.pStages = dome_stages.data();
        info.layout = dome_layout_;
        check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &dome_pipeline_),
              "make a pipeline");
    } catch (...) {
        let_go();
        throw;
    }
    let_go();
}

VkDescriptorSet SkyRenderer::make_set(const std::array<VkImageView, 3>& views) {
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pool_;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &set_layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device_.handle(), &allocate, &set), "allocate a descriptor set");

    std::array<VkDescriptorImageInfo, 3> images{};
    std::array<VkWriteDescriptorSet, 3> writes{};
    for (std::uint32_t i = 0; i < writes.size(); ++i) {
        images[i] = {sampler_, views[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(device_.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

void SkyRenderer::set_stars(std::span<const sky::Star> stars) {
    std::vector<StarData> data;
    data.reserve(stars.size());
    for (const auto& star : stars) {
        data.push_back({{star.direction.x, star.direction.y, star.direction.z}, static_cast<float>(star.brightness)});
    }
    stars_ = data.empty() ? Buffer()
                          : device_local_buffer(device_, std::as_bytes(std::span(data)),
                                                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    star_count_ = static_cast<std::uint32_t>(data.size());
}

void SkyRenderer::set_textures(const Textures& images) {
    const auto uploaded = [&](const formats::Image& image) {
        const formats::Image nothing{1, 1, true, std::vector<std::byte>(4)};
        const auto& shown = image.rgba.empty() ? nothing : image;
        return upload_texture(device_, std::span(&shown, 1));
    };
    Image moon = uploaded(images.moon);
    std::array<Image, 2> clouds{uploaded(images.clouds[0]), uploaded(images.clouds[1])};
    std::array<Image, 2> red_sky_clouds{uploaded(images.red_sky_clouds[0]), uploaded(images.red_sky_clouds[1])};

    if (usual_set_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_.handle());
        check(vkResetDescriptorPool(device_.handle(), pool_, 0), "reset the descriptor pool");
        usual_set_ = VK_NULL_HANDLE;
        red_sky_set_ = VK_NULL_HANDLE;
    }
    moon_ = std::move(moon);
    clouds_ = std::move(clouds);
    red_sky_clouds_ = std::move(red_sky_clouds);
    moon_size_ = {images.moon.width, images.moon.height};
    usual_set_ = make_set({clouds_[0].view(), clouds_[1].view(), moon_.view()});
    red_sky_set_ = make_set({red_sky_clouds_[0].view(), red_sky_clouds_[1].view(), moon_.view()});
}

void SkyRenderer::set_domes(std::span<const DomeModel> models) {
    const formats::Image white{1, 1, false, std::vector<std::byte>(4, std::byte{0xFF})};
    std::vector<DomeBuffers> domes;
    std::uint32_t part_count = 0;
    for (const auto& model : models) {
        auto& buffers = domes.emplace_back();
        const auto& dome = *model.dome;
        if (dome.indices.empty()) {
            continue;
        }
        buffers.vertices = device_local_buffer(device_, std::as_bytes(std::span(dome.vertices)),
                                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        buffers.indices = device_local_buffer(device_, std::as_bytes(std::span(dome.indices)),
                                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        for (const auto& part : dome.parts) {
            const bool has_pixels = part.texture && *part.texture < model.textures.size() &&
                                    !model.textures[*part.texture].image.rgba.empty();
            const auto& image = has_pixels ? model.textures[*part.texture].image : white;
            buffers.textures.push_back(upload_texture(device_, std::span(&image, 1)));
            buffers.parts.push_back({part.first_index, part.index_count, VK_NULL_HANDLE});
        }
        part_count += static_cast<std::uint32_t>(buffers.parts.size());
    }

    vkDeviceWaitIdle(device_.handle());
    if (dome_pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_.handle(), dome_pool_, nullptr);
        dome_pool_ = VK_NULL_HANDLE;
    }
    domes_.clear();
    if (part_count == 0) {
        return;
    }
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, part_count};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = part_count;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &dome_pool_), "create the descriptor pool");
    for (auto& buffers : domes) {
        for (std::size_t i = 0; i < buffers.parts.size(); ++i) {
            VkDescriptorSetAllocateInfo allocate{};
            allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            allocate.descriptorPool = dome_pool_;
            allocate.descriptorSetCount = 1;
            allocate.pSetLayouts = &dome_set_layout_;
            check(vkAllocateDescriptorSets(device_.handle(), &allocate, &buffers.parts[i].set),
                  "allocate a descriptor set");
            const VkDescriptorImageInfo image{sampler_, buffers.textures[i].view(),
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = buffers.parts[i].set;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &image;
            vkUpdateDescriptorSets(device_.handle(), 1, &write, 0, nullptr);
        }
    }
    domes_ = std::move(domes);
}

void SkyRenderer::draw_domes(VkCommandBuffer commands, const View& view) {
    DomeFrame frame{};
    frame.view_projection = view.view_projection;
    frame.viewer = glm::vec4(view.viewer, 0.0F);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, dome_pipeline_);
    for (const auto& shown : view.domes) {
        if (shown.model >= domes_.size() || domes_[shown.model].parts.empty() || !(shown.opacity > 0.0F)) {
            continue;
        }
        const auto& dome = domes_[shown.model];
        const auto& light = shown.light;
        frame.light = {light.position.x, light.position.y, light.position.z, std::max(light.range, 1.0F)};
        frame.colour = {light.colour[0], light.colour[1], light.colour[2], std::min(shown.opacity, 1.0F)};
        vkCmdPushConstants(commands, dome_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(frame), &frame);
        const VkBuffer vertices = dome.vertices.handle();
        const VkDeviceSize from_the_start = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &from_the_start);
        vkCmdBindIndexBuffer(commands, dome.indices.handle(), 0, VK_INDEX_TYPE_UINT32);
        for (const auto& part : dome.parts) {
            vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, dome_layout_, 0, 1, &part.set, 0,
                                    nullptr);
            vkCmdDrawIndexed(commands, part.index_count, 1, part.first_index, 0, 0);
        }
    }
}

void SkyRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view) {
    const bool stars_show = view.stars && view.stars->intensity > 0.0F && star_count_ != 0;
    const auto& to_clip = view.view_projection;

    std::vector<Corner> corners;
    corners.reserve((view.clouds.size() + 1) * vertices_per_quad);
    if (view.moon) {
        // The rows of a perspective projection: the camera's right axis, and its view direction.
        const glm::vec3 right = normalized_or({to_clip[0][0], to_clip[1][0], to_clip[2][0]}, {1.0F, 0.0F, 0.0F});
        const glm::vec3 ahead = normalized_or({to_clip[0][3], to_clip[1][3], to_clip[2][3]}, {0.0F, 0.0F, 1.0F});
        const auto places = sky::moon_corners(plain(*view.moon), plain(right), plain(glm::cross(ahead, right)),
                                              moon_size_.width, moon_size_.height);
        add_quad(corners, places, moon_texture, glm::vec4(1.0F));
    }
    // The game truncates the light to integers.
    const glm::vec3 cloud_light = glm::floor(glm::make_vec3(view.cloud_light.data())) / whole;
    for (const auto& cloud : view.clouds) {
        add_quad(corners, cloud.corners, static_cast<float>(cloud.texture),
                 glm::vec4(cloud_light, static_cast<float>(cloud.opacity) / whole));
    }
    const bool domes_show = !view.domes.empty() && !domes_.empty();
    if (!domes_show && !stars_show && corners.empty()) {
        return;
    }

    const VkViewport viewport{
        0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    const VkDeviceSize from_the_start = 0;

    if (domes_show) {
        draw_domes(commands, view);
    }

    if (stars_show) {
        const auto& stars = *view.stars;
        StarFrame frame{};
        frame.view_projection = to_clip;
        frame.fog = {static_cast<float>(stars.fog[0]), static_cast<float>(stars.fog[1]),
                     static_cast<float>(stars.fog[2]), stars.intensity};
        frame.extent = {static_cast<float>(extent.width), static_cast<float>(extent.height)};
        frame.size = static_cast<float>(star_size(extent.height));
        const double parts = std::max(stars.seconds, 0.0) * double{sky::star_twinkles_a_second} * clock_parts_a_twinkle;
        frame.clock = static_cast<std::uint32_t>(std::fmod(parts, 4294967296.0));
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, star_pipeline_);
        vkCmdPushConstants(commands, star_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(frame), &frame);
        const VkBuffer buffer = stars_.handle();
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &from_the_start);
        vkCmdDraw(commands, 4, star_count_, 0, 0);
    }
    if (!corners.empty()) {
        const auto bytes = std::as_bytes(std::span(corners));
        if (bytes.size() > corners_.size()) {
            corners_ = Buffer(device_, bytes.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        }
        std::memcpy(corners_.data(), bytes.data(), bytes.size());
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, quad_pipeline_);
        vkCmdPushConstants(commands, quad_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4),
                           glm::value_ptr(to_clip));
        const VkDescriptorSet set = view.red_sky_clouds ? red_sky_set_ : usual_set_;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, quad_layout_, 0, 1, &set, 0, nullptr);
        const VkBuffer buffer = corners_.handle();
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &from_the_start);
        vkCmdDraw(commands, static_cast<std::uint32_t>(corners.size()), 1, 0, 0);
    }
}

} // namespace odl::render
