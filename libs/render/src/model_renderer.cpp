#include "odl/render/model_renderer.h"

#include "mip_levels.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <numbers>
#include <span>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "model.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "model.frag.inc"
};

constexpr VkFormat texture_format = VK_FORMAT_R8G8B8A8_UNORM;
// Of 255. Direct3D draws a pixel whose alpha is at least the reference.
constexpr float masked_reference = 40.0F;
constexpr float blended_reference = 1.0F;

struct FrameData {
    glm::mat4 to_clip;
    glm::mat4 to_world;
    glm::vec4 light_direction;
    glm::vec4 light_colour;
    glm::vec4 ambient;
};

struct BatchData {
    glm::mat4 placement{1.0F};
    float scroll_u = 0;
    float scroll_v = 0;
    float alpha_reference = 0;
    float lit = 1;
    float keeps_alpha = 0;
};

static_assert(sizeof(model::Vertex) == 32);

VkShaderModule make_shader(const Device& device, std::span<const std::uint32_t> code) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    VkShaderModule shader = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device.handle(), &info, nullptr, &shader), "load a shader");
    return shader;
}

void change_layout(VkCommandBuffer commands, const Image& image, VkImageLayout from, VkImageLayout to) {
    const bool filling = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = filling ? 0 : VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = filling ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.handle();
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, image.mip_levels(), 0, 1};
    vkCmdPipelineBarrier(commands, filling ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
                         filling ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr,
                         0, nullptr, 1, &barrier);
}

glm::vec3 to_glm(const formats::Vec3& v) {
    return {v.x, v.y, v.z};
}

bool fits_together(const model::Drawable& drawable) {
    for (const auto& texture : drawable.textures) {
        const auto& picture = texture.picture;
        const bool sized = picture.width >= 1 && picture.height >= 1 && picture.width <= formats::Picture::max_side &&
                           picture.height <= formats::Picture::max_side &&
                           picture.rgba.size() == std::size_t{picture.width} * picture.height * 4;
        if (!picture.rgba.empty() && !sized) {
            return false;
        }
    }
    for (const auto& mesh : drawable.meshes) {
        const auto vertex_count = mesh.vertices.size();
        if (std::any_of(mesh.indices.begin(), mesh.indices.end(),
                        [vertex_count](std::uint32_t index) { return index >= vertex_count; })) {
            return false;
        }
        for (const auto& batch : mesh.batches) {
            if (batch.index_count % 3 != 0 || batch.first_index > mesh.indices.size() ||
                batch.index_count > mesh.indices.size() - batch.first_index ||
                (batch.texture && *batch.texture >= drawable.textures.size())) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

glm::mat4 ModelRenderer::upright() {
    return glm::rotate(glm::mat4(1.0F), -std::numbers::pi_v<float> / 2.0F, glm::vec3(1.0F, 0.0F, 0.0F));
}

glm::mat4 ModelRenderer::perspective(float vertical_field_of_view, float aspect, float nearest, float farthest) {
    auto projection = glm::perspectiveLH_ZO(vertical_field_of_view, aspect, nearest, farthest);
    // Vulkan's screen has Y pointing down.
    projection[1][1] = -projection[1][1];
    return projection;
}

ModelRenderer::ModelRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
        make_layouts();
        make_pipelines(render_pass);
        make_sampler();
        frame_data_ = Buffer(device, sizeof(FrameData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        formats::Picture white;
        white.width = 1;
        white.height = 1;
        white.rgba.assign(4, std::byte{0xFF});
        white_ = upload(white, false);
    } catch (...) {
        destroy();
        throw;
    }
}

ModelRenderer::~ModelRenderer() {
    destroy();
}

void ModelRenderer::destroy() {
    vkDeviceWaitIdle(device_.handle());
    unload();
    const auto device = device_.handle();
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device, sampler_, nullptr);
    }
    for (const auto pipeline : {one_sided_, two_sided_, blended_}) {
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

void ModelRenderer::make_layouts() {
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
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_), "lay out the shaders' data");

    VkPushConstantRange batch{};
    batch.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    batch.size = sizeof(BatchData);
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = 1;
    info.pSetLayouts = &set_layout_;
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &batch;
    check(vkCreatePipelineLayout(device_.handle(), &info, nullptr, &layout_), "lay out the pipelines");
}

void ModelRenderer::make_pipelines(VkRenderPass render_pass) {
    const auto vertex = make_shader(device_, vertex_code);
    VkShaderModule fragment = VK_NULL_HANDLE;
    try {
        fragment = make_shader(device_, fragment_code);
        one_sided_ = make_pipeline(render_pass, vertex, fragment, false, false);
        two_sided_ = make_pipeline(render_pass, vertex, fragment, true, false);
        blended_ = make_pipeline(render_pass, vertex, fragment, false, true);
    } catch (...) {
        vkDestroyShaderModule(device_.handle(), vertex, nullptr);
        vkDestroyShaderModule(device_.handle(), fragment, nullptr);
        throw;
    }
    vkDestroyShaderModule(device_.handle(), vertex, nullptr);
    vkDestroyShaderModule(device_.handle(), fragment, nullptr);
}

VkPipeline ModelRenderer::make_pipeline(VkRenderPass render_pass, VkShaderModule vertex, VkShaderModule fragment,
                                        bool two_sided, bool blended) {
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment;
    stages[1].pName = "main";

    const VkVertexInputBindingDescription binding{0, sizeof(model::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 3> attributes{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(model::Vertex, texture_coordinates)},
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
    raster.cullMode = two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
    raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
    raster.lineWidth = 1.0F;

    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = blended ? VK_FALSE : VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState attachment{};
    attachment.blendEnable = blended ? VK_TRUE : VK_FALSE;
    attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    attachment.colorBlendOp = VK_BLEND_OP_ADD;
    attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    attachment.alphaBlendOp = VK_BLEND_OP_ADD;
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
    VkPipeline pipeline = VK_NULL_HANDLE;
    check(vkCreateGraphicsPipelines(device_.handle(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), "make a pipeline");
    return pipeline;
}

void ModelRenderer::make_sampler() {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    info.maxLod = VK_LOD_CLAMP_NONE;
    check(vkCreateSampler(device_.handle(), &info, nullptr, &sampler_), "make a sampler");
}

Image ModelRenderer::upload(const formats::Picture& picture, bool with_levels) {
    const auto levels = with_levels ? mip_levels(picture) : std::vector<formats::Picture>{picture};
    VkDeviceSize size = 0;
    for (const auto& level : levels) {
        size += level.rgba.size();
    }
    const Buffer staging(device_, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::vector<VkBufferImageCopy> regions;
    VkDeviceSize offset = 0;
    for (std::uint32_t i = 0; i < levels.size(); ++i) {
        std::memcpy(staging.data() + offset, levels[i].rgba.data(), levels[i].rgba.size());
        VkBufferImageCopy region{};
        region.bufferOffset = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
        region.imageExtent = {levels[i].width, levels[i].height, 1};
        regions.push_back(region);
        offset += levels[i].rgba.size();
    }

    Image image(device_, {picture.width, picture.height}, texture_format,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                static_cast<std::uint32_t>(levels.size()));
    device_.run([&](VkCommandBuffer commands) {
        change_layout(commands, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(commands, staging.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<std::uint32_t>(regions.size()), regions.data());
        change_layout(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    return image;
}

VkDescriptorSet ModelRenderer::make_set(VkImageView view) {
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pool_;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &set_layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device_.handle(), &allocate, &set), "make a set of shader data");

    const VkDescriptorBufferInfo frame{frame_data_.handle(), 0, sizeof(FrameData)};
    const VkDescriptorImageInfo picture{sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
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
    writes[1].pImageInfo = &picture;
    vkUpdateDescriptorSets(device_.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

void ModelRenderer::unload() {
    textures_.clear();
    meshes_.clear();
    models_.clear();
    vertices_ = Buffer();
    indices_ = Buffer();
    ordered_indices_ = Buffer();
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_.handle(), pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
    white_set_ = VK_NULL_HANDLE;
    drawable_ = {};
    posture_ = {};
    deformed_stale_ = false;
}

void ModelRenderer::load(model::Drawable drawable) {
    if (!fits_together(drawable)) {
        throw RenderError("a model whose parts do not fit together");
    }
    device_.wait_idle();
    unload();

    const auto sets = static_cast<std::uint32_t>(drawable.textures.size() + 1);
    const std::array<VkDescriptorPoolSize, 2> sizes{{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets},
    }};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = sets;
    pool.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
    pool.pPoolSizes = sizes.data();
    check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &pool_), "make room for shader data");
    white_set_ = make_set(white_.view());

    for (auto& texture : drawable.textures) {
        LoadedTexture loaded;
        loaded.set = white_set_;
        if (!texture.picture.rgba.empty()) {
            // The game makes one level for a picture from a model's file and all levels for a loose one.
            loaded.image = upload(texture.picture, texture.source == model::Texture::Source::Cache);
            loaded.set = make_set(loaded.image.view());
            texture.picture.rgba = {};
        }
        textures_.push_back(std::move(loaded));
    }

    std::size_t vertex_count = 0;
    std::size_t index_count = 0;
    std::size_t blended_count = 0;
    std::size_t model_count = 0;
    for (const auto& mesh : drawable.meshes) {
        vertex_count += mesh.vertices.size();
        index_count += mesh.indices.size();
        model_count = std::max(model_count, mesh.model + 1);
        for (const auto& batch : mesh.batches) {
            if (batch.texture && drawable.textures[*batch.texture].traits.has(data::TextureTraits::Blended)) {
                blended_count += batch.index_count;
            }
        }
    }
    vertices_ = Buffer(device_, std::max<std::size_t>(vertex_count, 1) * sizeof(model::Vertex),
                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    indices_ = Buffer(device_, std::max<std::size_t>(index_count, 1) * sizeof(std::uint32_t),
                      VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    ordered_indices_ = Buffer(device_, std::max<std::size_t>(blended_count, 1) * sizeof(std::uint32_t),
                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

    std::uint32_t first_vertex = 0;
    std::uint32_t first_index = 0;
    for (const auto& mesh : drawable.meshes) {
        if (!mesh.vertices.empty()) {
            std::memcpy(vertices_.data() + first_vertex * sizeof(model::Vertex), mesh.vertices.data(),
                        mesh.vertices.size() * sizeof(model::Vertex));
        }
        if (!mesh.indices.empty()) {
            std::memcpy(indices_.data() + first_index * sizeof(std::uint32_t), mesh.indices.data(),
                        mesh.indices.size() * sizeof(std::uint32_t));
        }
        meshes_.push_back({first_vertex, first_index, {}, glm::mat4(1.0F)});
        first_vertex += static_cast<std::uint32_t>(mesh.vertices.size());
        first_index += static_cast<std::uint32_t>(mesh.indices.size());
    }
    models_.assign(model_count, Sphere{});
    drawable_ = std::move(drawable);
    pose(drawable_.first_posture());
}

void ModelRenderer::pose(model::Posture posture) {
    const auto& meshes = drawable_.meshes;
    bool fits = posture.placements.size() == meshes.size() && posture.deformed.size() == meshes.size();
    for (std::size_t i = 0; fits && i < meshes.size(); ++i) {
        fits = meshes[i].rigid || posture.deformed[i].size() == meshes[i].vertices.size();
    }
    if (!fits) {
        throw RenderError("a posture of another model than the one loaded");
    }
    posture_ = std::move(posture);
    deformed_stale_ = true;

    std::vector<glm::vec3> lowest(models_.size(), glm::vec3(std::numeric_limits<float>::max()));
    std::vector<glm::vec3> highest(models_.size(), glm::vec3(std::numeric_limits<float>::lowest()));
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        const auto& mesh = meshes[i];
        // Granny's matrices are for a vector written as a row, which stores them as GLM stores
        // those for a column.
        meshes_[i].placement = glm::make_mat4(posture_.placements[i].data());
        for (const auto& vertex : mesh.rigid ? mesh.vertices : posture_.deformed[i]) {
            const auto position = mesh.rigid ? glm::vec3(meshes_[i].placement * glm::vec4(to_glm(vertex.position), 1.0F))
                                             : to_glm(vertex.position);
            lowest[mesh.model] = glm::min(lowest[mesh.model], position);
            highest[mesh.model] = glm::max(highest[mesh.model], position);
        }
    }
    for (std::size_t i = 0; i < models_.size(); ++i) {
        const bool empty = lowest[i].x > highest[i].x;
        models_[i] = empty ? Sphere{} : Sphere{(lowest[i] + highest[i]) * 0.5F, glm::length(highest[i] - lowest[i]) * 0.5F};
    }
}

void ModelRenderer::advance(float seconds) {
    const float frame = std::min(seconds, model::longest_frame);
    for (std::size_t i = 0; i < meshes_.size(); ++i) {
        const auto& mesh = drawable_.meshes[i];
        if (const auto* texture = model::scrolling_texture(drawable_, mesh); texture != nullptr && !mesh.vertices.empty()) {
            model::advance(meshes_[i].scroll, texture->traits, mesh.vertices.front().texture_coordinates, frame);
        }
    }
}

void ModelRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view) {
    if (meshes_.empty()) {
        return;
    }
    if (deformed_stale_) {
        for (std::size_t i = 0; i < meshes_.size(); ++i) {
            if (const auto& deformed = posture_.deformed[i]; !drawable_.meshes[i].rigid && !deformed.empty()) {
                std::memcpy(vertices_.data() + meshes_[i].first_vertex * sizeof(model::Vertex), deformed.data(),
                            deformed.size() * sizeof(model::Vertex));
            }
        }
        deformed_stale_ = false;
    }
    const glm::mat4 to_clip = view.projection * view.camera * view.world;
    const FrameData frame{to_clip, view.world, glm::vec4(glm::normalize(view.light_direction), 0.0F),
                          glm::vec4(view.light_colour, 0.0F), glm::vec4(view.ambient, 0.0F)};
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));

    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    const VkBuffer vertex_buffer = vertices_.handle();
    const VkDeviceSize no_offset = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &no_offset);

    using data::TextureTraits;
    VkPipeline bound = VK_NULL_HANDLE;
    const auto draw_batch = [&](std::size_t mesh, const model::Batch& batch, std::uint32_t first_index, bool in_blended_pass) {
        if (batch.texture && undefined_alpha == UndefinedAlpha::Clear && drawable_.textures[*batch.texture].alpha_is_undefined()) {
            return;
        }
        const TextureTraits traits = batch.texture ? drawable_.textures[*batch.texture].traits : TextureTraits{};
        // The pass of the blended batches culls by the model alone.
        const VkPipeline pipeline =
            in_blended_pass ? blended_ : traits.has(TextureTraits::TwoSided) ? two_sided_ : one_sided_;
        if (pipeline != bound) {
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            bound = pipeline;
        }
        BatchData constants;
        constants.placement = meshes_[mesh].placement;
        constants.scroll_u = meshes_[mesh].scroll.u;
        constants.scroll_v = meshes_[mesh].scroll.v;
        constants.alpha_reference =
            in_blended_pass ? blended_reference : traits.has(TextureTraits::Masked) ? masked_reference : 0.0F;
        constants.lit = traits.has(TextureTraits::Unlit) ? 0.0F : 1.0F;
        constants.keeps_alpha = traits.keeps_alpha() ? 1.0F : 0.0F;
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(constants), &constants);
        const VkDescriptorSet set = batch.texture ? textures_[*batch.texture].set : white_set_;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
        vkCmdDrawIndexed(commands, batch.index_count, 1, first_index, static_cast<std::int32_t>(meshes_[mesh].first_vertex),
                         0);
    };

    std::vector<model::Blended> queue;
    vkCmdBindIndexBuffer(commands, indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    for (std::size_t i = 0; i < meshes_.size(); ++i) {
        const auto& mesh = drawable_.meshes[i];
        for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
            const auto& batch = mesh.batches[b];
            if (batch.texture && drawable_.textures[*batch.texture].traits.has(TextureTraits::Blended)) {
                const auto& sphere = models_[mesh.model];
                const auto centre = glm::vec3(view.world * glm::vec4(sphere.centre, 1.0F));
                queue.push_back({i, b, std::max(glm::distance(centre, view.eye), sphere.radius)});
            } else {
                draw_batch(i, batch, meshes_[i].first_index + batch.first_index, false);
            }
        }
    }
    if (queue.empty()) {
        return;
    }

    model::order_blended(queue);
    vkCmdBindIndexBuffer(commands, ordered_indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    std::vector<std::vector<float>> depths(meshes_.size());
    std::uint32_t written = 0;
    for (const auto& queued : queue) {
        const auto& mesh = drawable_.meshes[queued.mesh];
        const auto& batch = mesh.batches[queued.batch];
        auto& depth = depths[queued.mesh];
        if (depth.empty()) {
            depth.reserve(mesh.vertices.size());
            const glm::mat4 placed_to_clip = to_clip * meshes_[queued.mesh].placement;
            for (const auto& vertex : mesh.rigid ? mesh.vertices : posture_.deformed[queued.mesh]) {
                const auto clip = placed_to_clip * glm::vec4(to_glm(vertex.position), 1.0F);
                const float seen = clip.w != 0.0F ? clip.z / clip.w : 0.0F;
                depth.push_back(triangle_order == TriangleOrder::Game ? seen : -seen);
            }
        }
        const auto ordered =
            model::ordered_by_depth(std::span(mesh.indices).subspan(batch.first_index, batch.index_count), depth);
        std::memcpy(ordered_indices_.data() + written * sizeof(std::uint32_t), ordered.data(),
                    ordered.size() * sizeof(std::uint32_t));
        draw_batch(queued.mesh, batch, written, true);
        written += batch.index_count;
    }
}

} // namespace odl::render
