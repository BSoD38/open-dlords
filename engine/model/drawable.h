#pragma once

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
    };

    std::string name;
    Source source = Source::Missing;
    // Those of a plain texture when the picture is missing.
    data::TextureTraits traits;
    formats::Picture picture;

    // The game draws such a texture by an alpha that Granny never writes: the unpacker fills the
    // planes a picture has and hands over a fourth it only made room for.
    bool alpha_is_undefined() const { return source == Source::File && traits.keeps_alpha() && !picture.has_alpha; }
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
};

// Where the meshes of a drawable are at one moment.
struct Posture {
    // For each mesh, what moves a rigid one as a whole; the identity for the others.
    std::vector<Matrix> placements;
    // For each mesh that is not rigid, its vertices where its bones put them; none for the others.
    std::vector<std::vector<Vertex>> deformed;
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
    // The file's first animation, which the game starts on a model it has just made. Nothing when
    // the file has none, or none that Granny plays on the first model.
    std::optional<Animation> animation;

    static Drawable build(const formats::Gr2Scene& scene, const data::TextureRules& rules, const PictureSource& cache);

    // Where the meshes are `seconds` into `playing`, played `rounds` times as `Animation::pose`
    // counts them. The game plays an animation on the first model alone: the bones of the others
    // stay where their own transforms have them, and so do those of the first without an animation.
    Posture posture(const Animation* playing, float seconds, std::uint32_t rounds = 0) const;
    // As the file's own animation starts, which is how the game shows a model it has just made.
    Posture first_posture() const { return posture(animation ? &*animation : nullptr, 0.0F); }

    std::vector<Vertex> posed(const Posture& posture, std::size_t mesh) const;
    // Where the first bone of that name of the first model is in `posture`, in the axes of the
    // file. Nothing when the model has no such bone. The case of the letters counts, as it does to
    // Granny's FindBoneByName.
    std::optional<formats::Vec3> bone_place(const Posture& posture, std::string_view name) const;
};

} // namespace odl::model
