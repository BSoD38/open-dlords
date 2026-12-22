#pragma once

#include "odl/model/draw_rules.h"
#include "odl/model/drawable.h"
#include "odl/render/device.h"
#include "odl/render/gpu_memory.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace odl::render {

// The game's world: left-handed, Y up. Front faces are those that turn clockwise on the screen.
struct View {
    // The game stands every model up with a quarter turn about X; see `ModelRenderer::upright`.
    glm::mat4 world{1.0F};
    glm::mat4 camera{1.0F};
    glm::mat4 projection{1.0F};
    glm::vec3 eye{0.0F};
    // Towards the light. Lighting is the viewer's own; the game's lights belong to its levels.
    glm::vec3 light_direction{0.0F, 1.0F, 0.0F};
    glm::vec3 light_colour{0.6F};
    glm::vec3 ambient{0.5F};
};

// Draws a model the way the game does: what is not blended first, then the blended batches
// without writing depth, and each texture by its traits.
class ModelRenderer {
public:
    ModelRenderer(const Device& device, VkRenderPass render_pass);
    ~ModelRenderer();
    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    // Takes the place of the model loaded before, and shows it as the game shows a model it has
    // just made. Throws a RenderError, and keeps the model before, when an index of the new one
    // points outside what it holds.
    void load(model::Drawable drawable);
    const model::Drawable& drawable() const { return drawable_; }
    // Puts the meshes where a posture of the loaded model has them. Throws a RenderError when the
    // posture is that of another model.
    void pose(model::Posture posture);
    // Moves the scrolling textures on by one frame.
    void advance(float seconds);
    // To be called inside the render pass, once for a frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);

    // Turns the axes of a Granny file into the world's, as the game does.
    static glm::mat4 upright();
    // A projection for `View::projection` that takes the world to Vulkan's screen.
    static glm::mat4 perspective(float vertical_field_of_view, float aspect, float nearest, float farthest);

    enum class TriangleOrder {
        Game,          // nearest first, as the game sorts them
        FarthestFirst, // what blending wants
    };
    TriangleOrder triangle_order = TriangleOrder::Game;

    enum class UndefinedAlpha {
        Opaque, // the picture as it is stored
        Clear,  // nothing: what fresh memory gives the game
    };
    UndefinedAlpha undefined_alpha = UndefinedAlpha::Opaque;

private:
    struct LoadedTexture {
        Image image;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };
    struct LoadedMesh {
        std::uint32_t first_vertex = 0;
        std::uint32_t first_index = 0;
        model::Scroll scroll;
        glm::mat4 placement{1.0F};
    };
    struct Sphere {
        glm::vec3 centre{0.0F};
        float radius = 0;
    };

    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    VkPipeline make_pipeline(VkRenderPass render_pass, VkShaderModule vertex, VkShaderModule fragment, bool two_sided,
                             bool blended);
    void make_sampler();
    void unload();
    VkDescriptorSet make_set(VkImageView view);
    Image upload(const formats::Picture& picture, bool with_levels);
    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline one_sided_ = VK_NULL_HANDLE;
    VkPipeline two_sided_ = VK_NULL_HANDLE;
    VkPipeline blended_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    Buffer frame_data_;
    Image white_;
    VkDescriptorSet white_set_ = VK_NULL_HANDLE;

    model::Drawable drawable_;
    model::Posture posture_;
    // The vertices that bones move are not yet in `vertices_` as the posture has them.
    bool deformed_stale_ = false;
    std::vector<LoadedTexture> textures_;
    std::vector<LoadedMesh> meshes_;
    std::vector<Sphere> models_;
    Buffer vertices_;
    Buffer indices_;
    Buffer ordered_indices_;
};

} // namespace odl::render
