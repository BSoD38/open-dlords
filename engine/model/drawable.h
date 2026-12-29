#pragma once

#include "engine/data/model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/image.h"
#include "engine/formats/vec3.h"
#include "engine/model/animation.h"
#include "engine/model/pose.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::model {

struct Vertex {
    formats::Vec3 position;
    formats::Vec3 normal;
    std::array<float, 2> texture_coordinates{};

    bool operator==(const Vertex&) const = default;
};

struct Texture {
    enum class Source {
        File,    // the model's own file holds the pixels
        Cache,   // an image file of that name in the game's cache folder
        Missing, // neither: the game draws without a texture
        Sprite,  // one of the game's sprites, for leaves
    };

    std::string name;
    Source source = Source::Missing;
    // The traits of a plain texture when the image is missing.
    data::TextureTraits traits;
    formats::Image image;

    // Whether the game reads an alpha channel that Granny never writes: Granny's unpacker fills only
    // the channels that the image has, and leaves the fourth allocated but uninitialised.
    bool alpha_is_undefined() const { return source == Source::File && traits.keeps_alpha() && !image.has_alpha; }
    bool operator==(const Texture&) const = default;
};

// A range of a mesh's indices drawn with one texture.
struct Batch {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    std::optional<std::size_t> texture;

    bool operator==(const Batch&) const = default;
};

struct Mesh {
    std::string name;
    // The index of the file's model it belongs to.
    std::size_t model = 0;
    // In bind pose, before skinning.
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches;
    // Rigidly bound to one bone. Only such a mesh scrolls its texture coordinates.
    bool rigid = true;
    // Indices of the model's bones that the mesh is bound to. A rigid mesh is bound to the first
    // alone. Nullopt for a bone that the model does not have, which leaves the mesh in bind pose.
    std::vector<std::optional<std::size_t>> bones;
    // For each vertex of a skinned mesh: this many weights out of 255, and for each of them the
    // index in `bones` of its bone.
    std::size_t weights_per_vertex = 0;
    std::vector<std::uint8_t> bone_weights;
    std::vector<std::uint8_t> bone_indices;

    // Whether every vertex has its weights. A skinned mesh that lacks them stays in bind pose.
    bool has_weights() const;
};

// The texture of a model's leaves: one of the game's sprites.
struct Foliage {
    std::string name;
    formats::Image image;
    // The size of a leaf's quad, in model-space units.
    float size = 0;
};

// A camera-facing textured quad (billboard) at a bone: a leaf of a tree.
struct Leaf {
    // A leaf rolls about its centre and slides a little along its edges, so it stays within this
    // many times its size of its bone's position.
    static constexpr float extent = 0.77F;

    std::size_t model = 0;
    // An index into that model's bones.
    std::size_t bone = 0;
    std::size_t texture = 0;
    float size = 0;
    // Its phase lead over the wind's sway, in 1/1024 of a turn.
    float phase_lead = 0;

    bool operator==(const Leaf&) const = default;
};

// The pose of a drawable's skeletons at one moment.
struct Pose {
    // Skinning matrices (bind space to posed model space): Granny's composite matrices. The first
    // is the identity; after it come those of the bones of each model in turn.
    // `Drawable::skin_matrix_of` gives the index of a mesh's. A pose without them leaves every
    // vertex in bind pose.
    std::vector<Matrix> skin_matrices;
    // The model-space transform of each bone of the first model: Granny's world pose.
    std::vector<Matrix> bones;
};

// The parts of a Granny file that the game draws.
struct Drawable {
    // Returns the image file of a name from the game's CacheTex folder.
    using ImageSource = std::function<std::optional<formats::Image>(std::string_view name)>;

    std::vector<Texture> textures;
    std::vector<Mesh> meshes;
    std::vector<Model> models;
    // Ordered by model, then by bone.
    std::vector<Leaf> leaves;
    // The file's first animation, which the game starts on a newly created model. Empty when the file
    // has none, or Granny does not play it on the first model.
    std::optional<Animation> animation;

    static Drawable build(const formats::Gr2Scene& scene, const data::TextureRules& rules, const ImageSource& cache);

    // Returns the substitute image of a swap, read from the swap's folder. Empty when the game has
    // none.
    using SwapSource = std::function<std::optional<formats::Image>(const data::TextureSwap& swap)>;
    // Replaces each texture with the substitute of the first of `swaps` that names it (1.5C
    // `00472900`). The texture keeps its traits. In the substitute of an alpha-tested texture, black
    // is the colour key (1.5C `00472990`). A texture is left unchanged when the substitute is missing
    // or has other dimensions. Returns the number of textures replaced.
    std::size_t swap_textures(std::span<const data::TextureSwap> swaps, const SwapSource& substitutes) {
        return swap_textures(swaps, substitutes, SubstituteGives::All);
    }
    // Which parts of a substitute are used: all of it, or, for a party member, only its colours, so
    // that the texture keeps its own alpha (1.5C `00472ae0`, Steam `004866f0`).
    enum class SubstituteGives { All, Colours };
    std::size_t swap_textures(std::span<const data::TextureSwap> swaps, const SwapSource& substitutes,
                              SubstituteGives gives);

    // Adds leaves to every model, as the game draws them: one of `first` at each bone whose name
    // starts with LeafBase and, if there is a `second`, one of it at each bone whose name starts with
    // BLeafBase. The match is case-sensitive.
    void add_leaves(Foliage first, std::optional<Foliage> second = std::nullopt);
    // Adds the leaves that the model table entry `entry` specifies. Their sprite kinds come from
    // `kinds`, and each leaf has the size that its kind has for a model at the table's scale.
    // `sprites` returns the image of a file of the game's sprites. A second kind without an image is
    // skipped, and without the first there are no leaves.
    void add_leaves_of(const data::Model& entry, const data::SpriteKindTable& kinds, const ImageSource& sprites);
    // The centre of each leaf in `pose`, in model space.
    std::vector<formats::Vec3> leaf_positions(const Pose& pose) const;
    // The bind-pose position of a leaf's bone: a pose's skinning matrix of the bone takes it to
    // the bone's posed position.
    formats::Vec3 bind_position(const Leaf& leaf) const;
    // The index in `Pose::skin_matrices` of the matrix of a leaf's bone.
    std::size_t skin_matrix_of(const Leaf& leaf) const;

    // The pose `seconds` into `playing`, played `loops` times as `Animation::local_pose` counts them.
    // The game plays an animation on the first model only: the bones of the other models keep their
    // own local transforms, as do those of the first model when there is no animation.
    Pose pose(const Animation* playing, float seconds, std::uint32_t loops = 0) const;
    // The pose with the bones of the first model at these local transforms.
    Pose pose(std::span<const formats::Gr2Transform> local_pose) const;
    // The pose at the start of the file's own animation: how the game shows a model it has just made.
    Pose initial_pose() const { return pose(animation ? &*animation : nullptr, 0.0F); }

    // How many skinning matrices a pose of this drawable has.
    std::size_t skin_matrix_count() const;
    // The index in `Pose::skin_matrices` of the matrix for the vertices of `mesh` that are bound to
    // the bone at index `bone_index` of its `bones`. A rigid mesh is bound as a whole to index 0.
    // Returns 0, the identity, for a bone that the mesh or its model does not have.
    std::size_t skin_matrix_of(const Mesh& mesh, std::size_t bone_index) const;

    // The vertices of a mesh skinned to the pose, each by the weights of its bones.
    std::vector<Vertex> skinned_vertices(const Pose& pose, std::size_t mesh) const;
    // The same, positions only.
    std::vector<formats::Vec3> skinned_positions(const Pose& pose, std::size_t mesh) const;
    // The positions of the vertices at those indices, in the order given. Throws std::out_of_range
    // for a mesh or a vertex that is not there.
    std::vector<formats::Vec3> skinned_positions(const Pose& pose, std::size_t mesh,
                                                 std::span<const std::uint32_t> vertices) const;
    // The index of the first bone of that name in the first model. Empty when the model has no such
    // bone. The match is case-sensitive, as in Granny's FindBoneByName.
    std::optional<std::size_t> bone_of(std::string_view name) const;
    // The position of that bone in `pose`, in model space.
    std::optional<formats::Vec3> bone_position(const Pose& pose, std::string_view name) const;
};

} // namespace odl::model
