#include "engine/render/model_renderer.h"

#include "engine/formats/mip_levels.h"
#include "engine/render/texture_upload.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <numbers>
#include <span>
#include <unordered_map>
#include <utility>

namespace odl::render {

namespace {

constexpr std::uint32_t vertex_code[] = {
#include "model.vert.inc"
};
constexpr std::uint32_t skinned_vertex_code[] = {
#include "model_skinned.vert.inc"
};
constexpr std::uint32_t leaf_vertex_code[] = {
#include "model_leaf.vert.inc"
};
constexpr std::uint32_t fragment_code[] = {
#include "model.frag.inc"
};
constexpr std::uint32_t leaf_fragment_code[] = {
#include "model_leaf.frag.inc"
};

// Alpha-test references out of 255. Direct3D passes a pixel whose alpha is at least the reference.
constexpr float masked_reference = 40.0F;
constexpr float blended_reference = 1.0F;

struct FrameData {
    glm::mat4 to_clip;
    glm::mat4 to_world;
    glm::vec4 camera_position;
    glm::vec4 fog_colour{0.0F};
    glm::vec4 fog{0.0F};
    glm::vec4 sun_offset_per_radius{0.0F};
    glm::vec4 sun_offset{0.0F};
    glm::vec4 sun_colour{0.0F};
    glm::vec4 sun_ambient{0.0F};
    glm::vec4 sun_ambient_boost{0.0F};
    glm::mat4 world_to_clip{1.0F};
    glm::vec4 leaf_wind{0.0F};
};

struct LightingData {
    glm::vec4 ambient{0.0F};
    glm::vec4 specular{0.0F};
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
    float scroll_u = 0;
    float scroll_v = 0;
    float alpha_reference = 0;
    float lit = 1;
    float keeps_alpha = 0;
    std::uint32_t skin_matrix = 0;
    std::uint32_t lighting = 0;
    // What follows is for a skinned mesh alone, of which a draw call draws one instance.
    std::uint32_t first_skin_matrix = 0;
    glm::mat4 transform{1.0F};
    glm::vec4 sphere{0.0F};
    float shade = 0;
};

// In place of a lighting index: model_lighting.glsl.
constexpr std::uint32_t no_lighting = 0xFFFFFFFF;

// The per-instance vertex data of a rigid mesh's draw call.
struct InstanceData {
    glm::mat4 transform{1.0F};
    std::uint32_t first_skin_matrix = 0;
    // Of an instance in the sun.
    glm::vec4 sphere{0.0F};
    float shade = 0;
};

static_assert(sizeof(BatchData) == 116);
static_assert(offsetof(BatchData, transform) == 32);
static_assert(offsetof(BatchData, sphere) == 96);
static_assert(sizeof(InstanceData) == 88);
static_assert(sizeof(model::Vertex) == 32);
static_assert(sizeof(model::Matrix) == sizeof(glm::mat4));

constexpr std::size_t max_weights = 8;

// A vertex with the skinning matrices of its bones, as indices into a pose, and their weights.
// The non-zero weights come first.
struct SkinnedVertex {
    model::Vertex stored;
    std::array<std::uint16_t, max_weights> skin_matrices{};
    std::array<std::uint8_t, max_weights> weights{};
};

static_assert(sizeof(SkinnedVertex) == 56);

// A corner of a leaf: see model_leaf.vert.
struct LeafCorner {
    glm::vec3 rest{0.0F};
    float side = 0;
    glm::vec2 corner{0.0F};
    float lead = 0;
    std::uint32_t skin_matrix = 0;
};

static_assert(sizeof(LeafCorner) == 32);

glm::vec3 to_glm(const formats::Vec3& v) {
    return {v.x, v.y, v.z};
}

glm::vec3 pointing(const glm::vec3& direction) {
    const float size = glm::length(direction);
    return size > 0.0F ? direction / size : glm::vec3(0.0F);
}

// A bounding sphere is scaled up by this factor for culling, against rounding in the test.
constexpr float culling_margin = 1.001F;

// An upper bound on the factor by which the matrix scales any vector.
float max_scale(const glm::mat3& matrix) {
    const glm::mat3 squared = glm::transpose(matrix) * matrix;
    float most = 0;
    for (glm::length_t row = 0; row < 3; ++row) {
        most = std::max(most, std::abs(squared[0][row]) + std::abs(squared[1][row]) + std::abs(squared[2][row]));
    }
    return std::sqrt(most);
}

// Which instances of a model one draw call of a rigid mesh may cover.
enum class InstancingGroup : std::uint32_t {
    // Those in the model's pose and the view's light: all of them.
    All,
    // Those in the model's pose and the sun: all of them, as an instance's sunlight is part
    // of its per-instance data.
    AllSunlit,
    // Those in poses of their own: a few, so that the skinning matrices a draw call reads
    // lie close together.
    OwnPoses,
    OwnPosesSunlit,
    // One with a lighting of its own: none other. A lighting index that varied per instance
    // would have the GPU read the lighting anew for every fragment.
    None,
    // Likewise one in the sun with lights besides it.
    NoneSunlit,
    kinds,
};

constexpr std::uint32_t max_own_poses = 8;

bool lit_by_the_sun(const View& view, const ModelRenderer::Instance& instance) {
    return view.sun && instance.sunlit && !instance.lighting;
}

InstancingGroup instancing_group_of(const View& view, const ModelRenderer::Instance& instance) {
    if (instance.lighting) {
        return InstancingGroup::None;
    }
    const bool sunlit = lit_by_the_sun(view, instance);
    if (sunlit && instance.sunlit->beside != nullptr) {
        return InstancingGroup::NoneSunlit;
    }
    if (instance.pose != nullptr) {
        return sunlit ? InstancingGroup::OwnPosesSunlit : InstancingGroup::OwnPoses;
    }
    return sunlit ? InstancingGroup::AllSunlit : InstancingGroup::All;
}

// Reallocates a buffer that is too small, without keeping its contents.
bool make_room(const Device& device, Buffer& buffer, std::size_t bytes,
               VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) {
    if (buffer.size() >= bytes) {
        return false;
    }
    device.wait_idle();
    buffer = Buffer(device, std::max<VkDeviceSize>(bytes, buffer.size() * 2), usage);
    return true;
}

void append_skinned(std::vector<SkinnedVertex>& vertices, const model::Drawable& drawable, const model::Mesh& mesh) {
    std::array<std::uint16_t, 256> skin_matrix_of{};
    for (std::size_t place = 0; place < skin_matrix_of.size(); ++place) {
        skin_matrix_of[place] = static_cast<std::uint16_t>(drawable.skin_matrix_of(mesh, place));
    }
    const bool weighted = mesh.has_weights();
    const std::size_t per_vertex = mesh.weights_per_vertex;
    for (std::size_t v = 0; v < mesh.vertices.size(); ++v) {
        SkinnedVertex skinned{mesh.vertices[v], {}, {}};
        if (!weighted) {
            skinned.weights[0] = 255;
        }
        std::size_t used = 0;
        for (std::size_t k = 0; weighted && k < per_vertex; ++k) {
            const auto weight = mesh.bone_weights[v * per_vertex + k];
            if (weight == 0) {
                continue;
            }
            if (used == max_weights) {
                throw RenderError("a vertex with more than eight bone weights");
            }
            skinned.skin_matrices[used] = skin_matrix_of[mesh.bone_indices[v * per_vertex + k]];
            skinned.weights[used] = weight;
            ++used;
        }
        vertices.push_back(skinned);
    }
}

// Granny's matrices are row-major for row vectors, which is the memory layout of GLM's
// column-major matrices for column vectors.
glm::mat4 as_glm(const model::Matrix& matrix) {
    return glm::make_mat4(matrix.data());
}

std::vector<std::uint32_t> blended_vertices_of(const model::Drawable& drawable, const model::Mesh& mesh) {
    std::vector<bool> used(mesh.vertices.size(), false);
    for (const auto& batch : mesh.batches) {
        if (batch.texture && drawable.textures[*batch.texture].traits.has(data::TextureTraits::AlphaBlended)) {
            for (const auto index : std::span(mesh.indices).subspan(batch.first_index, batch.index_count)) {
                used[index] = true;
            }
        }
    }
    std::vector<std::uint32_t> vertices;
    for (std::uint32_t vertex = 0; vertex < used.size(); ++vertex) {
        if (used[vertex]) {
            vertices.push_back(vertex);
        }
    }
    return vertices;
}

bool fits_together(const model::Drawable& drawable) {
    for (const auto& texture : drawable.textures) {
        const auto& image = texture.image;
        const bool sized = image.width >= 1 && image.height >= 1 && image.width <= formats::Image::max_dimension &&
                           image.height <= formats::Image::max_dimension &&
                           image.rgba.size() == std::size_t{image.width} * image.height * 4;
        if (!image.rgba.empty() && !sized) {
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
    return std::all_of(drawable.leaves.begin(), drawable.leaves.end(), [&](const model::Leaf& leaf) {
        return leaf.model < drawable.models.size() && leaf.bone < drawable.models[leaf.model].bones.size() &&
               leaf.texture < drawable.textures.size();
    });
}

} // namespace

glm::mat4 ModelRenderer::axis_conversion() {
    return glm::rotate(glm::mat4(1.0F), -std::numbers::pi_v<float> / 2.0F, glm::vec3(1.0F, 0.0F, 0.0F));
}

glm::mat4 ModelRenderer::perspective(float vertical_field_of_view, float aspect, float near_plane, float far_plane) {
    auto projection = glm::perspectiveLH_ZO(vertical_field_of_view, aspect, near_plane, far_plane);
    // Vulkan's clip space has Y pointing down.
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
        skin_matrices_ = Buffer(device, sizeof(model::Matrix), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        instance_data_ = Buffer(device, sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        make_lighting_set();
        formats::Image white;
        white.width = 1;
        white.height = 1;
        white.rgba.assign(4, std::byte{0xFF});
        white_ = upload_texture(device_, std::span(&white, 1));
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
    std::vector<VkPipeline> pipelines(leaf_pipelines_.begin(), leaf_pipelines_.end());
    for (const auto& kind : pipelines_) {
        for (const auto& lit : kind) {
            pipelines.insert(pipelines.end(),
                             {lit.single_sided, lit.double_sided, lit.blended, lit.single_sided_mirrored,
                              lit.blended_mirrored});
        }
    }
    for (const auto pipeline : pipelines) {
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
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &set_layout_),
          "create the descriptor set layout");

    // The lightings, the lights and the skinning matrices of the poses.
    std::array<VkDescriptorSetLayoutBinding, 3> lighting{};
    for (std::uint32_t i = 0; i < lighting.size(); ++i) {
        lighting[i].binding = i;
        lighting[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        lighting[i].descriptorCount = 1;
        lighting[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | (i == 2 ? 0 : VK_SHADER_STAGE_FRAGMENT_BIT);
    }
    sets.bindingCount = static_cast<std::uint32_t>(lighting.size());
    sets.pBindings = lighting.data();
    check(vkCreateDescriptorSetLayout(device_.handle(), &sets, nullptr, &lighting_layout_),
          "create the lighting's descriptor set layout");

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
    check(vkCreatePipelineLayout(device_.handle(), &info, nullptr, &layout_), "create the pipeline layouts");
}

void ModelRenderer::make_pipelines(VkRenderPass render_pass) {
    std::array<VkShaderModule, 3> vertex{};
    VkShaderModule fragment = VK_NULL_HANDLE;
    VkShaderModule leaf_fragment = VK_NULL_HANDLE;
    const auto let_go = [&]() {
        for (const auto shader : {vertex[0], vertex[1], vertex[2], fragment, leaf_fragment}) {
            vkDestroyShaderModule(device_.handle(), shader, nullptr);
        }
    };
    try {
        vertex[0] = make_shader(device_, vertex_code);
        vertex[1] = make_shader(device_, skinned_vertex_code);
        vertex[2] = make_shader(device_, leaf_vertex_code);
        fragment = make_shader(device_, fragment_code);
        leaf_fragment = make_shader(device_, leaf_fragment_code);
        for (std::size_t kind = 0; kind < pipelines_.size(); ++kind) {
            const Shape shape = kind != 0 ? Shape::Skinned : Shape::Rigid;
            for (const bool sunlit : {false, true}) {
                const auto make = [&](bool double_sided, bool blended, bool mirrored) {
                    return make_pipeline(render_pass, vertex[kind], fragment, shape, sunlit, double_sided, blended,
                                         mirrored);
                };
                Pipelines& made = pipelines_[kind][sunlit ? 1 : 0];
                made.single_sided = make(false, false, false);
                made.double_sided = make(true, false, false);
                made.blended = make(false, true, false);
                made.single_sided_mirrored = make(false, false, true);
                made.blended_mirrored = make(false, true, true);
            }
        }
        for (const bool sunlit : {false, true}) {
            leaf_pipelines_[sunlit ? 1 : 0] =
                make_pipeline(render_pass, vertex[2], leaf_fragment, Shape::Leaves, sunlit, true, false, false);
        }
    } catch (...) {
        let_go();
        throw;
    }
    let_go();
}

VkPipeline ModelRenderer::make_pipeline(VkRenderPass render_pass, VkShaderModule vertex, VkShaderModule fragment,
                                        Shape shape, bool sunlit, bool double_sided, bool blended, bool mirrored) {
    const bool skinned = shape == Shape::Skinned;
    // The shaders' specialisation constant of that name.
    const VkBool32 sunlit_constant = sunlit ? VK_TRUE : VK_FALSE;
    const VkSpecializationMapEntry entry{0, 0, sizeof(sunlit_constant)};
    const VkSpecializationInfo constants{1, &entry, sizeof(sunlit_constant), &sunlit_constant};
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex;
    stages[0].pName = "main";
    stages[0].pSpecializationInfo = &constants;
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment;
    stages[1].pName = "main";
    stages[1].pSpecializationInfo = &constants;

    // A skinned vertex starts with the vertex as it is stored. A rigid mesh reads its instance
    // from a per-instance vertex binding, a skinned one from the push constants of its draw call.
    const std::uint32_t stride = skinned                   ? sizeof(SkinnedVertex)
                                 : shape == Shape::Leaves ? sizeof(LeafCorner)
                                                          : sizeof(model::Vertex);
    const std::array<VkVertexInputBindingDescription, 2> bindings{{
        {0, stride, VK_VERTEX_INPUT_RATE_VERTEX},
        {1, sizeof(InstanceData), VK_VERTEX_INPUT_RATE_INSTANCE},
    }};
    const std::uint32_t matrices = offsetof(SkinnedVertex, skin_matrices);
    const std::uint32_t weights = offsetof(SkinnedVertex, weights);
    const std::uint32_t column = sizeof(glm::vec4);
    std::vector<VkVertexInputAttributeDescription> attributes{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(model::Vertex, texture_coordinates)},
    };
    if (shape == Shape::Leaves) {
        attributes = {
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(LeafCorner, rest)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(LeafCorner, corner)},
            {2, 0, VK_FORMAT_R32_UINT, offsetof(LeafCorner, skin_matrix)},
        };
    }
    if (skinned) {
        attributes.insert(attributes.end(),
                          {
                              {3, 0, VK_FORMAT_R16G16B16A16_UINT, matrices},
                              {4, 0, VK_FORMAT_R16G16B16A16_UINT, matrices + 4 * sizeof(std::uint16_t)},
                              {5, 0, VK_FORMAT_R8G8B8A8_UNORM, weights},
                              {6, 0, VK_FORMAT_R8G8B8A8_UNORM, weights + 4},
                          });
    } else {
        // A mat4 attribute takes one location per column.
        attributes.insert(attributes.end(),
                          {
                              {3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, transform)},
                              {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, transform) + column},
                              {5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, transform) + 2 * column},
                              {6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, transform) + 3 * column},
                              {7, 1, VK_FORMAT_R32_UINT, offsetof(InstanceData, first_skin_matrix)},
                              {8, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, sphere)},
                              {9, 1, VK_FORMAT_R32_SFLOAT, offsetof(InstanceData, shade)},
                          });
    }
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = skinned ? 1 : 2;
    input.pVertexBindingDescriptions = bindings.data();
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
    raster.cullMode = double_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
    raster.frontFace = mirrored ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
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
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &lighting_pool_),
              "create the lighting's descriptor pool");
        VkDescriptorSetAllocateInfo allocate{};
        allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate.descriptorPool = lighting_pool_;
        allocate.descriptorSetCount = 1;
        allocate.pSetLayouts = &lighting_layout_;
        check(vkAllocateDescriptorSets(device_.handle(), &allocate, &lighting_set_), "make a set for the lighting");
    }
    const std::array<VkDescriptorBufferInfo, 3> buffers{{
        {lightings_.handle(), 0, VK_WHOLE_SIZE},
        {lights_.handle(), 0, VK_WHOLE_SIZE},
        {skin_matrices_.handle(), 0, VK_WHOLE_SIZE},
    }};
    std::array<VkWriteDescriptorSet, 3> writes{};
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

std::vector<ModelRenderer::InstanceLighting> ModelRenderer::write_lighting(const View& view,
                                                                           std::span<const Instance> instances,
                                                                           std::span<const std::uint32_t> drawn) {
    std::vector<LightingData> lightings;
    std::vector<LightData> lights;
    std::vector<InstanceLighting> numbers(drawn.size());
    std::optional<std::uint32_t> of_the_view;
    // `first_is_main` is of what lights an instance besides the sun.
    const auto begin = [&](const glm::vec3& ambient, const glm::vec3& specular, std::size_t light_count,
                           bool first_is_main = false) {
        lightings.push_back({glm::vec4(ambient, first_is_main ? 1.0F : 0.0F), glm::vec4(specular, 0.0F),
                             static_cast<std::uint32_t>(lights.size()), static_cast<std::uint32_t>(light_count), {}});
        return static_cast<std::uint32_t>(lightings.size() - 1);
    };
    const auto add = [&](const Light& light) {
        const bool far = !(light.range > 0.0F);
        lights.push_back({glm::vec4(far ? pointing(light.position) : light.position, far ? 0.0F : light.range),
                          glm::vec4(light.colour, 0.0F)});
    };
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        if (const auto& lighting = instances[drawn[i]].lighting) {
            numbers[i].index = begin(lighting->ambient, lighting->specular, lighting->lights.size());
            std::for_each(lighting->lights.begin(), lighting->lights.end(), add);
        } else if (lit_by_the_sun(view, instances[drawn[i]])) {
            numbers[i] = {no_lighting, true};
            if (const auto* beside = instances[drawn[i]].sunlit->beside) {
                numbers[i].index = begin(beside->ambient, beside->specular, beside->lights.size(),
                                         instances[drawn[i]].sunlit->beside_is_main);
                std::for_each(beside->lights.begin(), beside->lights.end(), add);
            }
        } else {
            if (!of_the_view) {
                of_the_view = begin(view.ambient, glm::vec3(0.0F), 1);
                add({view.light_direction, 0.0F, view.light_colour});
            }
            numbers[i].index = *of_the_view;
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

std::vector<std::uint32_t> ModelRenderer::write_skin_matrices(std::span<const Instance> instances,
                                                              std::span<const std::uint32_t> drawn) {
    constexpr auto not_written = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> first(drawn.size(), 0);
    // Of the instances in their model's pose, by model.
    std::vector<std::uint32_t> of_the_model(loaded_.size(), not_written);
    std::unordered_map<const model::Pose*, std::uint32_t> of_its_own;
    std::size_t count = 0;
    const auto place = [&count](const model::Pose& pose) {
        const auto at = static_cast<std::uint32_t>(count);
        count += pose.skin_matrices.size();
        return at;
    };
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const Instance& instance = instances[drawn[i]];
        if (instance.pose == nullptr) {
            auto& at = of_the_model[instance.model];
            if (at == not_written) {
                at = place(loaded_[instance.model]->pose);
            }
            first[i] = at;
        } else {
            const auto [found, is_new] = of_its_own.try_emplace(instance.pose, 0);
            if (is_new) {
                found->second = place(*instance.pose);
            }
            first[i] = found->second;
        }
    }
    if (make_room(device_, skin_matrices_, count * sizeof(model::Matrix))) {
        make_lighting_set();
    }
    const auto write = [this](const model::Pose& pose, std::uint32_t at) {
        std::memcpy(skin_matrices_.data() + at * sizeof(model::Matrix), pose.skin_matrices.data(),
                    pose.skin_matrices.size() * sizeof(model::Matrix));
    };
    for (std::size_t model = 0; model < of_the_model.size(); ++model) {
        if (of_the_model[model] != not_written) {
            write(loaded_[model]->pose, of_the_model[model]);
        }
    }
    for (const auto& [pose, at] : of_its_own) {
        write(*pose, at);
    }
    return first;
}

Image ModelRenderer::upload(const model::Texture& texture) {
    using Source = model::Texture::Source;
    // The game creates one mip level for a texture from a model's file and the full mip chain for
    // an image file. It creates one for a leaf's texture as well, which then shimmers in the
    // distance: mip levels that preserve the alpha-tested coverage show what that comes to.
    if (texture.source == Source::Sprite) {
        const auto drawn_from = static_cast<std::uint8_t>(masked_reference);
        return upload_texture(device_, formats::alpha_tested_mip_levels(texture.image, drawn_from));
    }
    if (texture.source == Source::Cache) {
        return upload_texture(device_, formats::mip_levels(texture.image));
    }
    return upload_texture(device_, std::span(&texture.image, 1));
}

VkDescriptorSet ModelRenderer::make_set(VkDescriptorPool pool, VkImageView view) {
    VkDescriptorSetAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate.descriptorPool = pool;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &set_layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    check(vkAllocateDescriptorSets(device_.handle(), &allocate, &set), "allocate a descriptor set");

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

ModelRenderer::BoundingSphere ModelRenderer::bounding_sphere(std::size_t model) const {
    return model < loaded_.size() ? loaded_[model]->bounds : BoundingSphere{};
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
        check(vkCreateDescriptorPool(device_.handle(), &pool, nullptr, &loaded->pool), "create the descriptor pool");
        loaded->white_set = make_set(loaded->pool, white_.view());

        for (auto& texture : drawable.textures) {
            LoadedTexture made;
            made.set = loaded->white_set;
            if (!texture.image.rgba.empty()) {
                made.image = upload(texture);
                made.set = make_set(loaded->pool, made.image.view());
                texture.image.rgba = {};
            }
            loaded->textures.push_back(std::move(made));
        }

        if (drawable.skin_matrix_count() > std::numeric_limits<std::uint16_t>::max()) {
            throw RenderError("a model with more bones than a vertex can index");
        }
        std::vector<model::Vertex> rigid;
        std::vector<SkinnedVertex> skinned;
        std::vector<std::uint32_t> indices;
        std::size_t model_count = 0;
        for (const auto& mesh : drawable.meshes) {
            LoadedMesh made;
            made.first_vertex = static_cast<std::uint32_t>(mesh.rigid ? rigid.size() : skinned.size());
            made.first_index = static_cast<std::uint32_t>(indices.size());
            made.skin_matrix = drawable.skin_matrix_of(mesh, 0);
            made.blended_vertices = blended_vertices_of(drawable, mesh);
            if (mesh.rigid) {
                rigid.insert(rigid.end(), mesh.vertices.begin(), mesh.vertices.end());
            } else {
                append_skinned(skinned, drawable, mesh);
            }
            indices.insert(indices.end(), mesh.indices.begin(), mesh.indices.end());
            loaded->meshes.push_back(std::move(made));
            model_count = std::max(model_count, mesh.model + 1);
        }
        // A leaf is a quad of two triangles, its four corners winding clockwise from the top left.
        std::vector<LeafCorner> corners;
        std::vector<const model::Leaf*> by_texture;
        for (const auto& leaf : drawable.leaves) {
            by_texture.push_back(&leaf);
            model_count = std::max(model_count, leaf.model + 1);
        }
        std::stable_sort(by_texture.begin(), by_texture.end(),
                         [](const model::Leaf* a, const model::Leaf* b) { return a->texture < b->texture; });
        for (const auto* leaf : by_texture) {
            if (loaded->leaf_batches.empty() || loaded->leaf_batches.back().texture != leaf->texture) {
                loaded->leaf_batches.push_back({static_cast<std::uint32_t>(indices.size()), 0, leaf->texture});
            }
            const auto first = static_cast<std::uint32_t>(corners.size());
            const auto rest = to_glm(drawable.bind_position(*leaf));
            const auto skin_matrix = static_cast<std::uint32_t>(drawable.skin_matrix_of(*leaf));
            for (const glm::vec2 corner : {glm::vec2(-0.5F, 0.5F), glm::vec2(0.5F, 0.5F), glm::vec2(0.5F, -0.5F),
                                           glm::vec2(-0.5F, -0.5F)}) {
                corners.push_back({rest, leaf->size, corner, leaf->phase_lead, skin_matrix});
            }
            indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
            loaded->leaf_batches.back().index_count += 6;
        }
        if (!corners.empty()) {
            loaded->leaf_corners =
                device_local_buffer(device_, std::as_bytes(std::span(corners)), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        }
        loaded->blended = std::any_of(loaded->meshes.begin(), loaded->meshes.end(), [](const LoadedMesh& mesh) {
            return !mesh.blended_vertices.empty();
        });
        loaded->skinned = std::any_of(drawable.meshes.begin(), drawable.meshes.end(),
                                      [](const model::Mesh& mesh) { return !mesh.rigid; });
        loaded->first_skinned_byte = rigid.size() * sizeof(model::Vertex);
        std::vector<std::byte> vertices(loaded->first_skinned_byte + skinned.size() * sizeof(SkinnedVertex));
        std::ranges::copy(std::as_bytes(std::span(rigid)), vertices.begin());
        std::ranges::copy(std::as_bytes(std::span(skinned)),
                          vertices.begin() + static_cast<std::ptrdiff_t>(loaded->first_skinned_byte));
        loaded->vertices = device_local_buffer(device_, vertices, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        loaded->indices = device_local_buffer(device_, std::as_bytes(std::span(indices)),
                                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        loaded->models.assign(model_count, BoundingSphere{});
        loaded->drawable = std::move(drawable);
        set_pose(*loaded, loaded->drawable.initial_pose());
    } catch (...) {
        release(*loaded);
        throw;
    }
    return loaded;
}

void ModelRenderer::set_pose(model::Pose pose, std::size_t model) {
    if (model >= loaded_.size()) {
        throw RenderError("a pose of a model that is not loaded");
    }
    set_pose(*loaded_[model], std::move(pose));
}

void ModelRenderer::set_pose(Loaded& loaded, model::Pose pose) {
    const auto& drawable = loaded.drawable;
    if (pose.skin_matrices.size() != drawable.skin_matrix_count()) {
        throw RenderError("a pose of another model than the one loaded");
    }
    loaded.pose = std::move(pose);
    loaded.skinned_positions.assign(drawable.meshes.size(), {});

    std::vector<glm::vec3> lowest(loaded.models.size(), glm::vec3(std::numeric_limits<float>::max()));
    std::vector<glm::vec3> highest(loaded.models.size(), glm::vec3(std::numeric_limits<float>::lowest()));
    const auto measure = [&](const model::Mesh& mesh, const glm::vec3& position) {
        lowest[mesh.model] = glm::min(lowest[mesh.model], position);
        highest[mesh.model] = glm::max(highest[mesh.model], position);
    };
    const auto bounding_sphere_around = [](const glm::vec3& low, const glm::vec3& high) {
        return low.x > high.x ? BoundingSphere{} : BoundingSphere{(low + high) * 0.5F, glm::length(high - low) * 0.5F};
    };
    for (std::size_t i = 0; i < drawable.meshes.size(); ++i) {
        const auto& mesh = drawable.meshes[i];
        if (mesh.rigid) {
            const auto transform = as_glm(loaded.pose.skin_matrices[loaded.meshes[i].skin_matrix]);
            for (const auto& vertex : mesh.vertices) {
                measure(mesh, glm::vec3(transform * glm::vec4(to_glm(vertex.position), 1.0F)));
            }
            continue;
        }
        auto places = drawable.skinned_positions(loaded.pose, i);
        for (const auto& place : places) {
            measure(mesh, to_glm(place));
        }
        if (!loaded.meshes[i].blended_vertices.empty()) {
            loaded.skinned_positions[i] = std::move(places);
        }
    }
    glm::vec3 lowest_of_all(std::numeric_limits<float>::max());
    glm::vec3 highest_of_all(std::numeric_limits<float>::lowest());
    for (std::size_t i = 0; i < loaded.models.size(); ++i) {
        loaded.models[i] = bounding_sphere_around(lowest[i], highest[i]);
        lowest_of_all = glm::min(lowest_of_all, lowest[i]);
        highest_of_all = glm::max(highest_of_all, highest[i]);
    }
    // The game's bounds of a model exclude its leaves, which must not be culled for that.
    const auto leaf_positions = drawable.leaf_positions(loaded.pose);
    for (std::size_t i = 0; i < drawable.leaves.size(); ++i) {
        const glm::vec3 half_extent(drawable.leaves[i].size * model::Leaf::extent);
        lowest_of_all = glm::min(lowest_of_all, to_glm(leaf_positions[i]) - half_extent);
        highest_of_all = glm::max(highest_of_all, to_glm(leaf_positions[i]) + half_extent);
    }
    loaded.bounds = bounding_sphere_around(lowest_of_all, highest_of_all);
}

const model::Pose& ModelRenderer::pose(std::size_t model) const {
    if (model >= loaded_.size()) {
        throw RenderError("a model that is not loaded");
    }
    return loaded_[model]->pose;
}

ModelRenderer::Instance ModelRenderer::attached(const Instance& body, std::size_t model, std::size_t bone,
                                                float scale_relative_to_body) const {
    const auto& bones = (body.pose != nullptr ? *body.pose : pose(body.model)).bones;
    if (bone >= bones.size()) {
        throw RenderError("a bone that the body does not have");
    }
    Instance instance = body;
    instance.model = model;
    instance.pose = nullptr;
    instance.transform = glm::scale(body.transform * as_glm(bones[bone]), glm::vec3(scale_relative_to_body));
    return instance;
}

void ModelRenderer::advance(float seconds) {
    const float frame = std::min(seconds, model::max_frame_time);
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
        const Instance first;
        draw(commands, extent, view, std::span(&first, 1));
    }
}

void ModelRenderer::check_instances(std::span<const Instance> instances) const {
    if (std::any_of(instances.begin(), instances.end(),
                    [this](const Instance& p) { return p.model >= loaded_.size(); })) {
        throw RenderError("a model that is not loaded");
    }
    const auto has_own_pose = [this](const Instance& p) {
        return p.pose != nullptr &&
               p.pose->skin_matrices.size() != loaded_[p.model]->drawable.skin_matrix_count();
    };
    if (std::any_of(instances.begin(), instances.end(), has_own_pose)) {
        throw RenderError("a pose of another model than the instance's");
    }
}

bool ModelRenderer::culled(const Frustum& frustum, const Instance& instance) const {
    if (instance.pose != nullptr) {
        return false;
    }
    const BoundingSphere& bound = loaded_[instance.model]->bounds;
    return frustum.excludes(glm::vec3(instance.transform * glm::vec4(bound.centre, 1.0F)),
                            bound.radius * max_scale(glm::mat3(instance.transform)) * culling_margin);
}

std::vector<bool> ModelRenderer::visible(const View& view, std::span<const Instance> instances) const {
    check_instances(instances);
    const Frustum frustum(view.projection * view.camera * view.world);
    std::vector<bool> seen(instances.size());
    for (std::size_t i = 0; i < instances.size(); ++i) {
        seen[i] = !culled(frustum, instances[i]);
    }
    return seen;
}

void ModelRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const View& view,
                         std::span<const Instance> instances) {
    check_instances(instances);
    drawn_ = 0;
    const glm::mat4 to_clip = view.projection * view.camera * view.world;

    // The instances that are drawn are binned into slices of view depth, front to back, so that
    // an occluder is drawn before what it hides. Within a slice, the instances of a model that
    // one draw call may cover are contiguous.
    struct Group {
        std::size_t model = 0;
        InstancingGroup together = InstancingGroup::All;
        std::uint32_t first = 0;
        std::uint32_t count = 0;
    };
    constexpr auto none = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> visible_instances;
    std::vector<float> view_depths;
    std::vector<bool> mirrored(instances.size());
    const Frustum frustum(to_clip);
    const glm::vec4 depth_of(to_clip[0][3], to_clip[1][3], to_clip[2][3], to_clip[3][3]);
    for (std::uint32_t i = 0; i < instances.size(); ++i) {
        if (culled(frustum, instances[i])) {
            continue;
        }
        visible_instances.push_back(i);
        mirrored[i] = glm::determinant(glm::mat3(instances[i].transform)) < 0.0F;
        view_depths.push_back(
            glm::dot(depth_of, instances[i].transform * glm::vec4(loaded_[instances[i].model]->bounds.centre, 1.0F)));
    }
    if (visible_instances.empty()) {
        return;
    }
    drawn_ = visible_instances.size();
    const DepthSlices slices(view_depths);
    constexpr auto kinds = static_cast<std::size_t>(InstancingGroup::kinds);
    const std::size_t cells_in_a_slice = loaded_.size() * kinds * 2;
    std::vector<std::uint32_t> cell_of(visible_instances.size());
    std::vector<std::uint32_t> group_of(DepthSlices::count * cells_in_a_slice, none);
    std::vector<Group> groups;
    for (std::size_t i = 0; i < visible_instances.size(); ++i) {
        const Instance& instance = instances[visible_instances[i]];
        const InstancingGroup together = instancing_group_of(view, instance);
        cell_of[i] = static_cast<std::uint32_t>(
            slices.of(view_depths[i]) * cells_in_a_slice +
            (instance.model * kinds + static_cast<std::size_t>(together)) * 2 +
                (mirrored[visible_instances[i]] ? 1 : 0));
        if (group_of[cell_of[i]] == none) {
            group_of[cell_of[i]] = 0;
            groups.push_back({instance.model, together, cell_of[i], 0});
        }
    }
    std::sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return a.first < b.first; });
    for (std::uint32_t group = 0; group < groups.size(); ++group) {
        group_of[groups[group].first] = group;
    }
    for (const auto cell : cell_of) {
        ++groups[group_of[cell]].count;
    }
    std::uint32_t grouped = 0;
    for (auto& group : groups) {
        group.first = grouped;
        grouped += std::exchange(group.count, 0);
    }
    // An instance's index in the instance buffer is its index here.
    std::vector<std::uint32_t> drawn(visible_instances.size());
    std::vector<std::uint32_t> instance_of(instances.size(), none);
    for (std::size_t i = 0; i < visible_instances.size(); ++i) {
        auto& group = groups[group_of[cell_of[i]]];
        instance_of[visible_instances[i]] = group.first + group.count++;
        drawn[instance_of[visible_instances[i]]] = visible_instances[i];
    }

    FrameData frame{to_clip, view.world, glm::vec4(view.camera_position, 1.0F)};
    if (view.fog) {
        frame.fog_colour = glm::vec4(view.fog->colour, 1.0F);
        frame.fog = {view.fog->start, view.fog->end, 0.0F, 0.0F};
    }
    if (view.sun) {
        frame.sun_offset_per_radius = glm::vec4(view.sun->offset_per_radius, view.sun->range_per_radius);
        frame.sun_offset = glm::vec4(view.sun->offset, 0.0F);
        frame.sun_colour = glm::vec4(view.sun->colour, 0.0F);
        frame.sun_ambient = glm::vec4(view.sun->ambient, 0.0F);
        frame.sun_ambient_boost = {view.sun->ambient_boost_in_shade, view.sun->ambient_boost_by_light, 0.0F, 0.0F};
    }
    frame.world_to_clip = view.projection * view.camera;
    frame.leaf_wind = {view.leaves.roll, view.leaves.phase, 0.0F, 0.0F};
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));
    const auto lighting = write_lighting(view, instances, drawn);
    const auto first_skin_matrix = write_skin_matrices(instances, drawn);
    make_room(device_, instance_data_, drawn.size() * sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const Instance& instance = instances[drawn[i]];
        InstanceData instance_data{instance.transform, first_skin_matrix[i]};
        if (lighting[i].by_the_sun) {
            instance_data.sphere = glm::vec4(instance.sunlit->centre, instance.sunlit->radius);
            instance_data.shade = instance.sunlit->shade;
        }
        std::memcpy(instance_data_.data() + i * sizeof(instance_data), &instance_data, sizeof(instance_data));
    }
    const auto pose_of = [this](const Instance& object) -> const model::Pose& {
        return object.pose != nullptr ? *object.pose : loaded_[object.model]->pose;
    };
    // The mesh-to-model transform of a rigid mesh of an instance.
    const auto mesh_transform_of = [&](const Instance& object, std::size_t mesh) {
        return as_glm(pose_of(object).skin_matrices[loaded_[object.model]->meshes[mesh].skin_matrix]);
    };

    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &lighting_set_, 0, nullptr);
    const VkBuffer instance_buffer = instance_data_.handle();
    const VkDeviceSize from_the_start = 0;
    vkCmdBindVertexBuffers(commands, 1, 1, &instance_buffer, &from_the_start);

    using data::TextureTraits;
    VkPipeline bound = VK_NULL_HANDLE;
    // The model whose vertex buffer is bound, and whether at its skinned vertices.
    std::pair<const Loaded*, bool> bound_vertices{nullptr, false};
    const Loaded* bound_model = nullptr;
    // For `instance_count` contiguous instances from `first_instance`, all with one lighting: of
    // a skinned mesh, one instance.
    const auto draw_batch = [&](const Loaded& loaded, std::size_t mesh, const model::Batch& batch,
                                std::uint32_t first_index, bool in_blended_pass, std::uint32_t first_instance,
                                std::uint32_t instance_count) {
        const auto& drawable = loaded.drawable;
        if (batch.texture && undefined_alpha == UndefinedAlpha::Clear && drawable.textures[*batch.texture].alpha_is_undefined()) {
            return;
        }
        const TextureTraits traits = batch.texture ? drawable.textures[*batch.texture].traits : TextureTraits{};
        const bool skinned = !drawable.meshes[mesh].rigid;
        const bool sunlit = lighting[first_instance].by_the_sun;
        const Pipelines& kind = pipelines_[skinned ? 1 : 0][sunlit ? 1 : 0];
        const bool turned_round = mirrored[drawn[first_instance]];
        // The alpha-blended pass culls by the model alone.
        const VkPipeline pipeline = in_blended_pass ? (turned_round ? kind.blended_mirrored : kind.blended)
                                    : traits.has(TextureTraits::DoubleSided) ? kind.double_sided
                                    : turned_round                           ? kind.single_sided_mirrored
                                                                             : kind.single_sided;
        if (pipeline != bound) {
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            bound = pipeline;
        }
        if (const std::pair vertices{&loaded, skinned}; vertices != bound_vertices) {
            const VkBuffer buffer = loaded.vertices.handle();
            const VkDeviceSize first_byte = skinned ? loaded.first_skinned_byte : 0;
            vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &first_byte);
            bound_vertices = vertices;
        }
        if (!in_blended_pass && &loaded != bound_model) {
            vkCmdBindIndexBuffer(commands, loaded.indices.handle(), 0, VK_INDEX_TYPE_UINT32);
            bound_model = &loaded;
        }
        BatchData constants;
        constants.scroll_u = loaded.meshes[mesh].scroll.u;
        constants.scroll_v = loaded.meshes[mesh].scroll.v;
        constants.alpha_reference =
            in_blended_pass ? blended_reference : traits.has(TextureTraits::AlphaTested) ? masked_reference : 0.0F;
        constants.lit = traits.has(TextureTraits::Unlit) ? 0.0F : 1.0F;
        constants.keeps_alpha = traits.keeps_alpha() ? 1.0F : 0.0F;
        constants.skin_matrix = static_cast<std::uint32_t>(loaded.meshes[mesh].skin_matrix);
        constants.lighting = lighting[first_instance].index;
        if (skinned) {
            const Instance& instance = instances[drawn[first_instance]];
            constants.first_skin_matrix = first_skin_matrix[first_instance];
            constants.transform = instance.transform;
            if (sunlit) {
                constants.sphere = glm::vec4(instance.sunlit->centre, instance.sunlit->radius);
                constants.shade = instance.sunlit->shade;
            }
        }
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           skinned ? sizeof(constants) : offsetof(BatchData, first_skin_matrix), &constants);
        const VkDescriptorSet set = batch.texture ? loaded.textures[*batch.texture].set : loaded.white_set;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
        vkCmdDrawIndexed(commands, batch.index_count, instance_count, first_index,
                         static_cast<std::int32_t>(loaded.meshes[mesh].first_vertex), first_instance);
    };
    const auto is_blended = [](const Loaded& loaded, const model::Batch& batch) {
        return batch.texture && loaded.drawable.textures[*batch.texture].traits.has(TextureTraits::AlphaBlended);
    };

    const auto draw_meshes = [&](const Loaded& loaded, bool rigid, std::uint32_t first_instance, std::uint32_t count) {
        for (std::size_t i = 0; i < loaded.meshes.size(); ++i) {
            const auto& mesh = loaded.drawable.meshes[i];
            if (mesh.rigid != rigid) {
                continue;
            }
            for (const auto& batch : mesh.batches) {
                if (!is_blended(loaded, batch)) {
                    draw_batch(loaded, i, batch, loaded.meshes[i].first_index + batch.first_index, false,
                               first_instance, count);
                }
            }
        }
    };
    // The leaves of contiguous instances, all with one lighting.
    const auto draw_leaves = [&](const Loaded& loaded, std::uint32_t first_instance, std::uint32_t instance_count) {
        if (loaded.leaf_batches.empty()) {
            return;
        }
        const bool sunlit = lighting[first_instance].by_the_sun;
        if (const VkPipeline pipeline = leaf_pipelines_[sunlit ? 1 : 0]; pipeline != bound) {
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            bound = pipeline;
        }
        const VkBuffer buffer = loaded.leaf_corners.handle();
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &from_the_start);
        bound_vertices = {nullptr, false};
        if (&loaded != bound_model) {
            vkCmdBindIndexBuffer(commands, loaded.indices.handle(), 0, VK_INDEX_TYPE_UINT32);
            bound_model = &loaded;
        }
        BatchData constants;
        constants.alpha_reference = masked_reference;
        constants.lighting = lighting[first_instance].index;
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           offsetof(BatchData, first_skin_matrix), &constants);
        for (const auto& batch : loaded.leaf_batches) {
            vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1,
                                    &loaded.textures[*batch.texture].set, 0, nullptr);
            vkCmdDrawIndexed(commands, batch.index_count, instance_count, batch.first_index, 0, first_instance);
        }
    };
    for (const auto& group : groups) {
        const Loaded& loaded = *loaded_[group.model];
        const bool own_poses =
            group.together == InstancingGroup::OwnPoses || group.together == InstancingGroup::OwnPosesSunlit;
        const bool one_by_one =
            group.together == InstancingGroup::None || group.together == InstancingGroup::NoneSunlit;
        const std::uint32_t most = one_by_one ? 1 : own_poses ? max_own_poses : group.count;
        for (std::uint32_t done = 0; done < group.count; done += most) {
            draw_meshes(loaded, true, group.first + done, std::min(most, group.count - done));
            draw_leaves(loaded, group.first + done, std::min(most, group.count - done));
        }
        // One instance per draw call, so that the skinning matrices an instance's vertices
        // read stay close together, and without instancing, which costs the GPU more for
        // these than it saves in draw calls.
        for (std::uint32_t done = 0; loaded.skinned && done < group.count; ++done) {
            draw_meshes(loaded, false, group.first + done, 1);
        }
    }

    std::vector<model::Blended> queue;
    std::size_t blended_indices = 0;
    for (const std::size_t object : visible_instances) {
        const Loaded& loaded = *loaded_[instances[object].model];
        if (!loaded.blended) {
            continue;
        }
        const glm::mat4 to_world = view.world * instances[object].transform;
        const float scale = glm::length(glm::vec3(to_world[0]));
        for (std::size_t i = 0; i < loaded.meshes.size(); ++i) {
            const auto& mesh = loaded.drawable.meshes[i];
            for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
                const auto& batch = mesh.batches[b];
                if (is_blended(loaded, batch)) {
                    const auto& sphere = loaded.models[mesh.model];
                    const auto centre = glm::vec3(to_world * glm::vec4(sphere.centre, 1.0F));
                    queue.push_back({i, b, std::max(glm::distance(centre, view.camera_position), sphere.radius * scale),
                                     object});
                    blended_indices += batch.index_count;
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
    std::map<std::pair<std::size_t, std::size_t>, std::vector<float>> depths;
    std::uint32_t written = 0;
    for (const auto& queued : queue) {
        const Instance& object = instances[queued.object];
        const Loaded& loaded = *loaded_[object.model];
        const auto& mesh = loaded.drawable.meshes[queued.mesh];
        const auto& batch = mesh.batches[queued.batch];
        auto& depth = depths[{queued.object, queued.mesh}];
        if (depth.empty()) {
            depth.resize(mesh.vertices.size());
            const glm::mat4 placed_to_clip =
                to_clip * object.transform * (mesh.rigid ? mesh_transform_of(object, queued.mesh) : glm::mat4(1.0F));
            const auto see = [&](std::uint32_t vertex, const formats::Vec3& position) {
                const auto clip = placed_to_clip * glm::vec4(to_glm(position), 1.0F);
                const float seen = clip.w != 0.0F ? clip.z / clip.w : 0.0F;
                depth[vertex] = triangle_order == TriangleOrder::Game ? seen : -seen;
            };
            const auto& vertices = loaded.meshes[queued.mesh].blended_vertices;
            if (mesh.rigid) {
                for (const auto vertex : vertices) {
                    see(vertex, mesh.vertices[vertex].position);
                }
            } else if (object.pose != nullptr) {
                const auto places = loaded.drawable.skinned_positions(*object.pose, queued.mesh, vertices);
                for (std::size_t i = 0; i < vertices.size(); ++i) {
                    see(vertices[i], places[i]);
                }
            } else {
                for (const auto vertex : vertices) {
                    see(vertex, loaded.skinned_positions[queued.mesh][vertex]);
                }
            }
        }
        const auto ordered =
            model::ordered_by_depth(std::span(mesh.indices).subspan(batch.first_index, batch.index_count), depth);
        std::memcpy(ordered_indices_.data() + written * sizeof(std::uint32_t), ordered.data(),
                    ordered.size() * sizeof(std::uint32_t));
        draw_batch(loaded, queued.mesh, batch, written, true, instance_of[queued.object], 1);
        written += batch.index_count;
    }
}

} // namespace odl::render
