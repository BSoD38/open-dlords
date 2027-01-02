#include "engine/render/sky_renderer.h"

#include "engine/render/pipeline.h"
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

constexpr std::uint32_t lines_per_star_pixel = 720;
constexpr double clock_parts_per_twinkle = 256.0;
constexpr float max_channel = 255.0F;
constexpr std::size_t vertices_per_quad = 6;
constexpr std::uint32_t quad_textures = 3;
// The moon's texture index, after those of the two cloud textures: sky_quad.frag.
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

glm::vec3 normalized_or(const glm::vec3& direction, const glm::vec3& otherwise) {
    const float length = glm::length(direction);
    return length > 0.0F ? direction / length : otherwise;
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

} // namespace

std::uint32_t SkyRenderer::star_size(std::uint32_t height) {
    return std::max(1U, height / lines_per_star_pixel);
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
        pool_ = make_descriptor_pool(device_, 2, {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * quad_textures}});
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
    star_layout_ = make_pipeline_layout(device_, {}, VK_SHADER_STAGE_VERTEX_BIT, sizeof(StarFrame));
    set_layout_ = make_set_layout(device_, 0, quad_textures);
    quad_layout_ = make_pipeline_layout(device_, {set_layout_}, VK_SHADER_STAGE_VERTEX_BIT, sizeof(glm::mat4));
    dome_set_layout_ = make_set_layout(device_, 0, 1);
    dome_layout_ = make_pipeline_layout(device_, {dome_set_layout_},
                                        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(DomeFrame));
}

void SkyRenderer::make_pipelines(VkRenderPass render_pass) {
    const VkVertexInputBindingDescription star{0, sizeof(StarData), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription star_attribute{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
    star_pipeline_ = make_pipeline(device_, {.vertex_shader = star_vertex_code,
                                             .fragment_shader = star_fragment_code,
                                             .bindings = std::span(&star, 1),
                                             .attributes = std::span(&star_attribute, 1),
                                             .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
                                             .cull_mode = VK_CULL_MODE_NONE,
                                             .depth_test = false,
                                             .depth_write = false,
                                             .layout = star_layout_,
                                             .render_pass = render_pass});

    const VkVertexInputBindingDescription corner{0, sizeof(Corner), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 3> corner_attributes{{
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Corner, position_and_texture)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Corner, coordinates)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Corner, light)},
    }};
    quad_pipeline_ = make_pipeline(device_, {.vertex_shader = quad_vertex_code,
                                             .fragment_shader = quad_fragment_code,
                                             .bindings = std::span(&corner, 1),
                                             .attributes = corner_attributes,
                                             .cull_mode = VK_CULL_MODE_NONE,
                                             .depth_test = false,
                                             .depth_write = false,
                                             .blend = alpha_blended(),
                                             .layout = quad_layout_,
                                             .render_pass = render_pass});

    const VkVertexInputBindingDescription dome{0, sizeof(model::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 3> dome_attributes{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(model::Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(model::Vertex, texture_coordinates)},
    }};
    // The same culling as the game's for every model that is not mirrored. A sky model is seen from inside.
    dome_pipeline_ = make_pipeline(device_, {.vertex_shader = dome_vertex_code,
                                             .fragment_shader = dome_fragment_code,
                                             .bindings = std::span(&dome, 1),
                                             .attributes = dome_attributes,
                                             .cull_mode = VK_CULL_MODE_BACK_BIT,
                                             .depth_test = false,
                                             .depth_write = false,
                                             .blend = alpha_blended(),
                                             .layout = dome_layout_,
                                             .render_pass = render_pass});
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

void SkyRenderer::set_textures(const sky::Textures& images) {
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
    const auto make = [&](const std::array<Image, 2>& two) {
        return make_set(device_, pool_, set_layout_, VK_NULL_HANDLE,
                        std::array{sampled(sampler_, two[0]), sampled(sampler_, two[1]), sampled(sampler_, moon_)});
    };
    usual_set_ = make(clouds_);
    red_sky_set_ = make(red_sky_clouds_);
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
    dome_pool_ = make_descriptor_pool(device_, part_count, {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, part_count}});
    for (auto& buffers : domes) {
        for (std::size_t i = 0; i < buffers.parts.size(); ++i) {
            buffers.parts[i].set = make_set(device_, dome_pool_, dome_set_layout_, VK_NULL_HANDLE,
                                            std::array{sampled(sampler_, buffers.textures[i])});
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
        const VkDeviceSize zero_offset = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &zero_offset);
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
    const glm::vec3 cloud_light = glm::floor(glm::make_vec3(view.cloud_light.data())) / max_channel;
    for (const auto& cloud : view.clouds) {
        add_quad(corners, cloud.corners, static_cast<float>(cloud.texture),
                 glm::vec4(cloud_light, static_cast<float>(cloud.opacity) / max_channel));
    }
    const bool domes_show = !view.domes.empty() && !domes_.empty();
    if (!domes_show && !stars_show && corners.empty()) {
        return;
    }

    set_viewport(commands, extent);
    const VkDeviceSize zero_offset = 0;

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
        const double parts =
            std::max(stars.seconds, 0.0) * double{sky::star_twinkles_per_second} * clock_parts_per_twinkle;
        frame.clock = static_cast<std::uint32_t>(std::fmod(parts, 4294967296.0));
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, star_pipeline_);
        vkCmdPushConstants(commands, star_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(frame), &frame);
        const VkBuffer buffer = stars_.handle();
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &zero_offset);
        vkCmdDraw(commands, 4, star_count_, 0, 0);
    }
    if (!corners.empty()) {
        const auto bytes = std::as_bytes(std::span(corners));
        make_room(device_, corners_, bytes.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        std::memcpy(corners_.data(), bytes.data(), bytes.size());
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, quad_pipeline_);
        vkCmdPushConstants(commands, quad_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4),
                           glm::value_ptr(to_clip));
        const VkDescriptorSet set = view.red_sky_clouds ? red_sky_set_ : usual_set_;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, quad_layout_, 0, 1, &set, 0, nullptr);
        const VkBuffer buffer = corners_.handle();
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &zero_offset);
        vkCmdDraw(commands, static_cast<std::uint32_t>(corners.size()), 1, 0, 0);
    }
}

} // namespace odl::render
