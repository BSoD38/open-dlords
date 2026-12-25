#pragma once

#include "engine/data/model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/picture.h"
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
        Cache,   // a loose picture of that name
        Missing, // neither: the game draws without a texture
        Sprite,  // one of the game's sprites, for leaves
    };

    std::string name;
    Source source = Source::Missing;
    // Those of a plain texture when the picture is missing.
    data::TextureTraits traits;
    formats::Picture picture;

    // The game draws such a texture by an alpha that Granny never writes: the unpacker fills the
    // planes a picture has and hands over a fourth it only made room for.
    bool alpha_is_undefined() const { return source == Source::File && traits.keeps_alpha() && !picture.has_alpha; }
    bool operator==(const Texture&) const = default;
};

// A run of a mesh's triangles that are drawn with one texture.
struct Batch {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    std::optional<std::size_t> texture;

    bool operator==(const Batch&) const = default;
};

struct Mesh {
    std::string name;
    // Which of the file's models it belongs to.
    std::size_t model = 0;
    // Where the file stores them, before any bone moves them.
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches;
    // Follows one bone as a whole. Only such a mesh moves its textures.
    bool rigid = true;
    // The bones of its model that it follows, the first alone when it is rigid. Nothing stands
    // for a bone the model does not have, which holds the mesh where it is stored.
    std::vector<std::optional<std::size_t>> bones;
    // For each vertex of a mesh that is not rigid: this many weights of 255, and for each of
    // them the place in `bones` of the bone it is the weight of.
    std::size_t weights_per_vertex = 0;
    std::vector<std::uint8_t> bone_weights;
    std::vector<std::uint8_t> bone_indices;

    // Whether every vertex has its weights. A mesh that is not rigid and lacks them stays where
    // it is stored.
    bool has_weights() const;
};

// The picture a model has as its leaves: one of the game's sprites.
struct Foliage {
    std::string name;
    formats::Picture picture;
    // The side of a leaf's square, in the units of the model's file.
    float side = 0;
};

// A square with a picture on it that faces the eye where a bone is: a leaf of a tree.
struct Leaf {
    // A leaf rolls about its middle and slides a little along its sides, so it stays within this
    // many of its sides from where its bone is.
    static constexpr float reach = 0.77F;

    std::size_t model = 0;
    // Of that model.
    std::size_t bone = 0;
    std::size_t texture = 0;
    float side = 0;
    // How far through the wind's sway it is ahead of the wind, in 1/1024 of a turn.
    float lead = 0;

    bool operator==(const Leaf&) const = default;
};

// Where the bones of a drawable are at one moment.
struct Posture {
    // What takes a vertex from where its file stores it to where a bone has it: Granny's composite
    // matrices. The first leaves a vertex where it is stored; after it come those of the bones of
    // each model in turn. `Drawable::skin_matrix_of` gives the place of a mesh's. A posture without them
    // leaves every vertex where it is stored.
    std::vector<Matrix> skin_matrices;
    // Where each bone of the first model is: Granny's world pose.
    std::vector<Matrix> bones;
};

// What the game draws of a Granny file.
struct Drawable {
    // Gives the loose picture of a name, as the game has it in its CacheTex folder.
    using PictureSource = std::function<std::optional<formats::Picture>(std::string_view name)>;

    std::vector<Texture> textures;
    std::vector<Mesh> meshes;
    std::vector<Model> models;
    // In the order of their models and of the bones in them.
    std::vector<Leaf> leaves;
    // The file's first animation, which the game starts on a model it has just made. Nothing when
    // the file has none, or none that Granny plays on the first model.
    std::optional<Animation> animation;

    static Drawable build(const formats::Gr2Scene& scene, const data::TextureRules& rules, const PictureSource& cache);

    // Gives the picture of a swap, as the game reads it from its folder. Nothing when the game
    // has none.
    using SwapSource = std::function<std::optional<formats::Picture>(const data::TextureSwap& swap)>;
    // Shows on each texture the picture of the first of `swaps` that names it (1.5C `00472900`).
    // The texture keeps its traits, and one that is masked leaves out the picture's black pixels
    // (1.5C `00472990`). It stays as it is when the picture is missing or not of its size. Gives
    // how many textures show another picture.
    std::size_t swap_textures(std::span<const data::TextureSwap> swaps, const SwapSource& pictures);

    // Gives every model its leaves as the game draws them: one of `first` at each bone whose name
    // starts with LeafBase and, where there is a `second`, one of it at each whose name starts with
    // BLeafBase. The case of the letters counts.
    void add_leaves(Foliage first, std::optional<Foliage> second = std::nullopt);
    // The leaves that the game's table gives a model of `entry`: of its sprite kinds, each as
    // large as the kind is for a model of the table's size. `sprites` gives the picture of a file
    // of the game's sprites. A second kind without a picture is left out, and without the first
    // there are no leaves.
    void add_leaves_of(const data::Model& entry, const data::SpriteKindTable& kinds, const PictureSource& sprites);
    // Where the middle of each leaf is in `posture`, in the axes of the file.
    std::vector<formats::Vec3> leaf_places(const Posture& posture) const;
    // Where the bone of a leaf is as the file stores the model: what a posture's skin matrix of
    // the bone moves to where the bone is.
    formats::Vec3 rest_place(const Leaf& leaf) const;
    // The place in `Posture::skin_matrices` of the matrix of a leaf's bone.
    std::size_t skin_matrix_of(const Leaf& leaf) const;

    // Where the meshes are `seconds` into `playing`, played `rounds` times as `Animation::pose`
    // counts them. The game plays an animation on the first model alone: the bones of the others
    // stay where their own transforms have them, and so do those of the first without an animation.
    Posture posture(const Animation* playing, float seconds, std::uint32_t rounds = 0) const;
    // As the file's own animation starts, which is how the game shows a model it has just made.
    Posture first_posture() const { return posture(animation ? &*animation : nullptr, 0.0F); }

    // How many skin matrices a posture of this drawable has.
    std::size_t skin_matrix_count() const;
    // The place in `Posture::skin_matrices` of the matrix for the vertices of `mesh` that follow
    // the bone at `place` of its `bones`: a rigid mesh as a whole follows that of place 0. It is
    // 0, the matrix that moves nothing, for a bone that the mesh or its model does not have.
    std::size_t skin_matrix_of(const Mesh& mesh, std::size_t place) const;

    // The vertices of a mesh where the posture has them, each skinned by the weights of its bones.
    std::vector<Vertex> posed(const Posture& posture, std::size_t mesh) const;
    // Their positions alone.
    std::vector<formats::Vec3> posed_positions(const Posture& posture, std::size_t mesh) const;
    // The positions of the vertices of those numbers, in the order given. Throws std::out_of_range
    // for a mesh or a vertex that is not there.
    std::vector<formats::Vec3> posed_positions(const Posture& posture, std::size_t mesh,
                                               std::span<const std::uint32_t> vertices) const;
    // The number of the first bone of that name in the first model. Nothing when the model has no
    // such bone. The case of the letters counts, as it does to Granny's FindBoneByName.
    std::optional<std::size_t> bone_of(std::string_view name) const;
    // Where that bone is in `posture`, in the axes of the file.
    std::optional<formats::Vec3> bone_place(const Posture& posture, std::string_view name) const;
};

} // namespace odl::model
