#include "odl/model/drawable.h"

#include "pose.h"

#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <cmath>

namespace odl::model {

using formats::FormatError;
using formats::Gr2Scene;

namespace {

float finite(float value) {
    return std::isfinite(value) ? value : 0.0F;
}

class Textures {
public:
    Textures(const Gr2Scene& scene, const data::TextureRules& rules, const Drawable::PictureSource& cache,
             std::vector<Texture>& textures)
        : scene_(scene), rules_(rules), cache_(cache), textures_(textures) {}

    std::optional<std::size_t> of_material(std::optional<std::size_t> material) {
        const auto named = material ? scene_.diffuse_texture(*material) : std::nullopt;
        if (!named || *named >= scene_.textures.size()) {
            return std::nullopt;
        }
        const auto name = scene_.textures[*named].name();
        const auto known = std::find_if(textures_.begin(), textures_.end(),
                                        [&](const Texture& texture) { return texture.name == name; });
        if (known != textures_.end()) {
            return static_cast<std::size_t>(known - textures_.begin());
        }
        textures_.push_back(load(name));
        return textures_.size() - 1;
    }

private:
    Texture load(std::string_view name) const {
        Texture texture;
        texture.name = name;
        // The game takes the first of the file's textures with the name, and looks no further
        // when that one has no pixels.
        const auto in_file = std::find_if(scene_.textures.begin(), scene_.textures.end(),
                                          [&](const Gr2Scene::Texture& candidate) { return candidate.name() == name; });
        if (in_file != scene_.textures.end() && in_file->has_pixels()) {
            texture.source = Texture::Source::File;
            texture.picture = {in_file->width, in_file->height, in_file->has_alpha(), in_file->rgba()};
        } else if (auto picture = cache_ ? cache_(name) : std::nullopt) {
            texture.source = Texture::Source::Cache;
            texture.picture = std::move(*picture);
        }
        if (texture.source != Texture::Source::Missing) {
            texture.traits = rules_.traits_of(name);
        }
        return texture;
    }

    const Gr2Scene& scene_;
    const data::TextureRules& rules_;
    const Drawable::PictureSource& cache_;
    std::vector<Texture>& textures_;
};

// The bones of a model as it is first shown, by their names.
struct Pose {
    const Gr2Scene::Skeleton* skeleton = nullptr;
    std::vector<Matrix> composites;

    // The identity for a bone the skeleton does not have.
    Matrix of(std::string_view bone) const {
        if (skeleton != nullptr) {
            for (std::size_t i = 0; i < skeleton->bones.size(); ++i) {
                if (skeleton->bones[i].name == bone) {
                    return composites[i];
                }
            }
        }
        return identity;
    }
};

// Puts the vertices where the bones put them: a rigid mesh goes with its first bone as a whole,
// and each vertex of another by the weights of its bones.
void pose(Mesh& mesh, const Gr2Scene::Mesh& source, const Pose& bones) {
    std::vector<Matrix> matrices;
    for (const auto& binding : source.bones) {
        matrices.push_back(bones.of(binding.bone));
    }
    if (std::all_of(matrices.begin(), matrices.end(), [](const Matrix& matrix) { return matrix == identity; })) {
        return;
    }
    if (mesh.rigid) {
        for (auto& vertex : mesh.vertices) {
            vertex.position = moved(matrices.front(), vertex.position);
            vertex.normal = turned(matrices.front(), vertex.normal);
        }
        return;
    }
    const std::size_t per_vertex = source.weights_per_vertex;
    for (std::size_t i = 0; per_vertex != 0 && i < mesh.vertices.size(); ++i) {
        formats::Vec3 position;
        formats::Vec3 normal;
        for (std::size_t k = 0; k < per_vertex; ++k) {
            const float weight = static_cast<float>(source.bone_weights[i * per_vertex + k]) / 255.0F;
            const std::size_t bone = source.bone_indices[i * per_vertex + k];
            if (weight == 0.0F) {
                continue;
            }
            const Matrix& matrix = bone < matrices.size() ? matrices[bone] : identity;
            const auto there = moved(matrix, mesh.vertices[i].position);
            const auto facing = turned(matrix, mesh.vertices[i].normal);
            position = {position.x + there.x * weight, position.y + there.y * weight, position.z + there.z * weight};
            normal = {normal.x + facing.x * weight, normal.y + facing.y * weight, normal.z + facing.z * weight};
        }
        mesh.vertices[i].position = position;
        mesh.vertices[i].normal = normal;
    }
}

Mesh build_mesh(const Gr2Scene::Mesh& source, std::size_t model, const Pose& bones, Textures& textures) {
    const auto count = source.positions.size();
    const bool sound = (source.normals.empty() || source.normals.size() == count) &&
                       (source.texture_coordinates.empty() || source.texture_coordinates.size() == count) &&
                       source.bone_weights.size() == count * source.weights_per_vertex &&
                       source.bone_indices.size() == count * source.weights_per_vertex &&
                       source.indices.size() % 3 == 0 &&
                       std::all_of(source.indices.begin(), source.indices.end(),
                                   [count](std::uint32_t index) { return index < count; });
    if (!sound) {
        throw FormatError("model: a mesh whose vertices and triangles do not fit together");
    }

    Mesh mesh;
    mesh.name = source.name;
    mesh.model = model;
    mesh.rigid = source.bones.size() < 2;
    mesh.indices = source.indices;
    mesh.vertices.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto& vertex = mesh.vertices[i];
        vertex.position = source.positions[i];
        if (!source.normals.empty()) {
            const auto& normal = source.normals[i];
            vertex.normal = {finite(normal.x), finite(normal.y), finite(normal.z)};
        }
        if (!source.texture_coordinates.empty()) {
            const auto& coordinates = source.texture_coordinates[i];
            vertex.texture_coordinates = {finite(coordinates[0]), finite(coordinates[1])};
        }
    }
    pose(mesh, source, bones);

    const std::size_t triangles = source.indices.size() / 3;
    for (const auto& group : source.groups) {
        if (group.first_triangle > triangles || group.triangle_count > triangles - group.first_triangle) {
            throw FormatError("model: a group of triangles that its mesh does not have");
        }
        if (group.triangle_count == 0) {
            continue;
        }
        Batch batch;
        batch.first_index = group.first_triangle * 3;
        batch.index_count = group.triangle_count * 3;
        if (group.material < source.materials.size()) {
            batch.texture = textures.of_material(source.materials[group.material]);
        }
        mesh.batches.push_back(batch);
    }
    return mesh;
}

} // namespace

Drawable Drawable::build(const Gr2Scene& scene, const data::TextureRules& rules, const PictureSource& cache) {
    Drawable drawable;
    Textures textures(scene, rules, cache, drawable.textures);
    for (std::size_t model = 0; model < scene.models.size(); ++model) {
        Pose bones;
        if (const auto skeleton = scene.models[model].skeleton; skeleton && *skeleton < scene.skeletons.size()) {
            bones.skeleton = &scene.skeletons[*skeleton];
            bones.composites = composites(*bones.skeleton, starting_pose(scene, scene.models[model]));
        }
        for (const auto mesh : scene.models[model].meshes) {
            if (mesh >= scene.meshes.size()) {
                throw FormatError("model: a model with a mesh its file does not have");
            }
            drawable.meshes.push_back(build_mesh(scene.meshes[mesh], model, bones, textures));
        }
    }
    return drawable;
}

} // namespace odl::model
