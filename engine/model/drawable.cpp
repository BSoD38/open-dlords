#include "engine/model/drawable.h"

#include "engine/formats/byte_reader.h"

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

// The place in a posture's skin matrices of that of the first bone of a model.
std::size_t first_skin_matrix_of(const Drawable& drawable, std::size_t model) {
    std::size_t first = 1;
    for (std::size_t i = 0; i < model && i < drawable.models.size(); ++i) {
        first += drawable.models[i].bones.size();
    }
    return first;
}

// For each number a vertex can name a bone of its mesh by, that bone's skin matrix in a posture.
std::array<const Matrix*, 256> skin_matrices_of(const Drawable& drawable, const Posture& posture, const Mesh& mesh) {
    std::array<const Matrix*, 256> matrices;
    matrices.fill(&identity);
    if (mesh.model >= drawable.models.size()) {
        return matrices;
    }
    const std::size_t first = first_skin_matrix_of(drawable, mesh.model);
    const std::size_t bone_count = drawable.models[mesh.model].bones.size();
    for (std::size_t place = 0; place < matrices.size() && place < mesh.bones.size(); ++place) {
        const auto& bone = mesh.bones[place];
        if (bone && *bone < bone_count && first + *bone < posture.skin_matrices.size()) {
            matrices[place] = &posture.skin_matrices[first + *bone];
        }
    }
    return matrices;
}

formats::Vec3 with_weighted(const formats::Vec3& sum, const formats::Vec3& part, float weight) {
    return {sum.x + part.x * weight, sum.y + part.y * weight, sum.z + part.z * weight};
}

// Where a posture has the vertices of a mesh.
class Skin {
public:
    Skin(const Drawable& drawable, const Posture& posture, const Mesh& mesh)
        : mesh_(mesh), matrices_(skin_matrices_of(drawable, posture, mesh)),
          stored_(mesh.rigid ? *matrices_.front() == identity : !mesh.has_weights()) {}

    formats::Vec3 position(std::size_t number) const {
        const auto& stored = mesh_.vertices.at(number).position;
        if (stored_) {
            return stored;
        }
        if (mesh_.rigid) {
            return moved(*matrices_.front(), stored);
        }
        formats::Vec3 position;
        for_each_weight(number, [&](const Matrix& matrix, float weight) {
            position = with_weighted(position, moved(matrix, stored), weight);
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
            return {moved(matrix, stored.position), turned(matrix, stored.normal), stored.texture_coordinates};
        }
        Vertex vertex{{}, {}, stored.texture_coordinates};
        for_each_weight(number, [&](const Matrix& matrix, float weight) {
            vertex.position = with_weighted(vertex.position, moved(matrix, stored.position), weight);
            vertex.normal = with_weighted(vertex.normal, turned(matrix, stored.normal), weight);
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
    // The posture leaves the vertices where the file stores them.
    bool stored_;
};

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool starts_with_ignoring_case(std::string_view text, std::string_view start) {
    return text.size() >= start.size() &&
           std::equal(start.begin(), start.end(), text.begin(), [](char a, char b) { return lower(a) == lower(b); });
}

// The game holds the pixels of a swapped picture in 16 bits, five of them red, six green and
// five blue, and leaves out of a masked texture those that are 0.
bool black_in_16_bits(const std::byte* pixel) {
    return std::to_integer<unsigned>(pixel[0]) < 8 && std::to_integer<unsigned>(pixel[1]) < 4 &&
           std::to_integer<unsigned>(pixel[2]) < 8;
}

} // namespace

std::size_t Drawable::swap_textures(std::span<const data::TextureSwap> swaps, const SwapSource& pictures) {
    std::size_t swapped = 0;
    for (auto& texture : textures) {
        const auto swap = std::find_if(swaps.begin(), swaps.end(), [&](const data::TextureSwap& candidate) {
            return !candidate.original.empty() && starts_with_ignoring_case(texture.name, candidate.original);
        });
        if (swap == swaps.end() || texture.source == Texture::Source::Missing) {
            continue;
        }
        auto picture = pictures(*swap);
        if (!picture || picture->width != texture.picture.width || picture->height != texture.picture.height) {
            continue;
        }
        picture->has_alpha = texture.traits.has(data::TextureTraits::Masked);
        for (std::size_t at = 0; at + 3 < picture->rgba.size(); at += 4) {
            const bool left_out = picture->has_alpha && black_in_16_bits(&picture->rgba[at]);
            picture->rgba[at + 3] = std::byte{left_out ? std::uint8_t{0} : std::uint8_t{255}};
        }
        texture.picture = std::move(*picture);
        ++swapped;
    }
    return swapped;
}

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

void Drawable::add_leaves(Foliage first, std::optional<Foliage> second) {
    // The wind reaches the bones of a model one after another, and all of them in half a turn more.
    constexpr float lead_of_a_bone = 96.0F;
    constexpr float lead_over_a_model = 512.0F;
    constexpr std::string_view of_the_first = "LeafBase";
    constexpr std::string_view of_the_second = "BLeafBase";
    const auto texture_of = [this](Foliage& foliage) {
        Texture texture;
        texture.name = std::move(foliage.name);
        texture.source = Texture::Source::Sprite;
        texture.traits.flags = data::TextureTraits::Masked;
        texture.picture = std::move(foliage.picture);
        textures.push_back(std::move(texture));
        return textures.size() - 1;
    };
    const float first_side = first.side;
    const std::size_t first_texture = texture_of(first);
    const float second_side = second ? second->side : 0.0F;
    const std::optional<std::size_t> second_texture = second ? std::optional(texture_of(*second)) : std::nullopt;
    for (std::size_t model = 0; model < models.size(); ++model) {
        const auto& bones = models[model].bones;
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            const auto number = static_cast<float>(bone);
            const float lead = lead_of_a_bone * number + lead_over_a_model * number / static_cast<float>(bones.size());
            if (bones[bone].name.starts_with(of_the_first)) {
                leaves.push_back({model, bone, first_texture, first_side, lead});
            } else if (second_texture && bones[bone].name.starts_with(of_the_second)) {
                leaves.push_back({model, bone, *second_texture, second_side, lead});
            }
        }
    }
}

void Drawable::add_leaves_of(const data::Model& entry, const data::SpriteKindTable& kinds,
                             const PictureSource& sprites) {
    const auto foliage = [&](std::optional<std::uint16_t> kind) -> std::optional<Foliage> {
        if (!kind || *kind >= kinds.kinds.size() || !sprites) {
            return std::nullopt;
        }
        const auto& sprite = kinds.kinds[*kind];
        auto picture = sprites(sprite.file);
        return picture ? std::optional(Foliage{sprite.file, std::move(*picture), sprite.size / entry.scale})
                       : std::nullopt;
    };
    if (!std::isfinite(entry.scale) || entry.scale <= 0.0F) {
        return;
    }
    if (auto first = foliage(entry.leaves)) {
        add_leaves(std::move(*first), foliage(entry.second_leaves));
    }
}

formats::Vec3 Drawable::rest_place(const Leaf& leaf) const {
    if (leaf.model >= models.size() || leaf.bone >= models[leaf.model].bones.size()) {
        return {};
    }
    return moved_to_origin(models[leaf.model].bones[leaf.bone].inverse_world);
}

std::size_t Drawable::skin_matrix_of(const Leaf& leaf) const {
    if (leaf.model >= models.size() || leaf.bone >= models[leaf.model].bones.size()) {
        return 0;
    }
    return first_skin_matrix_of(*this, leaf.model) + leaf.bone;
}

std::vector<formats::Vec3> Drawable::leaf_places(const Posture& posture) const {
    std::vector<formats::Vec3> places;
    places.reserve(leaves.size());
    for (const auto& leaf : leaves) {
        const std::size_t matrix = skin_matrix_of(leaf);
        const auto rest = rest_place(leaf);
        places.push_back(matrix < posture.skin_matrices.size() ? moved(posture.skin_matrices[matrix], rest) : rest);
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

std::size_t Drawable::skin_matrix_of(const Mesh& mesh, std::size_t place) const {
    if (place >= mesh.bones.size() || !mesh.bones[place] || mesh.model >= models.size() ||
        *mesh.bones[place] >= models[mesh.model].bones.size()) {
        return 0;
    }
    return first_skin_matrix_of(*this, mesh.model) + *mesh.bones[place];
}

Posture Drawable::posture(const Animation* playing, float seconds, std::uint32_t rounds) const {
    Posture posture;
    posture.skin_matrices.reserve(skin_matrix_count());
    posture.skin_matrices.push_back(identity);
    for (std::size_t i = 0; i < models.size(); ++i) {
        const auto& bones = models[i].bones;
        std::vector<formats::Gr2Transform> pose;
        if (i == 0 && playing != nullptr) {
            pose = playing->pose(models[i], seconds, rounds);
        }
        auto world = world_pose(bones, pose);
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            posture.skin_matrices.push_back(product(bones[bone].inverse_world, world[bone]));
        }
        if (i == 0) {
            posture.bones = std::move(world);
        }
    }
    return posture;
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

std::optional<formats::Vec3> Drawable::bone_place(const Posture& posture, std::string_view name) const {
    const auto bone = bone_of(name);
    if (!bone || *bone >= posture.bones.size()) {
        return std::nullopt;
    }
    const auto& matrix = posture.bones[*bone];
    return formats::Vec3{matrix[12], matrix[13], matrix[14]};
}

std::vector<Vertex> Drawable::posed(const Posture& posture, std::size_t mesh) const {
    if (mesh >= meshes.size()) {
        return {};
    }
    const Skin skin(*this, posture, meshes[mesh]);
    std::vector<Vertex> vertices(meshes[mesh].vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        vertices[i] = skin.vertex(i);
    }
    return vertices;
}

std::vector<formats::Vec3> Drawable::posed_positions(const Posture& posture, std::size_t mesh) const {
    if (mesh >= meshes.size()) {
        return {};
    }
    const Skin skin(*this, posture, meshes[mesh]);
    std::vector<formats::Vec3> positions(meshes[mesh].vertices.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        positions[i] = skin.position(i);
    }
    return positions;
}

std::vector<formats::Vec3> Drawable::posed_positions(const Posture& posture, std::size_t mesh,
                                                     std::span<const std::uint32_t> vertices) const {
    const Skin skin(*this, posture, meshes.at(mesh));
    std::vector<formats::Vec3> positions(vertices.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        positions[i] = skin.position(vertices[i]);
    }
    return positions;
}

} // namespace odl::model
