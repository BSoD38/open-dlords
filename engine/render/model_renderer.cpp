#include "engine/render/model_renderer.h"

#include "engine/render/mip_levels.h"
#include "engine/render/texture_upload.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <map>
#include <numbers>
#include <span>
#include <utility>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "model.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "model.frag.inc"
};

// Of 255. Direct3D draws a pixel whose alpha is at least the reference.
constexpr float masked_reference = 40.0F;
constexpr float blended_reference = 1.0F;

struct FrameData {
    glm::mat4 to_clip;
    glm::mat4 to_world;
    glm::vec4 eye;
    glm::vec4 fog_colour{0.0F};
    glm::vec4 fog{0.0F};
};

struct LightingData {
    glm::vec4 ambient{0.0F};
    glm::vec4 highlight{0.0F};
    std::uint32_t first_light = 0;
    std::uint32_t light_count = 0;
    std::array<std::uint32_t, 2> unused{};
};

struct LightData {
    glm::vec4 place{0.0F};
    glm::vec4 colour{0.0F};
};

static_assert(sizeof(LightingData) == 48);
static_assert(sizeof(LightData) == 32);

struct BatchData {
    glm::mat4 placement{1.0F};
    float scroll_u = 0;
    float scroll_v = 0;
    float alpha_reference = 0;
    float lit = 1;
    float keeps_alpha = 0;
    std::uint32_t lighting = 0;
};

static_assert(sizeof(model::Vertex) == 32);

glm::vec3 to_glm(const formats::Vec3& v) {
    return {v.x, v.y, v.z};
}

glm::vec3 pointing(const glm::vec3& direction) {
    const float size = glm::length(direction);
    return size > 0.0F ? direction / size : glm::vec3(0.0F);
}

// Keeps what the buffer holds only when it is large enough already.
bool make_room(const Device& device, Buffer& buffer, std::size_t bytes) {
    if (buffer.size() >= bytes) {
        return false;
    }
    device.wait_idle();
    buffer = Buffer(device, std::max<VkDeviceSize>(bytes, buffer.size() * 2), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    return true;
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
        lightings_ = Buffer(device, sizeof(LightingData), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        lights_ = Buffer(device, sizeof(LightData), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        make_lighting_set();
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
    for (auto& loaded : loaded_) {
        release(*loaded);
    }
    loaded_.clear();
    const auto device = device_.handle();
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device, sampler_, nullptr);
    }
    for (const auto pipeline : {one_sided_, two_sided_, blended_}) {
        if (pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline, nullptr);
        }
    }
    if (lighting_pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, lighting_pool_, nullptr);
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, layout_, nullptr);
    }
    for (const auto layout : {set_layout_, lighting_layout_}) {
        if (layout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, layout, nullptr);
        }
    }
}

void ModelRenderer::make_layouts() {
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
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_), "lay out the shaders' data");

    std::array<VkDescriptorSetLayoutBinding, 2> lighting{};
    for (std::uint32_t i = 0; i < lighting.size(); ++i) {
        lighting[i].binding = i;
        lighting[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        lighting[i].descriptorCount = 1;
        lighting[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    sets.bindingCount = static_cast<std::uint32_t>(lighting.size());
    sets.pBindings = lighting.data();
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &lighting_layout_), "lay out the lighting");

    VkPushConstantRange batch{};
    batch.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    batch.size = sizeof(BatchData);
    const std::array<VkDescriptorSetLayout, 2> layouts{set_layout_, lighting_layout_};
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = static_cast<std::uint32_t>(layouts.size());
    info.pSetLayouts = layouts.data();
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

void ModelRenderer::make_lighting_set() {
    if (lighting_pool_ == VK_NULL_HANDLE) {
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &lighting_pool_), "make room for the lighting");
        VkDescriptorSetAllocateInfo allocate{};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = lighting_pool_;
        allocate.descriptorSetCount = 1;
        allocate.pSetLayouts = &lighting_layout_;
        check(vkAllocateDescriptorSets(device_.handle(), &allocate, &lighting_set_), "make a set for the lighting");
    }
    const std::array<VkDescriptorBufferInfo, 2> buffers{{
        {lightings_.handle(), 0, VK_WHOLE_SIZE},
        {lights_.handle(), 0, VK_WHOLE_SIZE},
    }};
    std::array<VkWriteDescriptorSet, 2> writes{};
    for (std::uint32_t i = 0; i < writes.size(); ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = lighting_set_;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &buffers[i];
    }
    vkUpdateDescriptorSets(device_.handle(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

std::vector<std::uint32_t> ModelRenderer::write_lighting(const View& view, std::span<const Placed> placed) {
    std::vector<LightingData> lightings;
    std::vector<LightData> lights;
    std::vector<std::uint32_t> numbers(placed.size());
    std::optional<std::uint32_t> of_the_view;
    const auto begin = [&](const glm::vec3& ambient, const glm::vec3& highlight, std::size_t light_count) {
        lightings.push_back({glm::vec4(ambient, 0.0F), glm::vec4(highlight, 0.0F),
                             static_cast<std::uint32_t>(lights.size()), static_cast<std::uint32_t>(light_count), {}});
        return static_cast<std::uint32_t>(lightings.size() - 1);
    };
    const auto add = [&](const Light& light) {
        const bool far = !(light.range > 0.0F);
        lights.push_back({glm::vec4(far ? pointing(light.place) : light.place, far ? 0.0F : light.range),
                          glm::vec4(light.colour, 0.0F)});
    };
    for (std::size_t i = 0; i < placed.size(); ++i) {
        if (const auto& lighting = placed[i].lighting) {
            numbers[i] = begin(lighting->ambient, lighting->highlight, lighting->lights.size());
            std::for_each(lighting->lights.begin(), lighting->lights.end(), add);
        } else {
            if (!of_the_view) {
                of_the_view = begin(view.ambient, glm::vec3(0.0F), 1);
                add({view.light_direction, 0.0F, view.light_colour});
            }
            numbers[i] = *of_the_view;
        }
    }
    const bool moved = make_room(device_, lightings_, lightings.size() * sizeof(LightingData));
    if (make_room(device_, lights_, lights.size() * sizeof(LightData)) || moved) {
        make_lighting_set();
    }
    if (!lightings.empty()) {
        std::memcpy(lightings_.data(), lightings.data(), lightings.size() * sizeof(LightingData));
    }
    if (!lights.empty()) {
        std::memcpy(lights_.data(), lights.data(), lights.size() * sizeof(LightData));
    }
    return numbers;
}

Image ModelRenderer::upload(const formats::Picture& picture, bool with_levels) {
    return upload_texture(device_, with_levels ? mip_levels(picture) : std::vector<formats::Picture>{picture});
}

VkDescriptorSet ModelRenderer::make_set(VkDescriptorPool pool, VkImageView view) {
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pool;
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

void ModelRenderer::release(Loaded& loaded) {
    if (loaded.pool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_.handle(), loaded.pool, nullptr);
        loaded.pool = VK_NULL_HANDLE;
    }
}

void ModelRenderer::clear() {
    device_.wait_idle();
    for (auto& loaded : loaded_) {
        release(*loaded);
    }
    loaded_.clear();
}

const model::Drawable& ModelRenderer::drawable(std::size_t model) const {
    static const model::Drawable none;
    return model < loaded_.size() ? loaded_[model]->drawable : none;
}

void ModelRenderer::load(model::Drawable drawable) {
    auto made = make(std::move(drawable));
    clear();
    loaded_.push_back(std::move(made));
}

std::size_t ModelRenderer::add(model::Drawable drawable) {
    loaded_.push_back(make(std::move(drawable)));
    return loaded_.size() - 1;
}

std::unique_ptr<ModelRenderer::Loaded> ModelRenderer::make(model::Drawable drawable) {
    if (!fits_together(drawable)) {
        throw RenderError("a model whose parts do not fit together");
    }
    auto loaded = std::make_unique<Loaded>();
    try {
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
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &loaded->pool), "make room for shader data");
        loaded->white_set = make_set(loaded->pool, white_.view());

        for (auto& texture : drawable.textures) {
            LoadedTexture made;
            made.set = loaded->white_set;
            if (!texture.picture.rgba.empty()) {
                // The game makes one level for a picture from a model's file and all levels for a loose one.
                made.image = upload(texture.picture, texture.source == model::Texture::Source::Cache);
                made.set = make_set(loaded->pool, made.image.view());
                texture.picture.rgba = {};
            }
            loaded->textures.push_back(std::move(made));
        }

        std::size_t vertex_count = 0;
        std::size_t index_count = 0;
        std::size_t model_count = 0;
        for (const auto& mesh : drawable.meshes) {
            vertex_count += mesh.vertices.size();
            index_count += mesh.indices.size();
            model_count = std::max(model_count, mesh.model + 1);
        }
        loaded->vertices = Buffer(device_, std::max<std::size_t>(vertex_count, 1) * sizeof(model::Vertex),
                                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        loaded->indices = Buffer(device_, std::max<std::size_t>(index_count, 1) * sizeof(std::uint32_t),
                                 VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

        std::uint32_t first_vertex = 0;
        std::uint32_t first_index = 0;
        for (const auto& mesh : drawable.meshes) {
            if (!mesh.vertices.empty()) {
                std::memcpy(loaded->vertices.data() + first_vertex * sizeof(model::Vertex), mesh.vertices.data(),
                            mesh.vertices.size() * sizeof(model::Vertex));
            }
            if (!mesh.indices.empty()) {
                std::memcpy(loaded->indices.data() + first_index * sizeof(std::uint32_t), mesh.indices.data(),
                            mesh.indices.size() * sizeof(std::uint32_t));
            }
            loaded->meshes.push_back({first_vertex, first_index, {}, glm::mat4(1.0F)});
            first_vertex += static_cast<std::uint32_t>(mesh.vertices.size());
            first_index += static_cast<std::uint32_t>(mesh.indices.size());
        }
        loaded->models.assign(model_count, Sphere{});
        loaded->drawable = std::move(drawable);
        pose(*loaded, loaded->drawable.first_posture());
    } catch (...) {
        release(*loaded);
        throw;
    }
    return loaded;
}

void ModelRenderer::pose(model::Posture posture, std::size_t model) {
    if (model >= loaded_.size()) {
        throw RenderError("a posture of a model that is not loaded");
    }
    pose(*loaded_[model], std::move(posture));
}

void ModelRenderer::pose(Loaded& loaded, model::Posture posture) {
    const auto& meshes = loaded.drawable.meshes;
    bool fits = posture.placements.size() == meshes.size() && posture.deformed.size() == meshes.size();
    for (std::size_t i = 0; fits && i < meshes.size(); ++i) {
        fits = meshes[i].rigid || posture.deformed[i].size() == meshes[i].vertices.size();
    }
    if (!fits) {
        throw RenderError("a posture of another model than the one loaded");
    }
    loaded.posture = std::move(posture);
    loaded.deformed_stale = true;

    std::vector<glm::vec3> lowest(loaded.models.size(), glm::vec3(std::numeric_limits<float>::max()));
    std::vector<glm::vec3> highest(loaded.models.size(), glm::vec3(std::numeric_limits<float>::lowest()));
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        const auto& mesh = meshes[i];
        auto& placement = loaded.meshes[i].placement;
        // Granny's matrices are for a vector written as a row, which stores them as GLM stores
        // those for a column.
        placement = glm::make_mat4(loaded.posture.placements[i].data());
        for (const auto& vertex : mesh.rigid ? mesh.vertices : loaded.posture.deformed[i]) {
            const auto position = mesh.rigid ? glm::vec3(placement * glm::vec4(to_glm(vertex.position), 1.0F))
                                             : to_glm(vertex.position);
            lowest[mesh.model] = glm::min(lowest[mesh.model], position);
            highest[mesh.model] = glm::max(highest[mesh.model], position);
        }
    }
    for (std::size_t i = 0; i < loaded.models.size(); ++i) {
        const bool empty = lowest[i].x > highest[i].x;
        loaded.models[i] =
            empty ? Sphere{} : Sphere{(lowest[i] + highest[i]) * 0.5F, glm::length(highest[i] - lowest[i]) * 0.5F};
    }
}

void ModelRenderer::advance(float seconds) {
    const float frame = std::min(seconds, model::longest_frame);
    for (auto& loaded : loaded_) {
        for (std::size_t i = 0; i < loaded->meshes.size(); ++i) {
            const auto& mesh = loaded->drawable.meshes[i];
            if (const auto* texture = model::scrolling_texture(loaded->drawable, mesh);
                texture != nullptr && !mesh.vertices.empty()) {
                model::advance(loaded->meshes[i].scroll, texture->traits, mesh.vertices.front().texture_coordinates,
                               frame);
            }
        }
    }
}

void ModelRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view) {
    if (!loaded_.empty()) {
        const Placed first;
        draw(commands, extent, view, std::span(&first, 1));
    }
}

void ModelRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view, std::span<const Placed> placed) {
    if (std::any_of(placed.begin(), placed.end(), [this](const Placed& p) { return p.model >= loaded_.size(); })) {
        throw RenderError("a model that is not loaded");
    }
    if (placed.empty()) {
        return;
    }
    for (auto& loaded : loaded_) {
        if (!loaded->deformed_stale) {
            continue;
        }
        for (std::size_t i = 0; i < loaded->meshes.size(); ++i) {
            if (const auto& deformed = loaded->posture.deformed[i]; !loaded->drawable.meshes[i].rigid && !deformed.empty()) {
                std::memcpy(loaded->vertices.data() + loaded->meshes[i].first_vertex * sizeof(model::Vertex),
                            deformed.data(), deformed.size() * sizeof(model::Vertex));
            }
        }
        loaded->deformed_stale = false;
    }
    const glm::mat4 to_clip = view.projection * view.camera * view.world;
    FrameData frame{to_clip, view.world, glm::vec4(view.eye, 1.0F)};
    if (view.fog) {
        frame.fog_colour = glm::vec4(view.fog->colour, 1.0F);
        frame.fog = {view.fog->start, view.fog->end, 0.0F, 0.0F};
    }
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));
    const auto lighting = write_lighting(view, placed);

    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &lighting_set_, 0, nullptr);

    using data::TextureTraits;
    VkPipeline bound = VK_NULL_HANDLE;
    const Loaded* bound_model = nullptr;
    const auto draw_batch = [&](std::size_t placed_number, std::size_t mesh, const model::Batch& batch,
                                std::uint32_t first_index, bool in_blended_pass) {
        const Placed& object = placed[placed_number];
        const Loaded& loaded = *loaded_[object.model];
        const auto& drawable = loaded.drawable;
        if (batch.texture && undefined_alpha == UndefinedAlpha::Clear && drawable.textures[*batch.texture].alpha_is_undefined()) {
            return;
        }
        const TextureTraits traits = batch.texture ? drawable.textures[*batch.texture].traits : TextureTraits{};
        // The pass of the blended batches culls by the model alone.
        const VkPipeline pipeline =
            in_blended_pass ? blended_ : traits.has(TextureTraits::TwoSided) ? two_sided_ : one_sided_;
        if (pipeline != bound) {
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            bound = pipeline;
        }
        if (&loaded != bound_model) {
            const VkBuffer vertex_buffer = loaded.vertices.handle();
            const VkDeviceSize no_offset = 0;
            vkCmdBindVertexBuffers(commands, 0, 1, &vertex_buffer, &no_offset);
            if (!in_blended_pass) {
                vkCmdBindIndexBuffer(commands, loaded.indices.handle(), 0, VK_INDEX_TYPE_UINT32);
            }
            bound_model = &loaded;
        }
        BatchData constants;
        constants.placement = object.placement * loaded.meshes[mesh].placement;
        constants.scroll_u = loaded.meshes[mesh].scroll.u;
        constants.scroll_v = loaded.meshes[mesh].scroll.v;
        constants.alpha_reference =
            in_blended_pass ? blended_reference : traits.has(TextureTraits::Masked) ? masked_reference : 0.0F;
        constants.lit = traits.has(TextureTraits::Unlit) ? 0.0F : 1.0F;
        constants.keeps_alpha = traits.keeps_alpha() ? 1.0F : 0.0F;
        constants.lighting = lighting[placed_number];
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(constants), &constants);
        const VkDescriptorSet set = batch.texture ? loaded.textures[*batch.texture].set : loaded.white_set;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
        vkCmdDrawIndexed(commands, batch.index_count, 1, first_index,
                         static_cast<std::int32_t>(loaded.meshes[mesh].first_vertex), 0);
    };

    std::vector<model::Blended> queue;
    std::size_t blended_indices = 0;
    for (std::size_t object = 0; object < placed.size(); ++object) {
        const Loaded& loaded = *loaded_[placed[object].model];
        const glm::mat4 to_world = view.world * placed[object].placement;
        const float scale = glm::length(glm::vec3(to_world[0]));
        for (std::size_t i = 0; i < loaded.meshes.size(); ++i) {
            const auto& mesh = loaded.drawable.meshes[i];
            for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
                const auto& batch = mesh.batches[b];
                if (batch.texture && loaded.drawable.textures[*batch.texture].traits.has(TextureTraits::Blended)) {
                    const auto& sphere = loaded.models[mesh.model];
                    const auto centre = glm::vec3(to_world * glm::vec4(sphere.centre, 1.0F));
                    queue.push_back({i, b, std::max(glm::distance(centre, view.eye), sphere.radius * scale), object});
                    blended_indices += batch.index_count;
                } else {
                    draw_batch(object, i, batch, loaded.meshes[i].first_index + batch.first_index, false);
                }
            }
        }
    }
    if (queue.empty()) {
        return;
    }

    if (blended_indices > ordered_capacity_) {
        device_.wait_idle();
        ordered_indices_ = Buffer(device_, blended_indices * sizeof(std::uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        ordered_capacity_ = blended_indices;
    }
    model::order_blended(queue);
    vkCmdBindIndexBuffer(commands, ordered_indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    bound_model = nullptr;
    std::map<std::pair<std::size_t, std::size_t>, std::vector<float>> depths;
    std::uint32_t written = 0;
    for (const auto& queued : queue) {
        const Placed& object = placed[queued.object];
        const Loaded& loaded = *loaded_[object.model];
        const auto& mesh = loaded.drawable.meshes[queued.mesh];
        const auto& batch = mesh.batches[queued.batch];
        auto& depth = depths[{queued.object, queued.mesh}];
        if (depth.empty()) {
            depth.reserve(mesh.vertices.size());
            const glm::mat4 placed_to_clip = to_clip * object.placement * loaded.meshes[queued.mesh].placement;
            for (const auto& vertex : mesh.rigid ? mesh.vertices : loaded.posture.deformed[queued.mesh]) {
                const auto clip = placed_to_clip * glm::vec4(to_glm(vertex.position), 1.0F);
                const float seen = clip.w != 0.0F ? clip.z / clip.w : 0.0F;
                depth.push_back(triangle_order == TriangleOrder::Game ? seen : -seen);
            }
        }
        const auto ordered =
            model::ordered_by_depth(std::span(mesh.indices).subspan(batch.first_index, batch.index_count), depth);
        std::memcpy(ordered_indices_.data() + written * sizeof(std::uint32_t), ordered.data(),
                    ordered.size() * sizeof(std::uint32_t));
        draw_batch(queued.object, queued.mesh, batch, written, true);
        written += batch.index_count;
    }
}

} // namespace odl::render
