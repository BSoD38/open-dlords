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

// Linear distance fog: a model has its full own colour up to distance `start` from the camera and
// only the fog colour from `end` on, in world units.
struct Fog {
    glm::vec3 colour{0.0F};
    float start = 0;
    float end = 0;
};

// The parts of the outdoor sunlight that are the same for every model. Each sunlit instance gets
// its own light, derived from these, its bounding sphere and its shade:
// docs/systems/model-drawing.md#the-sun.
struct Sun {
    // The position of an instance's light relative to the centre of its bounding sphere, in world
    // units: `offset_per_radius` for each unit of the sphere's radius, plus `offset`.
    glm::vec3 offset_per_radius{0.0F};
    glm::vec3 offset{0.0F};
    // The light's range for each unit of the sphere's radius. The range is at least one unit.
    float range_per_radius = 0;
    // The light's colour and the ambient light for an unshaded instance. Shade scales both down
    // equally.
    glm::vec3 colour{0.0F};
    glm::vec3 ambient{0.0F};
    // A boost added to each channel of the ambient light: `ambient_boost_in_shade` in full shade,
    // plus `ambient_boost_by_light` when unshaded. The boost is clamped to 1.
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

// A light on a model, in the same world space as `View::camera_position`.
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
    // Any number of lights, the main light first. They are read when the instance is drawn.
    std::span<const Light> lights;
    glm::vec3 ambient{0.0F};
    // The colour of the main light's specular highlight.
    glm::vec3 specular{0.0F};
};

// Draws models the way the game does: first the batches that are not alpha-blended, then the
// alpha-blended batches of all instances without depth writes. Each texture is drawn according to
// its traits. An instance in its model's pose is culled when the model's bounding sphere is outside
// the view frustum. The first pass is sorted front to back. It instances the rigid meshes where
// instances of one model, lit by the view's light or by the sun, are at about the same depth. The
// leaves of a model are camera-facing quads, drawn in the first pass: model_leaf.vert.
class ModelRenderer {
public:
    struct BoundingSphere {
        glm::vec3 centre{0.0F};
        float radius = 0;
    };

    // For a sunlit instance: its bounding sphere, in the same world space as `View::camera_position`, and
    // the fraction of the sunlight that reaches it there, from 0 to 1.
    struct Sunlit {
        glm::vec3 centre{0.0F};
        float radius = 0;
        float shade = 1;
        // The lighting other than the sun, read when the instance is drawn: its ambient light is
        // added to the sun's, and its lights are summed with it. Null if there is none.
        const Lighting* beside = nullptr;
        // If true, the first light of `beside` is the instance's main light, with its specular
        // highlight, and the sun is summed with the other lights.
        bool beside_is_main = false;
    };

    // An instance of a loaded model: `transform` is its model-to-world matrix, applied before
    // `View::world`. A transform that mirrors the model flips the front-face winding, as the game
    // does when it culls an object that it draws mirrored.
    struct Instance {
        std::size_t model = 0;
        glm::mat4 transform{1.0F};
        // If empty, the instance is lit by the sun or by the view's light.
        std::optional<Lighting> lighting = std::nullopt;
        // The instance's own pose, read when it is drawn. If null, the instance is in the pose that
        // `set_pose` gave its model. An instance with a pose of its own is never culled.
        const model::Pose* pose = nullptr;
        // Used only if the view has a sun and `lighting` is empty.
        std::optional<Sunlit> sunlit = std::nullopt;
        // shortcut: applies only to alpha-blended batches, the only kind that effect models have;
        // blend the other batches too once a model that has them fades.
        float opacity = 1.0F;
    };

    ModelRenderer(const Device& device, VkRenderPass render_pass);
    ~ModelRenderer();
    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    // Replaces all loaded models with this one, in the pose that the game gives a newly created
    // model. Throws a RenderError, and keeps the previous models, if an index in the new one is out
    // of range.
    void load(model::Drawable drawable);
    // Loads one more model and returns its index. Throws as `load` does.
    std::size_t add(model::Drawable drawable);
    void clear();
    std::size_t count() const { return loaded_.size(); }
    // An empty drawable when there is no model at that index.
    const model::Drawable& drawable(std::size_t model = 0) const;
    // The model-space bounding sphere, leaves included, of a loaded model in the pose `set_pose` gave it.
    BoundingSphere bounding_sphere(std::size_t model = 0) const;
    // Sets the pose of a loaded model, for every instance of it without a pose of its own, and
    // computes its bounds in that pose, as the game does for a placed object. The blended pass
    // sorts the model by the bounding sphere of its vertices in this pose. Throws a RenderError if
    // the pose belongs to another model.
    void set_pose(model::Pose pose, std::size_t model = 0);
    // The pose of a loaded model. Throws a RenderError when there is no such model.
    const model::Pose& pose(std::size_t model = 0) const;
    // An instance of `model` attached to bone `bone` of the first model in the `body` instance. It
    // uses the bone's transform in the body's pose and the body's lighting. Its scale is
    // `scale_relative_to_body` times what the body's transform would give it
    // (`model::size_against_body`). Throws a RenderError if the body's model is not loaded or has
    // no such bone.
    Instance attached(const Instance& body, std::size_t model, std::size_t bone, float scale_relative_to_body) const;
    // Advances the UV scrolling by one frame.
    void advance(float seconds);
    // To be called inside the render pass, once per frame. Draws either the first model with an
    // identity transform, or `instances`. Throws a RenderError, before anything is drawn, if an
    // instance's model is not loaded or its pose belongs to another model.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view);
    void draw(VkCommandBuffer commands, VkExtent2D extent, const View& view, std::span<const Instance> instances);
    // For each of `instances`, whether a draw with `view` would not cull it. Throws as `draw` does.
    std::vector<bool> visible(const View& view, std::span<const Instance> instances) const;
    // The number of instances that the last draw did not cull.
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
        Clear,  // transparent: what the game gets from freshly allocated memory
    };
    UndefinedAlpha undefined_alpha = UndefinedAlpha::Opaque;

private:
    struct LoadedTexture {
        Image image;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };
    struct LoadedMesh {
        // Index into the rigid or into the skinned vertices, whichever the mesh is.
        std::uint32_t first_vertex = 0;
        std::uint32_t first_index = 0;
        model::Scroll scroll;
        // For a rigid mesh, the index of its skinning matrix in a pose.
        std::size_t skin_matrix = 0;
        // The vertices of its alpha-blended batches, whose triangles are sorted by depth.
        std::vector<std::uint32_t> blended_vertices;
    };
    struct Loaded {
        model::Drawable drawable;
        model::Pose pose;
        // The skinned vertex positions in `pose`, for each skinned mesh with alpha-blended batches.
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
    // The declarations below refer to the drawn instances by their indices in `instances`.

    struct InstanceLighting {
        // Index of the instance's lighting or, for a sunlit instance, of its `Sunlit::beside`.
        // `no_lighting` if it has neither.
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
    // Indexed by rigid (0) or skinned (1) mesh, then by lit by a lighting (0) or by the sun (1).
    std::array<std::array<Pipelines, 2>, 2> pipelines_;
    // For leaves, indexed by lit by a lighting (0) or by the sun (1).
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
