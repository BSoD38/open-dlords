#include "engine/model/drawable.h"

#include "engine/formats/byte_reader.h"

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

Mesh build_mesh(const Gr2Scene::Mesh& source, std::size_t model, const Model& bones, Textures& textures) {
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
    for (const auto& binding : source.bones) {
        const auto bone = std::find_if(bones.bones.begin(), bones.bones.end(),
                                       [&](const Gr2Scene::Bone& candidate) { return candidate.name == binding.bone; });
        mesh.bones.push_back(bone == bones.bones.end() ? std::nullopt
                                                       : std::optional(static_cast<std::size_t>(bone - bones.bones.begin())));
    }
    if (!mesh.rigid) {
        mesh.weights_per_vertex = source.weights_per_vertex;
        mesh.bone_weights = source.bone_weights;
        mesh.bone_indices = source.bone_indices;
    }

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
    for (std::size_t index = 0; index < scene.models.size(); ++index) {
        const auto& source = scene.models[index];
        Model model;
        model.name = source.name;
        if (source.skeleton && *source.skeleton < scene.skeletons.size()) {
            model.bones = scene.skeletons[*source.skeleton].bones;
        }
        for (const auto mesh : source.meshes) {
            if (mesh >= scene.meshes.size()) {
                throw FormatError("model: a model with a mesh its file does not have");
            }
            drawable.meshes.push_back(build_mesh(scene.meshes[mesh], index, model, textures));
        }
        drawable.models.push_back(std::move(model));
    }
    if (!drawable.models.empty()) {
        drawable.animation = Animation::bind(scene, 0, drawable.models.front());
    }
    return drawable;
}

Posture Drawable::posture(const Animation* playing, float seconds, std::uint32_t rounds) const {
    std::vector<std::vector<Matrix>> bones(models.size());
    Posture posture;
    for (std::size_t i = 0; i < models.size(); ++i) {
        std::vector<formats::Gr2Transform> pose;
        if (i == 0 && playing != nullptr) {
            pose = playing->pose(models[i], seconds, rounds);
        }
        bones[i] = composites(models[i].bones, pose);
        if (i == 0) {
            posture.bones = world_pose(models[i].bones, pose);
        }
    }

    posture.placements.assign(meshes.size(), identity);
    posture.deformed.resize(meshes.size());
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        const auto& mesh = meshes[i];
        const auto of = [&](std::size_t place) -> const Matrix& {
            if (place < mesh.bones.size() && mesh.bones[place] && mesh.model < bones.size() &&
                *mesh.bones[place] < bones[mesh.model].size()) {
                return bones[mesh.model][*mesh.bones[place]];
            }
            return identity;
        };
        if (mesh.rigid) {
            posture.placements[i] = of(0);
            continue;
        }
        auto& deformed = posture.deformed[i];
        deformed = mesh.vertices;
        const std::size_t per_vertex = mesh.weights_per_vertex;
        if (per_vertex == 0 || mesh.bone_weights.size() < deformed.size() * per_vertex ||
            mesh.bone_indices.size() < deformed.size() * per_vertex) {
            continue;
        }
        for (std::size_t v = 0; v < deformed.size(); ++v) {
            formats::Vec3 position;
            formats::Vec3 normal;
            for (std::size_t k = 0; k < per_vertex; ++k) {
                const float weight = static_cast<float>(mesh.bone_weights[v * per_vertex + k]) / 255.0F;
                if (weight == 0.0F) {
                    continue;
                }
                const Matrix& matrix = of(mesh.bone_indices[v * per_vertex + k]);
                const auto there = moved(matrix, mesh.vertices[v].position);
                const auto facing = turned(matrix, mesh.vertices[v].normal);
                position = {position.x + there.x * weight, position.y + there.y * weight, position.z + there.z * weight};
                normal = {normal.x + facing.x * weight, normal.y + facing.y * weight, normal.z + facing.z * weight};
            }
            deformed[v].position = position;
            deformed[v].normal = normal;
        }
    }
    return posture;
}

std::optional<formats::Vec3> Drawable::bone_place(const Posture& posture, std::string_view name) const {
    if (models.empty()) {
        return std::nullopt;
    }
    const auto& bones = models.front().bones;
    for (std::size_t i = 0; i < bones.size() && i < posture.bones.size(); ++i) {
        if (bones[i].name == name) {
            const auto& matrix = posture.bones[i];
            return formats::Vec3{matrix[12], matrix[13], matrix[14]};
        }
    }
    return std::nullopt;
}

std::vector<Vertex> Drawable::posed(const Posture& posture, std::size_t mesh) const {
    if (mesh >= meshes.size()) {
        return {};
    }
    if (!meshes[mesh].rigid) {
        return mesh < posture.deformed.size() ? posture.deformed[mesh] : meshes[mesh].vertices;
    }
    auto vertices = meshes[mesh].vertices;
    if (mesh < posture.placements.size() && posture.placements[mesh] != identity) {
        for (auto& vertex : vertices) {
            vertex.position = moved(posture.placements[mesh], vertex.position);
            vertex.normal = turned(posture.placements[mesh], vertex.normal);
        }
    }
    return vertices;
}

} // namespace odl::model
