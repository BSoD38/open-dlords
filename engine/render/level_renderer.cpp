#include "engine/render/level_renderer.h"

#include "engine/formats/mip_levels.h"
#include "engine/render/pipeline.h"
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
    constexpr VkShaderStageFlags both_stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    frame_layout_ = make_set_layout(device_, both_stages, 0);
    set_layout_ = make_set_layout(device_, 0, wall_textures);
    layout_ = make_pipeline_layout(device_, {set_layout_, frame_layout_}, both_stages, sizeof(ModelData));
    water_set_layout_ = make_set_layout(device_, 0, water_textures);
    water_layout_ = make_pipeline_layout(device_, {water_set_layout_, frame_layout_}, both_stages, sizeof(WaterData));
}

void LevelRenderer::make_frame_data() {
    frame_data_ = Buffer(device_, sizeof(FrameData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame_pool_ = make_descriptor_pool(device_, 1, {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}});
    frame_set_ = make_set(device_, frame_pool_, frame_layout_, frame_data_.handle(), {});
}

// The walls and the water of a frame share one uniform buffer.
void LevelRenderer::write_frame_data() {
    FrameData frame;
    if (fog) {
        frame.fog_colour = {fog->colour[0], fog->colour[1], fog->colour[2], fog->wall_opacity};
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
    const VkVertexInputBindingDescription binding{0, sizeof(level::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 5> attributes{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(level::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(level::Vertex, texture_coordinates)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(level::Vertex, lightmap_coordinates)},
        {3, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(level::Vertex, normal)},
        {4, 0, VK_FORMAT_R16G16_UINT, offsetof(level::Vertex, lightmap_axes)},
    }};
    pipeline_ = make_pipeline(device_, {.vertex_shader = vertex_code,
                                        .fragment_shader = fragment_code,
                                        .bindings = std::span(&binding, 1),
                                        .attributes = attributes,
                                        .layout = layout_,
                                        .render_pass = render_pass});
    // Water is double-sided and alpha-blended, and it writes depth.
    water_pipeline_ = make_pipeline(device_, {.vertex_shader = water_vertex_code,
                                              .fragment_shader = water_fragment_code,
                                              .bindings = std::span(&binding, 1),
                                              .attributes = attributes,
                                              .cull_mode = VK_CULL_MODE_NONE,
                                              .depth_compare = VK_COMPARE_OP_GREATER,
                                              .blend = alpha_blended(VK_BLEND_FACTOR_SRC_ALPHA),
                                              .layout = water_layout_,
                                              .render_pass = render_pass});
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
        pool_ = make_descriptor_pool(
            device_, wall_sets + 1,
            {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, wall_textures * wall_sets + water_textures}});

        lightmap_ = upload_texture(device_, std::span(&mesh.lightmap, 1));
        const auto light = sampled(lightmap_sampler_, lightmap_);
        textures_.resize(textures.size());
        for (std::size_t i = 0; i < textures.size(); ++i) {
            if (!used[i]) {
                continue;
            }
            textures_[i].image = upload_texture(device_, textures[i]);
            textures_[i].set = make_set(device_, pool_, set_layout_, VK_NULL_HANDLE,
                                        std::array{sampled(sampler_, textures_[i].image), light});
        }
        if (with_water) {
            waves_ = upload_rg8_snorm(device_, {water->bump_map.width, water->bump_map.height}, water->bump_map.slopes);
            mirrored_ = upload_texture(device_, formats::mip_levels(water->reflection));
            water_set_ = make_set(device_, pool_, water_set_layout_, VK_NULL_HANDLE,
                                  std::array{sampled(sampler_, waves_), sampled(sampler_, mirrored_), light});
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
    set_viewport(commands, extent);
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
    set_viewport(commands, extent);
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
