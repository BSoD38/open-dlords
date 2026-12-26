#include "engine/render/billboard_renderer.h"

#include "engine/render/pipeline.h"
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
    float along_its_axes;
    glm::vec3 colour;
    glm::vec3 across;
    glm::vec3 up;
};

struct Batch {
    const VkDescriptorSet set;
    glm::vec2 uv_extent;
    effects::Blend blend;
    std::uint32_t first;
    std::uint32_t count;
};

VkPipelineColorBlendAttachmentState blending(effects::Blend blend) {
    // The alpha of the render target stays as it is.
    auto state = alpha_blended(VK_BLEND_FACTOR_ZERO);
    state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    if (blend == effects::Blend::Additive) {
        // The game's second factor is the alpha of its render target, which has none and so
        // reads as 1.
        state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    } else if (blend == effects::Blend::Multiply) {
        state.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
    }
    return state;
}

} // namespace

BillboardRenderer::BillboardRenderer(const Device& device, VkRenderPass render_pass) : device_(device) {
    try {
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
        instances_ = Buffer(device, fewest_instances * sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        set_texture(0, std::vector{formats::Image{1, 1, false, std::vector<std::byte>(4, std::byte{255})}});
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
    for (const auto pool : pool_.pools) {
        vkDestroyDescriptorPool(device, pool, nullptr);
    }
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

void BillboardRenderer::make_pipelines(VkRenderPass render_pass) {
    set_layout_ = make_set_layout(device_, VK_SHADER_STAGE_VERTEX_BIT, 1);
    layout_ = make_pipeline_layout(device_, {set_layout_}, VK_SHADER_STAGE_VERTEX_BIT, sizeof(BatchData));
    // One instance per billboard: the vertex shader generates its four corners.
    const VkVertexInputBindingDescription binding{0, sizeof(InstanceData), VK_VERTEX_INPUT_RATE_INSTANCE};
    const std::array<VkVertexInputAttributeDescription, 5> attributes{{
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, centre)},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, half_width)},
        {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(InstanceData, colour)},
        {3, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(InstanceData, across)},
        {4, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(InstanceData, up)},
    }};
    for (std::size_t i = 0; i < pipelines_.size(); ++i) {
        pipelines_[i] = make_pipeline(device_, {.vertex_shader = vertex_code,
                                                .fragment_shader = fragment_code,
                                                .bindings = std::span(&binding, 1),
                                                .attributes = attributes,
                                                .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
                                                .cull_mode = VK_CULL_MODE_NONE,
                                                .depth_write = false,
                                                .blend = blending(static_cast<effects::Blend>(i)),
                                                .layout = layout_,
                                                .render_pass = render_pass});
    }
}

void BillboardRenderer::set_texture(std::uint16_t number, std::span<const formats::Image> frames) {
    if (has_texture(number)) {
        throw RenderError("the billboards have effect texture " + std::to_string(number) + " already");
    }
    Texture texture;
    texture.frames = upload_texture_array(device_, frames);
    texture.set = make_set(device_, pool_, set_layout_, frame_data_.handle(), sampled(sampler_, texture.frames));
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
        const glm::vec3 across(billboard.across.x, billboard.across.y, billboard.across.z);
        const glm::vec3 up(billboard.up.x, billboard.up.y, billboard.up.z);
        const bool along_its_axes = across != glm::vec3(0.0F) || up != glm::vec3(0.0F);
        // shortcut: a quad along its own axes is clipped by the view's frustum, not at the game's
        // two depths; give the pixel shader the view depth if a beam or a ring shows too near.
        if (!along_its_axes && (depth < nearest || depth > farthest)) {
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
                             billboard.half_height * view.world_unit, static_cast<float>(billboard.frame),
                             along_its_axes ? 1.0F : 0.0F,
                             {billboard.colour[0], billboard.colour[1], billboard.colour[2]}, across, up});
    }
    if (instances.empty()) {
        return;
    }
    const auto bytes = std::as_bytes(std::span(instances));
    make_room(device_, instances_, bytes.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    std::memcpy(instances_.data(), bytes.data(), bytes.size());

    FrameData frame{};
    frame.view_projection = to_clip;
    // The rows of a perspective projection that give x and y hold the camera's right and up axes,
    // each times how far a unit along it moves a vertex in clip space. Vulkan's y points down.
    frame.clip_per_unit = {glm::length(glm::vec3(to_clip[0][0], to_clip[1][0], to_clip[2][0])),
                           glm::length(glm::vec3(to_clip[0][1], to_clip[1][1], to_clip[2][1])), 0.0F, 0.0F};
    std::memcpy(frame_data_.data(), &frame, sizeof(frame));

    set_viewport(commands, extent);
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
