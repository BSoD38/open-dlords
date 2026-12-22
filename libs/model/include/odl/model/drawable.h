#pragma once

#include "odl/data/texture_rules.h"
#include "odl/formats/gr2_scene.h"
#include "odl/formats/picture.h"
#include "odl/formats/vec3.h"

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
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Batch> batches;
    // Follows one bone as a whole. Only such a mesh moves its textures.
    bool rigid = true;
};

// What the game draws of a Granny file as the file's first animation starts, which is how it
// shows a model it has just made.
struct Drawable {
    // Gives the loose picture of a name, as the game has it in its CacheTex folder.
    using PictureSource = std::function<std::optional<formats::Picture>(std::string_view name)>;

    std::vector<Texture> textures;
    std::vector<Mesh> meshes;

    static Drawable build(const formats::Gr2Scene& scene, const data::TextureRules& rules, const PictureSource& cache);
};

} // namespace odl::model
