#pragma once

#include "engine/model/draw_rules.h"
#include "engine/model/drawable.h"
#include "engine/model/wind.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/sight.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace odl::render {

// What a model keeps of its own colour falls evenly from all of it `start` from the eye to
// nothing `end` from it, in the units of the view's world.
struct Fog {
    glm::vec3 colour{0.0F};
    float start = 0;
    float end = 0;
};

// The light of the day outdoors, as far as it is the same for every model. A copy that is
// placed in the sun has a light of its own from it, by the ball the copy is taken for and the
// shade it stands in: docs/systems/model-drawing.md#the-sun.
struct Sun {
    // Where a copy's light stands from the middle of its ball, in the units of the view's world:
    // `aside_by_radius` for each unit of the ball's radius, and `raised`.
    glm::vec3 aside_by_radius{0.0F};
    glm::vec3 raised{0.0F};
    // How far the light reaches for each unit of the ball's radius: one unit at the least.
    float reach_by_radius = 0;
    // What a copy in no shade takes of the light where it is at full strength, and the ambient
    // light that comes with it. A copy in shade takes as much less of both.
    glm::vec3 colour{0.0F};
    glm::vec3 ambient{0.0F};
    // Added to each part of the ambient light, 1 at the most: `lift_in_shade` in full shade, and
    // `lift_by_light` more in none.
    float lift_in_shade = 0;
    float lift_by_light = 0;
};

// The game's world: left-handed, Y up. Front faces are those that turn clockwise on the screen.
struct View {
    // The game stands every model up with a quarter turn about X; see `ModelRenderer::upright`.
    glm::mat4 world{1.0F};
    glm::mat4 camera{1.0F};
    glm::mat4 projection{1.0F};
    glm::vec3 eye{0.0F};
    // The light on a model that is placed without lighting of its own: a far one, from this way.
    glm::vec3 light_direction{0.0F, 1.0F, 0.0F};
    glm::vec3 light_colour{0.6F};
    glm::vec3 ambient{0.5F};
    std::optional<Fog> fog = std::nullopt;
    // The light on a model that is placed in the sun.
    std::optional<Sun> sun = std::nullopt;
    model::LeafSway leaves;
};

// A light on a model, in the world as the eye of the view is.
struct Light {
    glm::vec3 place{0.0F, 1.0F, 0.0F};
    // Its strength falls evenly from full at the light to nothing this far from it. 0 makes a
    // far light, as strong everywhere, whose `place` is the way towards it.
    float range = 0;
    glm::vec3 colour{1.0F};
};

// The light on one placed model, summed as the game's shaders sum it:
// docs/systems/model-drawing.md.
struct Lighting {
    // The main light first, and as many as there are. They are read when the model is drawn.
    std::span<const Light> lights;
    glm::vec3 ambient{0.0F};
    // What the main light adds where the surface mirrors it towards the eye.
    glm::vec3 highlight{0.0F};
};

// Draws models the way the game does: what is not blended first, then the blended batches of
// them all without writing depth, and each texture by its traits. A copy that stands as its
// model was posed is left out when the sphere measured around the model is out of sight. What
// is not blended is drawn from near to far, and the rigid meshes of it by instancing where
// copies of a model in the light of the view, or in the sun, are about as far. The leaves of a
// model are squares that face the eye, drawn with what is not blended: model_leaf.vert.
class ModelRenderer {
public:
    struct Sphere {
        glm::vec3 centre{0.0F};
        float radius = 0;
    };

    // What a copy in the sun stands in: the ball it is taken for, in the world as the eye of the
    // view is, and what it has of the day's light there, from 0 to 1.
    struct InTheSun {
        glm::vec3 centre{0.0F};
        float radius = 0;
        float shade = 1;
    };

    // One of the models loaded, standing somewhere: `placement` goes before the world of the view.
    // A placement that mirrors the model has its faces culled the other way round, as the game
    // culls those of an object it draws mirrored.
    struct Placed {
        std::size_t model = 0;
        glm::mat4 placement{1.0F};
        // Without it the model is in the sun, or in the light of the view.
        std::optional<Lighting> lighting = std::nullopt;
        // Where its bones are, read when the model is drawn. Without it the model stands as
        // `pose` left it. A copy with a posture of its own is drawn wherever it is.
        const model::Posture* posture = nullptr;
        // Counts in a view that has a sun, for a copy without lighting of its own.
        std::optional<InTheSun> in_the_sun = std::nullopt;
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
    // Around a loaded model as `pose` left it, with its leaves, in the axes of its file.
    Sphere bound(std::size_t model = 0) const;
    // Stands a loaded model in a posture, for every copy of it that is placed without one of its
    // own, and measures it there as the game measures an object it places: the ball by which the
    // blended pass orders the model is the one around its vertices in this posture. Throws a
    // RenderError when the posture is that of another model.
    void pose(model::Posture posture, std::size_t model = 0);
    // The posture a loaded model stands in. Throws a RenderError when there is no such model.
    const model::Posture& posture(std::size_t model = 0) const;
    // A copy of `model` as a placed body holds it at the bone of that number of the body's first
    // model: where the bone is in the body's posture, lit as the body is, and `against_the_body`
    // times as large as the body's placement would make it (`model::size_against_body`). Throws
    // a RenderError for a body that is not loaded or has no such bone.
    Placed held(const Placed& body, std::size_t model, std::size_t bone, float against_the_body) const;
    // Moves the scrolling textures on by one frame.
    void advance(float seconds);
    // To be called inside the render pass, once for a frame: either the first model where the
    // view has the world, or the models of `placed`. Throws a RenderError before anything is drawn
    // when one of them is not loaded or has the posture of another model.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view, std::span<const Placed> placed);
    // Which of `placed` a draw with that view would not leave out. Throws as `draw` does.
    std::vector<bool> in_sight(const View& view, std::span<const Placed> placed) const;
    // How many copies the last draw did not leave out.
    std::size_t drawn() const { return drawn_; }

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
        // Among the vertices of its kind, rigid or skinned.
        std::uint32_t first_vertex = 0;
        std::uint32_t first_index = 0;
        model::Scroll scroll;
        // The place in a posture's skin matrices of the one that moves a rigid mesh.
        std::size_t skin_matrix = 0;
        // The vertices of its blended batches, whose triangles are ordered by their depth.
        std::vector<std::uint32_t> blended_vertices;
    };
    struct Loaded {
        model::Drawable drawable;
        model::Posture posture;
        // In `posture`: for each skinned mesh that has blended batches, where its vertices are.
        std::vector<std::vector<formats::Vec3>> skinned_places;
        std::vector<LoadedTexture> textures;
        std::vector<LoadedMesh> meshes;
        std::vector<Sphere> models;
        // Around every vertex and leaf in `posture`.
        Sphere bound;
        // The rigid vertices, then from `first_skinned_byte` the skinned ones.
        Buffer vertices;
        VkDeviceSize first_skinned_byte = 0;
        Buffer indices;
        // Four corners a leaf, and the leaves of each texture one after another.
        Buffer leaf_corners;
        std::vector<model::Batch> leaf_batches;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        VkDescriptorSet white_set = VK_NULL_HANDLE;
        // Has a batch for the blended pass.
        bool blended = false;
        // Has a skinned mesh.
        bool skinned = false;
    };

    void make_layouts();
    void make_pipelines(VkRenderPass render_pass);
    enum class Shape { Rigid, Skinned, Leaves };
    VkPipeline make_pipeline(VkRenderPass render_pass, VkShaderModule vertex, VkShaderModule fragment, Shape shape,
                             bool in_the_sun, bool two_sided, bool blended, bool mirrored);
    void make_sampler();
    void make_lighting_set();
    void check_placed(std::span<const Placed> placed) const;
    bool culled(const Frustum& frustum, const Placed& copy) const;
    // What follows is for the copies of `placed` that are drawn, by their numbers in it.

    // Hands their lighting to the shaders and gives the number of each one's.
    std::vector<std::uint32_t> write_lighting(const View& view, std::span<const Placed> placed,
                                              std::span<const std::uint32_t> drawn);
    // Hands their postures to the shaders and gives where the skin matrices of each one's start.
    std::vector<std::uint32_t> write_skin_matrices(std::span<const Placed> placed,
                                                   std::span<const std::uint32_t> drawn);
    std::unique_ptr<Loaded> make(model::Drawable drawable);
    void release(Loaded& loaded);
    static void pose(Loaded& loaded, model::Posture posture);
    VkDescriptorSet make_set(VkDescriptorPool pool, VkImageView view);
    Image upload(const model::Texture& texture);
    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout lighting_layout_ = VK_NULL_HANDLE;
    VkDescriptorPool lighting_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet lighting_set_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    struct Pipelines {
        VkPipeline one_sided = VK_NULL_HANDLE;
        VkPipeline two_sided = VK_NULL_HANDLE;
        VkPipeline blended = VK_NULL_HANDLE;
        // For copies that are placed mirrored.
        VkPipeline one_sided_mirrored = VK_NULL_HANDLE;
        VkPipeline blended_mirrored = VK_NULL_HANDLE;
    };
    // For rigid meshes, then for skinned ones: of copies in a lighting, then of copies in the sun.
    std::array<std::array<Pipelines, 2>, 2> pipelines_;
    // For leaves, of copies in a lighting and of copies in the sun.
    std::array<VkPipeline, 2> leaf_pipelines_{};
    VkSampler sampler_ = VK_NULL_HANDLE;
    Buffer frame_data_;
    Buffer lightings_;
    Buffer lights_;
    Buffer skin_matrices_;
    Buffer instances_;
    Image white_;

    std::vector<std::unique_ptr<Loaded>> loaded_;
    Buffer ordered_indices_;
    std::size_t ordered_capacity_ = 0;
    std::size_t drawn_ = 0;
};

} // namespace odl::render
