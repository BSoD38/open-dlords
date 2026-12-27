#pragma once

#include "engine/model/draw_rules.h"
#include "engine/model/drawable.h"
#include "engine/model/wind.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"
#include "engine/render/culling.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace odl::render {

// Linear distance fog: a model keeps all of its own colour up to `start` from the camera and
// none of it from `end`, in world units.
struct Fog {
    glm::vec3 colour{0.0F};
    float start = 0;
    float end = 0;
};

// The sunlight outdoors, as far as it is the same for every model. An instance in the sun has a
// light of its own from it, by the instance's bounding sphere and the shade it is in:
// docs/systems/model-drawing.md#the-sun.
struct Sun {
    // The position of an instance's light relative to the centre of its bounding sphere, in world
    // units: `offset_per_radius` for each unit of the sphere's radius, plus `offset`.
    glm::vec3 offset_per_radius{0.0F};
    glm::vec3 offset{0.0F};
    // The light's range for each unit of the sphere's radius: one unit at the least.
    float range_per_radius = 0;
    // The light's colour at full intensity for an instance in no shade, and the ambient light
    // that comes with it. Shade scales both down alike.
    glm::vec3 colour{0.0F};
    glm::vec3 ambient{0.0F};
    // Added to each channel of the ambient light, clamped to 1: `ambient_boost_in_shade` in full
    // shade, and `ambient_boost_by_light` more in none.
    float ambient_boost_in_shade = 0;
    float ambient_boost_by_light = 0;
};

// The game's world space: left-handed, Y up. Front faces wind clockwise on screen.
struct View {
    // The game applies a 90-degree rotation about X to every model; see
    // `ModelRenderer::axis_conversion`.
    glm::mat4 world{1.0F};
    glm::mat4 camera{1.0F};
    glm::mat4 projection{1.0F};
    glm::vec3 camera_position{0.0F};
    // The light on an instance without lighting of its own: directional, from this direction.
    glm::vec3 light_direction{0.0F, 1.0F, 0.0F};
    glm::vec3 light_colour{0.6F};
    glm::vec3 ambient{0.5F};
    std::optional<Fog> fog = std::nullopt;
    // The light on an instance in the sun.
    std::optional<Sun> sun = std::nullopt;
    model::LeafSway leaves;
};

// A light on a model, in world space as `View::camera_position` is.
struct Light {
    glm::vec3 position{0.0F, 1.0F, 0.0F};
    // Its intensity falls off linearly from full at the light to zero at this distance. 0 makes
    // a directional light, of constant intensity, whose `position` is the direction towards it.
    float range = 0;
    glm::vec3 colour{1.0F};
};

// The lighting of one instance, summed as the game's shaders sum it:
// docs/systems/model-drawing.md.
struct Lighting {
    // The main light first, and as many as there are. They are read when the instance is drawn.
    std::span<const Light> lights;
    glm::vec3 ambient{0.0F};
    // The colour of the main light's specular highlight.
    glm::vec3 specular{0.0F};
};

// Draws models the way the game does: the batches that are not alpha-blended first, then the
// alpha-blended batches of them all without depth writes, and each texture by its traits. An
// instance in its model's pose is culled when the model's bounding sphere is outside the view
// frustum. The first pass is sorted front to back, and its rigid meshes are instanced where
// instances of a model in the view's light, or in the sun, are at about the same depth. The
// leaves of a model are camera-facing quads, drawn in the first pass: model_leaf.vert.
class ModelRenderer {
public:
    struct BoundingSphere {
        glm::vec3 centre{0.0F};
        float radius = 0;
    };

    // Of an instance in the sun: its bounding sphere, in world space as `View::camera_position` is, and the
    // fraction of the sunlight that reaches it there, from 0 to 1.
    struct Sunlit {
        glm::vec3 centre{0.0F};
        float radius = 0;
        float shade = 1;
        // What lights the instance besides the sun, read when the instance is drawn: its lights
        // are summed with the ambient light, to which its own is added. Null for nothing.
        const Lighting* beside = nullptr;
        // The first of those lights is the instance's main light, with its specular highlight,
        // and the sun is summed with the others.
        bool beside_is_main = false;
    };

    // An instance of a loaded model: `transform` is its model-to-world matrix, applied before
    // `View::world`. A transform that mirrors the model is drawn with the front-face winding
    // flipped, as the game culls an object it draws mirrored.
    struct Instance {
        std::size_t model = 0;
        glm::mat4 transform{1.0F};
        // Without it the instance is lit by the sun, or by the view's light.
        std::optional<Lighting> lighting = std::nullopt;
        // Its pose, read when the instance is drawn. Without it the instance is in the pose
        // `set_pose` gave its model. An instance with a pose of its own is never culled.
        const model::Pose* pose = nullptr;
        // Applies in a view that has a sun, to an instance without lighting of its own.
        std::optional<Sunlit> sunlit = std::nullopt;
        // shortcut: of its alpha-blended batches alone, which is all that the models of effects
        // have; blend the others too once something made of them fades.
        float opacity = 1.0F;
    };

    ModelRenderer(const Device& device, VkRenderPass render_pass);
    ~ModelRenderer();
    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    // Replaces every model loaded before, in the pose the game gives a model it has just
    // created. Throws a RenderError, and keeps the models loaded before, when an index of the
    // new one is out of range.
    void load(model::Drawable drawable);
    // Loads one more model and returns its index. Throws as `load` does.
    std::size_t add(model::Drawable drawable);
    void clear();
    std::size_t count() const { return loaded_.size(); }
    // An empty one when there is no model at that index.
    const model::Drawable& drawable(std::size_t model = 0) const;
    // The model-space bounding sphere, leaves included, of a loaded model in the pose `set_pose` gave it.
    BoundingSphere bounding_sphere(std::size_t model = 0) const;
    // Sets the pose of a loaded model, for every instance of it without a pose of its own, and
    // computes its bounds in that pose as the game does for an object it places: the bounding
    // sphere by which the blended pass sorts the model is that of its vertices in this pose.
    // Throws a RenderError when the pose is that of another model.
    void set_pose(model::Pose pose, std::size_t model = 0);
    // The pose of a loaded model. Throws a RenderError when there is no such model.
    const model::Pose& pose(std::size_t model = 0) const;
    // An instance of `model` attached to the bone at index `bone` of the first model of a
    // body's instance: at the bone's transform in the body's pose, lit as the body is, and
    // `scale_relative_to_body` times the scale the body's transform would give it
    // (`model::size_against_body`). Throws a RenderError for a body that is not loaded or
    // has no such bone.
    Instance attached(const Instance& body, std::size_t model, std::size_t bone, float scale_relative_to_body) const;
    // Advances the UV scrolling by one frame.
    void advance(float seconds);
    // To be called inside the render pass, once per frame: either the first model with an
    // identity transform, or `instances`. Throws a RenderError before anything is drawn when one
    // of them is not loaded or has the pose of another model.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view, std::span<const Instance> instances);
    // Which of `instances` a draw with that view would not cull. Throws as `draw` does.
    std::vector<bool> visible(const View& view, std::span<const Instance> instances) const;
    // How many instances the last draw did not cull.
    std::size_t drawn() const { return drawn_; }

    // Converts the model space of a Granny file to world space, as the game does.
    static glm::mat4 axis_conversion();
    // A perspective projection for `View::projection`, into Vulkan's clip space. Depth is
    // reversed, 1 at the near plane and 0 at the far one: a float depth buffer is then precise
    // far away.
    static glm::mat4 perspective(float vertical_field_of_view, float aspect, float near_plane, float far_plane);

    enum class TriangleOrder {
        Game,          // front to back, as the game sorts them
        BackToFront, // back to front, as alpha blending needs
    };
    TriangleOrder triangle_order = TriangleOrder::Game;

    enum class UndefinedAlpha {
        Opaque, // the texture as it is stored
        Clear,  // transparent: what fresh memory gives the game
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
        // The index in a pose's skinning matrices of the one that transforms a rigid mesh.
        std::size_t skin_matrix = 0;
        // The vertices of its alpha-blended batches, whose triangles are sorted by depth.
        std::vector<std::uint32_t> blended_vertices;
    };
    struct Loaded {
        model::Drawable drawable;
        model::Pose pose;
        // In `pose`: for each skinned mesh that has blended batches, its skinned positions.
        std::vector<std::vector<formats::Vec3>> skinned_positions;
        std::vector<LoadedTexture> textures;
        std::vector<LoadedMesh> meshes;
        std::vector<BoundingSphere> models;
        // The bounding sphere of every vertex and leaf in `pose`.
        BoundingSphere bounds;
        // The rigid vertices, then from `first_skinned_byte` the skinned ones.
        Buffer vertices;
        VkDeviceSize first_skinned_byte = 0;
        Buffer indices;
        // Four corners per leaf, the leaves of each texture contiguous.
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
    VkPipeline make_pipeline(VkRenderPass render_pass, Shape shape, bool sunlit, bool double_sided, bool blended,
                             bool mirrored);
    void make_sampler();
    void make_lighting_set();
    void check_instances(std::span<const Instance> instances) const;
    bool culled(const Frustum& frustum, const Instance& instance) const;
    // What follows is for the instances that are drawn, by their indices in `instances`.

    struct InstanceLighting {
        // Of its lighting, or of what lights it besides the sun: `no_lighting` for nothing.
        std::uint32_t index = 0;
        bool by_the_sun = false;
    };
    // Uploads their lighting for the shaders and returns how each is lit.
    std::vector<InstanceLighting> write_lighting(const View& view, std::span<const Instance> instances,
                                                 std::span<const std::uint32_t> drawn);
    // Uploads their poses for the shaders and returns the first skinning matrix index of each.
    std::vector<std::uint32_t> write_skin_matrices(std::span<const Instance> instances,
                                                   std::span<const std::uint32_t> drawn);
    std::unique_ptr<Loaded> make(model::Drawable drawable);
    void release(Loaded& loaded);
    static void set_pose(Loaded& loaded, model::Pose pose);
    Image upload(const model::Texture& texture);
    void destroy();

    const Device& device_;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout lighting_layout_ = VK_NULL_HANDLE;
    VkDescriptorPool lighting_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet lighting_set_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    struct Pipelines {
        VkPipeline single_sided = VK_NULL_HANDLE;
        VkPipeline double_sided = VK_NULL_HANDLE;
        VkPipeline blended = VK_NULL_HANDLE;
        // For instances whose transform mirrors them.
        VkPipeline single_sided_mirrored = VK_NULL_HANDLE;
        VkPipeline blended_mirrored = VK_NULL_HANDLE;
    };
    // For rigid meshes, then for skinned ones: of instances with a lighting, then of those in the sun.
    std::array<std::array<Pipelines, 2>, 2> pipelines_;
    // For leaves, of instances with a lighting and of instances in the sun.
    std::array<VkPipeline, 2> leaf_pipelines_{};
    VkSampler sampler_ = VK_NULL_HANDLE;
    Buffer frame_data_;
    Buffer lightings_;
    Buffer lights_;
    Buffer skin_matrices_;
    Buffer instance_data_;
    Image white_;

    std::vector<std::unique_ptr<Loaded>> loaded_;
    Buffer ordered_indices_;
    std::size_t drawn_ = 0;
};

} // namespace odl::render
