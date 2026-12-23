#pragma once

#include "odl/model/draw_rules.h"
#include "odl/model/drawable.h"
#include "odl/render/device.h"
#include "odl/render/gpu_memory.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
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

// Draws models the way the game does: what is not blended first, then the blended batches of
// them all without writing depth, and each texture by its traits.
class ModelRenderer {
public:
    // One of the models loaded, standing somewhere: `placement` goes before the world of the view.
    struct Placed {
        std::size_t model = 0;
        glm::mat4 placement{1.0F};
    };

    ModelRenderer(const Device& device, VkRenderPass render_pass);
    ~ModelRenderer();
    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    // Takes the place of every model loaded before, and shows it as the game shows a model it
    // has just made. Throws a RenderError, and keeps the models before, when an index of the new
    // one points outside what it holds.
    void load(model::Drawable drawable);
    // Loads one more model and gives its number. Throws as `load` does.
    std::size_t add(model::Drawable drawable);
    void clear();
    std::size_t count() const { return loaded_.size(); }
    // An empty one when there is no model of that number.
    const model::Drawable& drawable(std::size_t model = 0) const;
    // Puts the meshes where a posture of a loaded model has them. Throws a RenderError when the
    // posture is that of another model.
    void pose(model::Posture posture, std::size_t model = 0);
    // Moves the scrolling textures on by one frame.
    void advance(float seconds);
    // To be called inside the render pass, once for a frame: either the first model where the
    // view has the world, or the models of `placed`.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view, std::span<const Placed> placed);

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
    struct Loaded {
        model::Drawable drawable;
        model::Posture posture;
        // The vertices that bones move are not yet in `vertices` as the posture has them.
        bool deformed_stale = false;
        std::vector<LoadedTexture> textures;
        std::vector<LoadedMesh> meshes;
        std::vector<Sphere> models;
        Buffer vertices;
        Buffer indices;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        VkDescriptorSet white_set = VK_NULL_HANDLE;
    };

    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    VkPipeline make_pipeline(VkRenderPass render_pass, VkShaderModule vertex, VkShaderModule fragment, bool two_sided,
                             bool blended);
    void make_sampler();
    std::unique_ptr<Loaded> make(model::Drawable drawable);
    void release(Loaded& loaded);
    static void pose(Loaded& loaded, model::Posture posture);
    VkDescriptorSet make_set(VkDescriptorPool pool, VkImageView view);
    Image upload(const formats::Picture& picture, bool with_levels);
    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline one_sided_ = VK_NULL_HANDLE;
    VkPipeline two_sided_ = VK_NULL_HANDLE;
    VkPipeline blended_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    Buffer frame_data_;
    Image white_;

    std::vector<std::unique_ptr<Loaded>> loaded_;
    Buffer ordered_indices_;
    std::size_t ordered_capacity_ = 0;
};

} // namespace odl::render
