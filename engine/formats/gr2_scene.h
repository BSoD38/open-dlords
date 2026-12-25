#pragma once

#include "engine/formats/gr2.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::formats {

// What a Granny file holds, taken out of its structures by their names. Where one object refers to
// another, it does so by the other's index in the scene's list.
struct Gr2Scene {
    struct ArtTool {
        std::string name;
        float units_per_meter = 1;
        Vec3 origin;
        Vec3 right;
        Vec3 up;
        Vec3 back;
    };

    struct Texture {
        static constexpr std::int32_t raw_encoding = 1;
        static constexpr std::int32_t bink_encoding = 3;

        struct MipLevel {
            std::uint32_t stride = 0; // bytes from one row to the next; 0 in a compressed level
            std::vector<std::byte> pixels;
        };

        std::string file; // as the art tool knew it
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::int32_t encoding = 0;
        std::int32_t sub_format = 0;
        // The pixel format of an uncompressed level: where red, green, blue and alpha lie in a pixel.
        std::uint32_t bytes_per_pixel = 0;
        std::array<std::int32_t, 4> component_shifts{};
        std::array<std::int32_t, 4> component_bits{};
        std::vector<MipLevel> mip_levels; // of the first image, as the file holds them, largest first

        // The base name of `file`, which is what the game knows a texture by.
        std::string_view name() const;
        // False for a record that only names a file.
        bool has_pixels() const { return !mip_levels.empty() && !mip_levels.front().pixels.empty(); }
        bool has_alpha() const;
        // The base mip level: rows top to bottom, four bytes for each pixel, red, green, blue and alpha.
        std::vector<std::byte> rgba() const;
    };

    struct Material {
        struct Map {
            std::string usage;
            std::optional<std::size_t> material;
        };

        std::string name;
        std::vector<Map> maps;
        std::optional<std::size_t> texture;
    };

    struct Bone {
        std::string name;
        std::optional<std::size_t> parent; // always an earlier bone
        Gr2Transform transform;            // local (bone-to-parent)
        std::array<float, 16> inverse_world{};
    };

    struct Skeleton {
        std::string name;
        std::vector<Bone> bones;
    };

    struct Mesh {
        struct Group {
            std::uint32_t material = 0; // an index into the mesh's `materials`, which can be too short for it
            std::uint32_t first_triangle = 0;
            std::uint32_t triangle_count = 0;
        };

        struct BoneBinding {
            std::string bone;
            Vec3 box_min;
            Vec3 box_max;
        };

        std::string name;
        std::vector<Vec3> positions;
        std::vector<Vec3> normals;                             // none, or one for each position
        // None, or one for each position. A few of the game's meshes have NaNs among them.
        std::vector<std::array<float, 2>> texture_coordinates;
        // A mesh without weights is rigidly bound to one bone.
        std::uint32_t weights_per_vertex = 0;
        std::vector<std::uint8_t> bone_weights; // weights_per_vertex for each position, out of 255
        std::vector<std::uint8_t> bone_indices; // into `bones`
        std::vector<std::uint32_t> indices;     // three for each triangle
        std::vector<Group> groups;
        std::vector<std::optional<std::size_t>> materials;
        std::vector<BoneBinding> bones;
    };

    struct Model {
        std::string name;
        std::optional<std::size_t> skeleton;
        Gr2Transform initial_placement;
        std::vector<std::size_t> meshes;
    };

    // A B-spline: `control_points` holds one control point for each knot, of the curve's dimension.
    struct Curve {
        std::int32_t degree = 0;
        std::vector<float> knots;
        std::vector<float> control_points;

        bool operator==(const Curve&) const = default;
    };

    // A curve the file holds in a format the reader does not decode is left out.
    struct TransformTrack {
        std::string name;
        std::optional<Curve> position;    // 3 dimensions
        std::optional<Curve> orientation; // 4: a quaternion, x y z w
        std::optional<Curve> scale_shear; // 9
    };

    struct TrackGroup {
        std::string name;
        std::vector<TransformTrack> transform_tracks;
        Gr2Transform initial_placement;
        std::int32_t accumulation_flags = 0;
        Vec3 loop_translation;
    };

    struct Animation {
        std::string name;
        float duration = 0;
        float time_step = 0;
        std::vector<std::size_t> track_groups;
    };

    ArtTool art_tool;
    std::vector<Texture> textures;
    std::vector<Material> materials;
    std::vector<Skeleton> skeletons;
    std::vector<Mesh> meshes;
    std::vector<Model> models;
    std::vector<TrackGroup> track_groups;
    std::vector<Animation> animations;

    // The diffuse texture Granny gives for a material: that of the first of its maps with a diffuse
    // usage whose material, or one below it, has a texture.
    std::optional<std::size_t> diffuse_texture(std::size_t material) const;

    static Gr2Scene read(const Gr2File& file);
    static Gr2Scene parse(std::span<const std::byte> file) { return read(Gr2File::parse(file)); }
};

} // namespace odl::formats
