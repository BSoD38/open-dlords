#include "engine/model/drawable.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <array>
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
    Textures(const Gr2Scene& scene, const data::TextureRules& rules, const Drawable::ImageSource& cache,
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
            texture.image = {in_file->width, in_file->height, in_file->has_alpha(), in_file->rgba()};
        } else if (auto image = cache_ ? cache_(name) : std::nullopt) {
            texture.source = Texture::Source::Cache;
            texture.image = std::move(*image);
        }
        if (texture.source != Texture::Source::Missing) {
            texture.traits = rules_.traits_of(name);
        }
        return texture;
    }

    const Gr2Scene& scene_;
    const data::TextureRules& rules_;
    const Drawable::ImageSource& cache_;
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

// The index in `Pose::skin_matrices` of the first bone of a model.
std::size_t first_skin_matrix_of(const Drawable& drawable, std::size_t model) {
    std::size_t first = 1;
    for (std::size_t i = 0; i < model && i < drawable.models.size(); ++i) {
        first += drawable.models[i].bones.size();
    }
    return first;
}

// The skinning matrix of a pose for each bone index that a vertex of the mesh can hold.
std::array<const Matrix*, 256> skin_matrices_of(const Drawable& drawable, const Pose& pose, const Mesh& mesh) {
    std::array<const Matrix*, 256> matrices;
    matrices.fill(&identity);
    if (mesh.model >= drawable.models.size()) {
        return matrices;
    }
    const std::size_t first = first_skin_matrix_of(drawable, mesh.model);
    const std::size_t bone_count = drawable.models[mesh.model].bones.size();
    for (std::size_t bone_index = 0; bone_index < matrices.size() && bone_index < mesh.bones.size(); ++bone_index) {
        const auto& bone = mesh.bones[bone_index];
        if (bone && *bone < bone_count && first + *bone < pose.skin_matrices.size()) {
            matrices[bone_index] = &pose.skin_matrices[first + *bone];
        }
    }
    return matrices;
}

formats::Vec3 with_weighted(const formats::Vec3& sum, const formats::Vec3& part, float weight) {
    return {sum.x + part.x * weight, sum.y + part.y * weight, sum.z + part.z * weight};
}

// The vertices of a mesh skinned to a pose.
class Skin {
public:
    Skin(const Drawable& drawable, const Pose& pose, const Mesh& mesh)
        : mesh_(mesh), matrices_(skin_matrices_of(drawable, pose, mesh)),
          stored_(mesh.rigid ? *matrices_.front() == identity : !mesh.has_weights()) {}

    formats::Vec3 position(std::size_t number) const {
        const auto& stored = mesh_.vertices.at(number).position;
        if (stored_) {
            return stored;
        }
        if (mesh_.rigid) {
            return transform_point(*matrices_.front(), stored);
        }
        formats::Vec3 position;
        for_each_weight(number, [&](const Matrix& matrix, float weight) {
            position = with_weighted(position, transform_point(matrix, stored), weight);
        });
        return position;
    }

    Vertex vertex(std::size_t number) const {
        const Vertex& stored = mesh_.vertices.at(number);
        if (stored_) {
            return stored;
        }
        if (mesh_.rigid) {
            const Matrix& matrix = *matrices_.front();
            return {transform_point(matrix, stored.position), transform_direction(matrix, stored.normal),
                    stored.texture_coordinates};
        }
        Vertex vertex{{}, {}, stored.texture_coordinates};
        for_each_weight(number, [&](const Matrix& matrix, float weight) {
            vertex.position = with_weighted(vertex.position, transform_point(matrix, stored.position), weight);
            vertex.normal = with_weighted(vertex.normal, transform_direction(matrix, stored.normal), weight);
        });
        return vertex;
    }

private:
    template <typename Add>
    void for_each_weight(std::size_t number, Add add) const {
        const std::size_t first = number * mesh_.weights_per_vertex;
        for (std::size_t k = first; k < first + mesh_.weights_per_vertex; ++k) {
            if (const auto weight = mesh_.bone_weights[k]; weight != 0) {
                add(*matrices_[mesh_.bone_indices[k]], static_cast<float>(weight) / 255.0F);
            }
        }
    }

    const Mesh& mesh_;
    std::array<const Matrix*, 256> matrices_;
    // Whether the pose leaves the vertices in bind pose.
    bool stored_;
};

// Black is the colour key of the substitute of an alpha-tested texture.
bool is_colour_key(const std::byte* pixel) {
    return pixel[0] == std::byte{0} && pixel[1] == std::byte{0} && pixel[2] == std::byte{0};
}

} // namespace

std::size_t Drawable::swap_textures(std::span<const data::TextureSwap> swaps, const SwapSource& substitutes,
                                    SubstituteGives gives) {
    std::size_t swapped = 0;
    for (auto& texture : textures) {
        const auto swap = std::find_if(swaps.begin(), swaps.end(), [&](const data::TextureSwap& candidate) {
            return !candidate.original.empty() && formats::starts_with_ignoring_case(texture.name, candidate.original);
        });
        if (swap == swaps.end() || texture.source == Texture::Source::Missing) {
            continue;
        }
        auto substitute = substitutes(*swap);
        if (!substitute || substitute->width != texture.image.width ||
            substitute->height != texture.image.height) {
            continue;
        }
        const bool keeps_alpha =
            gives == SubstituteGives::Colours && substitute->rgba.size() == texture.image.rgba.size();
        substitute->has_alpha =
            keeps_alpha ? texture.image.has_alpha : texture.traits.has(data::TextureTraits::AlphaTested);
        for (std::size_t at = 0; at + 3 < substitute->rgba.size(); at += 4) {
            const bool transparent = substitute->has_alpha && is_colour_key(&substitute->rgba[at]);
            substitute->rgba[at + 3] =
                keeps_alpha ? texture.image.rgba[at + 3] : std::byte{transparent ? std::uint8_t{0} : std::uint8_t{255}};
        }
        texture.image = std::move(*substitute);
        ++swapped;
    }
    return swapped;
}

Drawable Drawable::build(const Gr2Scene& scene, const data::TextureRules& rules, const ImageSource& cache) {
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

void Drawable::add_leaves(Foliage first, std::optional<Foliage> second) {
    // The phase lead of the leaves increases from bone to bone of a model, plus another half turn
    // spread over all the bones.
    constexpr float lead_of_a_bone = 96.0F;
    constexpr float lead_over_a_model = 512.0F;
    constexpr std::string_view of_the_first = "LeafBase";
    constexpr std::string_view of_the_second = "BLeafBase";
    const auto texture_of = [this](Foliage& foliage) {
        Texture texture;
        texture.name = std::move(foliage.name);
        texture.source = Texture::Source::Sprite;
        texture.traits.flags = data::TextureTraits::AlphaTested;
        texture.image = std::move(foliage.image);
        textures.push_back(std::move(texture));
        return textures.size() - 1;
    };
    const float first_size = first.size;
    const std::size_t first_texture = texture_of(first);
    const float second_size = second ? second->size : 0.0F;
    const std::optional<std::size_t> second_texture = second ? std::optional(texture_of(*second)) : std::nullopt;
    for (std::size_t model = 0; model < models.size(); ++model) {
        const auto& bones = models[model].bones;
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            const auto number = static_cast<float>(bone);
            const float lead = lead_of_a_bone * number + lead_over_a_model * number / static_cast<float>(bones.size());
            if (bones[bone].name.starts_with(of_the_first)) {
                leaves.push_back({model, bone, first_texture, first_size, lead});
            } else if (second_texture && bones[bone].name.starts_with(of_the_second)) {
                leaves.push_back({model, bone, *second_texture, second_size, lead});
            }
        }
    }
}

void Drawable::add_leaves_of(const data::Model& entry, const data::SpriteKindTable& kinds,
                             const ImageSource& sprites) {
    const auto foliage = [&](std::optional<std::uint16_t> kind) -> std::optional<Foliage> {
        if (!kind || *kind >= kinds.kinds.size() || !sprites) {
            return std::nullopt;
        }
        const auto& sprite = kinds.kinds[*kind];
        auto image = sprites(sprite.file);
        return image ? std::optional(Foliage{sprite.file, std::move(*image), sprite.size / entry.scale})
                     : std::nullopt;
    };
    if (!std::isfinite(entry.scale) || entry.scale <= 0.0F) {
        return;
    }
    if (auto first = foliage(entry.leaves)) {
        add_leaves(std::move(*first), foliage(entry.second_leaves));
    }
}

formats::Vec3 Drawable::bind_position(const Leaf& leaf) const {
    if (leaf.model >= models.size() || leaf.bone >= models[leaf.model].bones.size()) {
        return {};
    }
    return preimage_of_origin(models[leaf.model].bones[leaf.bone].inverse_world);
}

std::size_t Drawable::skin_matrix_of(const Leaf& leaf) const {
    if (leaf.model >= models.size() || leaf.bone >= models[leaf.model].bones.size()) {
        return 0;
    }
    return first_skin_matrix_of(*this, leaf.model) + leaf.bone;
}

std::vector<formats::Vec3> Drawable::leaf_positions(const Pose& pose) const {
    std::vector<formats::Vec3> places;
    places.reserve(leaves.size());
    for (const auto& leaf : leaves) {
        const std::size_t matrix = skin_matrix_of(leaf);
        const auto rest = bind_position(leaf);
        places.push_back(matrix < pose.skin_matrices.size() ? transform_point(pose.skin_matrices[matrix], rest) : rest);
    }
    return places;
}

bool Mesh::has_weights() const {
    const std::size_t numbers = vertices.size() * weights_per_vertex;
    return weights_per_vertex != 0 && bone_weights.size() >= numbers && bone_indices.size() >= numbers;
}

std::size_t Drawable::skin_matrix_count() const {
    std::size_t count = 1;
    for (const auto& model : models) {
        count += model.bones.size();
    }
    return count;
}

std::size_t Drawable::skin_matrix_of(const Mesh& mesh, std::size_t bone_index) const {
    if (bone_index >= mesh.bones.size() || !mesh.bones[bone_index] || mesh.model >= models.size() ||
        *mesh.bones[bone_index] >= models[mesh.model].bones.size()) {
        return 0;
    }
    return first_skin_matrix_of(*this, mesh.model) + *mesh.bones[bone_index];
}

Pose Drawable::pose(const Animation* playing, float seconds, std::uint32_t loops) const {
    if (playing == nullptr || models.empty()) {
        return pose({});
    }
    return pose(playing->local_pose(models.front(), seconds, loops));
}

Pose Drawable::pose(std::span<const formats::Gr2Transform> local_pose) const {
    Pose pose;
    pose.skin_matrices.reserve(skin_matrix_count());
    pose.skin_matrices.push_back(identity);
    for (std::size_t i = 0; i < models.size(); ++i) {
        const auto& bones = models[i].bones;
        auto world = world_pose(bones, i == 0 ? local_pose : std::span<const formats::Gr2Transform>());
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            pose.skin_matrices.push_back(multiply(bones[bone].inverse_world, world[bone]));
        }
        if (i == 0) {
            pose.bones = std::move(world);
        }
    }
    return pose;
}

std::optional<std::size_t> Drawable::bone_of(std::string_view name) const {
    if (models.empty()) {
        return std::nullopt;
    }
    const auto& bones = models.front().bones;
    const auto found =
        std::find_if(bones.begin(), bones.end(), [&](const auto& bone) { return bone.name == name; });
    return found != bones.end() ? std::optional(static_cast<std::size_t>(found - bones.begin())) : std::nullopt;
}

std::optional<formats::Vec3> Drawable::bone_position(const Pose& pose, std::string_view name) const {
    const auto bone = bone_of(name);
    if (!bone || *bone >= pose.bones.size()) {
        return std::nullopt;
    }
    const auto& matrix = pose.bones[*bone];
    return formats::Vec3{matrix[12], matrix[13], matrix[14]};
}

std::vector<Vertex> Drawable::skinned_vertices(const Pose& pose, std::size_t mesh) const {
    if (mesh >= meshes.size()) {
        return {};
    }
    const Skin skin(*this, pose, meshes[mesh]);
    std::vector<Vertex> vertices(meshes[mesh].vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        vertices[i] = skin.vertex(i);
    }
    return vertices;
}

std::vector<formats::Vec3> Drawable::skinned_positions(const Pose& pose, std::size_t mesh) const {
    if (mesh >= meshes.size()) {
        return {};
    }
    const Skin skin(*this, pose, meshes[mesh]);
    std::vector<formats::Vec3> positions(meshes[mesh].vertices.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        positions[i] = skin.position(i);
    }
    return positions;
}

std::vector<formats::Vec3> Drawable::skinned_positions(const Pose& pose, std::size_t mesh,
                                                       std::span<const std::uint32_t> vertices) const {
    const Skin skin(*this, pose, meshes.at(mesh));
    std::vector<formats::Vec3> positions(vertices.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        positions[i] = skin.position(vertices[i]);
    }
    return positions;
}

} // namespace odl::model
