#include "engine/formats/gr2_scene.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <numbers>
#include <string_view>

namespace odl::formats {

namespace {

using Location = Gr2File::Location;

// The objects of one kind, first those of the file's own list in its order, then any that only another
// object references.
class Catalogue {
public:
    void add_all(const Gr2Object& root, std::string_view list) {
        if (!root.has(list)) {
            return;
        }
        const auto items = root.array(list);
        for (std::size_t i = 0; i < items.size(); ++i) {
            index_of(items[i]);
        }
    }

    std::size_t index_of(const Gr2Object& object) {
        const auto [found, added] = indices_.try_emplace(object.location(), objects_.size());
        if (added) {
            objects_.push_back(object);
        }
        return found->second;
    }

    std::optional<std::size_t> index_of(const std::optional<Gr2Object>& object) {
        return object ? std::optional(index_of(*object)) : std::nullopt;
    }

    std::size_t size() const { return objects_.size(); }
    // By value: reading one object can add others.
    Gr2Object operator[](std::size_t index) const { return objects_[index]; }

private:
    std::map<Location, std::size_t> indices_;
    std::vector<Gr2Object> objects_;
};

template <typename T>
T load(const std::byte* at) {
    std::byte raw[sizeof(T)];
    std::memcpy(raw, at, sizeof(T));
    if constexpr (std::endian::native == std::endian::big) {
        std::reverse(std::begin(raw), std::end(raw));
    }
    T value;
    std::memcpy(&value, raw, sizeof(T));
    return value;
}

// One member of every element of a contiguous array.
class Column {
public:
    Column(const Gr2Array& items, std::string_view name) : member_(items.type().find(name)), size_(items.size()) {
        if (member_ == nullptr || items.empty()) {
            return;
        }
        if (!items.contiguous()) {
            throw FormatError("gr2: numbers that do not lie one after another");
        }
        stride_ = items.type().size;
        first_ = items.file().bytes(*items.location(), size_ * stride_).data() + member_->offset;
    }

    bool present() const { return first_ != nullptr; }

    bool is(Gr2Kind kind, std::uint32_t width) const { return member_->kind == kind && member_->count == width; }

    template <typename T>
    T at(std::size_t element, std::size_t index) const {
        return load<T>(first_ + element * stride_ + index * member_->size);
    }

    std::size_t size() const { return size_; }

private:
    const Gr2Member* member_;
    std::size_t size_;
    std::size_t stride_ = 0;
    const std::byte* first_ = nullptr;
};

[[noreturn]] void unknown_layout(std::string_view member) {
    throw FormatError("gr2: " + std::string(member) + " in a layout the reader does not know");
}

std::vector<Vec3> vectors(const Gr2Array& items, std::string_view name) {
    const Column column(items, name);
    std::vector<Vec3> values;
    if (!column.present()) {
        return values;
    }
    if (!column.is(Gr2Kind::Real32, 3)) {
        unknown_layout(name);
    }
    values.reserve(column.size());
    for (std::size_t i = 0; i < column.size(); ++i) {
        values.push_back({column.at<float>(i, 0), column.at<float>(i, 1), column.at<float>(i, 2)});
    }
    return values;
}

std::vector<std::array<float, 2>> pairs(const Gr2Array& items, std::string_view name) {
    const Column column(items, name);
    std::vector<std::array<float, 2>> values;
    if (!column.present()) {
        return values;
    }
    if (!column.is(Gr2Kind::Real32, 2)) {
        unknown_layout(name);
    }
    values.reserve(column.size());
    for (std::size_t i = 0; i < column.size(); ++i) {
        values.push_back({column.at<float>(i, 0), column.at<float>(i, 1)});
    }
    return values;
}

std::vector<std::uint8_t> bytes(const Gr2Array& items, std::string_view name, Gr2Kind kind, std::uint32_t width) {
    const Column column(items, name);
    std::vector<std::uint8_t> values;
    if (!column.present()) {
        return values;
    }
    if (!column.is(kind, width)) {
        unknown_layout(name);
    }
    values.reserve(column.size() * width);
    for (std::size_t i = 0; i < column.size(); ++i) {
        for (std::uint32_t k = 0; k < width; ++k) {
            values.push_back(column.at<std::uint8_t>(i, k));
        }
    }
    return values;
}

std::vector<float> reals(const Gr2Array& items) {
    std::vector<float> values;
    if (items.empty()) {
        return values;
    }
    const auto& members = items.type().members;
    if (members.size() != 1 || members[0].kind != Gr2Kind::Real32 || members[0].count != 1) {
        unknown_layout("a list of numbers");
    }
    const Column column(items, members[0].name);
    values.reserve(column.size());
    for (std::size_t i = 0; i < column.size(); ++i) {
        values.push_back(column.at<float>(i, 0));
    }
    return values;
}

Vec3 vec3(const Gr2Object& object, std::string_view member) {
    return {object.real(member, 0), object.real(member, 1), object.real(member, 2)};
}

std::uint32_t count_of(const Gr2Object& object, std::string_view member) {
    const auto value = object.integer(member);
    if (value < 0) {
        throw FormatError("gr2: member " + std::string(member) + " is below nothing");
    }
    return static_cast<std::uint32_t>(value);
}

Gr2Scene::ArtTool read_art_tool(const Gr2Object& object) {
    Gr2Scene::ArtTool tool;
    tool.name = object.text("FromArtToolName");
    tool.units_per_meter = object.real("UnitsPerMeter");
    tool.origin = vec3(object, "Origin");
    tool.right = vec3(object, "RightVector");
    tool.up = vec3(object, "UpVector");
    tool.back = vec3(object, "BackVector");
    return tool;
}

Gr2Scene::Texture read_texture(const Gr2Object& object) {
    Gr2Scene::Texture texture;
    texture.file = object.text("FromFileName");
    texture.width = count_of(object, "Width");
    texture.height = count_of(object, "Height");
    texture.encoding = static_cast<std::int32_t>(object.integer("Encoding"));
    texture.sub_format = static_cast<std::int32_t>(object.integer("SubFormat"));
    const auto layout = object.part("Layout");
    texture.bytes_per_pixel = count_of(layout, "BytesPerPixel");
    for (std::size_t i = 0; i < 4; ++i) {
        texture.component_shifts[i] = static_cast<std::int32_t>(layout.integer("ShiftForComponent", i));
        texture.component_bits[i] = static_cast<std::int32_t>(layout.integer("BitsForComponent", i));
    }
    if (const auto images = object.array("Images"); !images.empty()) {
        const auto levels = images[0].array("MIPLevels");
        for (std::size_t i = 0; i < levels.size(); ++i) {
            // Later revisions of Granny's structures name the member PixelBytes.
            const auto pixels = levels[i].array(levels[i].has("Pixels") ? "Pixels" : "PixelBytes");
            auto& level = texture.mip_levels.emplace_back();
            level.stride = count_of(levels[i], "Stride");
            if (pixels.empty()) {
                continue;
            }
            if (!pixels.contiguous() || pixels.type().size != 1) {
                unknown_layout("Pixels");
            }
            const auto data = object.file().bytes(*pixels.location(), pixels.size());
            level.pixels.assign(data.begin(), data.end());
        }
    }
    return texture;
}

Gr2Scene::Material read_material(const Gr2Object& object, Catalogue& materials, Catalogue& textures) {
    Gr2Scene::Material material;
    material.name = object.text("Name");
    const auto maps = object.array("Maps");
    for (std::size_t i = 0; i < maps.size(); ++i) {
        material.maps.push_back({maps[i].text("Usage"), materials.index_of(maps[i].target("Map"))});
    }
    material.texture = textures.index_of(object.target("Texture"));
    return material;
}

Gr2Scene::Skeleton read_skeleton(const Gr2Object& object) {
    Gr2Scene::Skeleton skeleton;
    skeleton.name = object.text("Name");
    const auto bones = object.array("Bones");
    skeleton.bones.reserve(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const auto source = bones[i];
        Gr2Scene::Bone bone;
        bone.name = source.text("Name");
        if (const auto parent = source.integer("ParentIndex"); parent >= 0) {
            if (static_cast<std::size_t>(parent) >= i) {
                throw FormatError("gr2: a bone that does not come after its parent");
            }
            bone.parent = static_cast<std::size_t>(parent);
        }
        bone.transform = source.transform("Transform");
        for (std::size_t k = 0; k < bone.inverse_world.size(); ++k) {
            bone.inverse_world[k] = source.real("InverseWorldTransform", k);
        }
        skeleton.bones.push_back(std::move(bone));
    }
    return skeleton;
}

void read_vertices(const Gr2Array& vertices, Gr2Scene::Mesh& mesh) {
    mesh.positions = vectors(vertices, "Position");
    if (mesh.positions.size() != vertices.size()) {
        unknown_layout("Position");
    }
    mesh.normals = vectors(vertices, "Normal");
    mesh.texture_coordinates = pairs(vertices, "TextureCoordinates0");
    if (const auto* weights = vertices.type().find("BoneWeights")) {
        mesh.weights_per_vertex = weights->count;
        mesh.bone_weights = bytes(vertices, "BoneWeights", Gr2Kind::NormalUInt8, weights->count);
        mesh.bone_indices = bytes(vertices, "BoneIndices", Gr2Kind::UInt8, weights->count);
        if (mesh.bone_indices.size() != mesh.bone_weights.size()) {
            unknown_layout("BoneIndices");
        }
    }
}

std::vector<std::uint32_t> read_indices(const Gr2Object& topology, std::size_t vertex_count) {
    const auto wide = topology.array("Indices");
    const auto narrow = topology.array("Indices16");
    const bool is_wide = !wide.empty();
    const auto& items = is_wide ? wide : narrow;
    const std::string_view name = is_wide ? "Int32" : "Int16";

    std::vector<std::uint32_t> indices;
    const Column column(items, name);
    if (!column.present()) {
        if (!items.empty()) {
            unknown_layout("Indices");
        }
        return indices;
    }
    if (!column.is(is_wide ? Gr2Kind::Int32 : Gr2Kind::Int16, 1)) {
        unknown_layout("Indices");
    }
    if (column.size() % 3 != 0) {
        throw FormatError("gr2: a mesh whose indices do not make whole triangles");
    }
    indices.reserve(column.size());
    for (std::size_t i = 0; i < column.size(); ++i) {
        // A 16-bit index above 32767 is stored as a negative number.
        const std::uint32_t index = is_wide ? static_cast<std::uint32_t>(column.at<std::int32_t>(i, 0))
                                            : std::uint32_t{column.at<std::uint16_t>(i, 0)};
        if (index >= vertex_count) {
            throw FormatError("gr2: a triangle with an index that is no vertex of its mesh");
        }
        indices.push_back(index);
    }
    return indices;
}

Gr2Scene::Mesh read_mesh(const Gr2Object& object, Catalogue& materials) {
    Gr2Scene::Mesh mesh;
    mesh.name = object.text("Name");
    if (const auto data = object.target("PrimaryVertexData")) {
        read_vertices(data->array("Vertices"), mesh);
    }

    const auto bindings = object.array("MaterialBindings");
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        mesh.materials.push_back(materials.index_of(bindings[i].target("Material")));
    }
    const auto bones = object.array("BoneBindings");
    for (std::size_t i = 0; i < bones.size(); ++i) {
        mesh.bones.push_back({bones[i].text("BoneName"), vec3(bones[i], "OBBMin"), vec3(bones[i], "OBBMax")});
    }
    if (std::any_of(mesh.bone_indices.begin(), mesh.bone_indices.end(),
                    [&](std::uint8_t bone) { return bone >= mesh.bones.size(); })) {
        throw FormatError("gr2: a vertex weighted to a bone its mesh does not name");
    }

    if (const auto topology = object.target("PrimaryTopology")) {
        mesh.indices = read_indices(*topology, mesh.positions.size());
        const auto groups = topology->array("Groups");
        for (std::size_t i = 0; i < groups.size(); ++i) {
            Gr2Scene::Mesh::Group group;
            group.material = count_of(groups[i], "MaterialIndex");
            group.first_triangle = count_of(groups[i], "TriFirst");
            group.triangle_count = count_of(groups[i], "TriCount");
            const std::size_t triangles = mesh.indices.size() / 3;
            if (group.first_triangle > triangles || group.triangle_count > triangles - group.first_triangle) {
                throw FormatError("gr2: a group of triangles that its mesh does not have");
            }
            mesh.groups.push_back(group);
        }
    }
    return mesh;
}

// The forms of a curve by the number in its `Format`, as Granny's table of them has them.
constexpr std::int64_t identity_form = 2;             // DaIdentity
constexpr std::int64_t quantised_quaternion_form = 9; // D4nK8uC7u

struct Quantisation {
    float scale = 0;
    float offset = 0;
};

// What a number of four bits in `ScaleOffsetTableEntries` chooses for one component of the quaternions.
Quantisation quantisation(std::uint32_t choice) {
    constexpr std::array<float, 8> scales = {1.0F, 0.5F, 0.25F, 0.25F, 0.25F, 0.125F, 0.125F, 0.125F};
    constexpr std::array<float, 8> offsets = {-0.5F, -0.25F, -0.375F, -0.125F, 0.125F, -0.125F, -0.0625F, 0.0F};
    const float sign = (choice & 8U) != 0 ? -1.0F : 1.0F;
    const float unit = sign * std::numbers::sqrt2_v<float>;
    return {unit * scales[choice & 7U] / 127.0F, unit * offsets[choice & 7U]};
}

// A byte for each knot, then three for each quaternion: seven bits each for three of its components.
// The top bits of the second and third bytes name the component left out, which is what makes the
// quaternion of unit length; the top bit of the first byte makes it negative.
Gr2Scene::Curve read_quantised_quaternions(const Gr2Object& data, std::int32_t degree) {
    const auto stored = data.array("KnotsControls");
    if (stored.empty()) {
        return {degree, {}, {}};
    }
    if (!stored.contiguous() || stored.type().size != 1) {
        unknown_layout("KnotsControls");
    }
    const auto bytes = data.file().bytes(*stored.location(), stored.size());
    const std::size_t count = bytes.size() / 4;
    const auto byte = [&](std::size_t index) { return std::to_integer<std::uint32_t>(bytes[index]); };

    const auto choices = static_cast<std::uint32_t>(data.integer("ScaleOffsetTableEntries"));
    std::array<Quantisation, 4> components;
    for (std::size_t i = 0; i < components.size(); ++i) {
        components[i] = quantisation((choices >> (4 * i)) & 15U);
    }
    const float knots_per_second = data.real("OneOverKnotScale");

    Gr2Scene::Curve curve;
    curve.degree = degree;
    curve.knots.reserve(count);
    curve.control_points.reserve(count * 4);
    for (std::size_t i = 0; i < count; ++i) {
        curve.knots.push_back(static_cast<float>(byte(i)) / knots_per_second);
    }
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t first = count + 3 * i;
        const std::size_t left_out = ((byte(first + 1) >> 7) << 1) | (byte(first + 2) >> 7);
        std::array<float, 4> quaternion{};
        float rest = 1.0F;
        for (std::size_t k = 0; k < 3; ++k) {
            const std::size_t component = (left_out + 1 + k) & 3;
            const auto& [scale, offset] = components[component];
            quaternion[component] = static_cast<float>(byte(first + k) & 127U) * scale + offset;
            rest -= quaternion[component] * quaternion[component];
        }
        quaternion[left_out] = std::sqrt(std::max(rest, 0.0F));
        if ((byte(first) & 128U) != 0) {
            quaternion[left_out] = -quaternion[left_out];
        }
        curve.control_points.insert(curve.control_points.end(), quaternion.begin(), quaternion.end());
    }
    return curve;
}

Gr2Scene::Curve read_curve(const Gr2Object& object) {
    if (object.has("Degree")) {
        return {static_cast<std::int32_t>(object.integer("Degree")), reals(object.array("Knots")),
                reals(object.array("Controls"))};
    }
    // Later revisions keep a curve as a structure of one of several forms, each starting with a header.
    const auto data = object.target("CurveData");
    if (!data || data->type().members.empty() || data->type().members[0].kind != Gr2Kind::Inline) {
        unknown_layout("CurveData");
    }
    const auto& header_name = data->type().members[0].name;
    const auto header = data->part(header_name);
    const auto degree = static_cast<std::int32_t>(header.integer("Degree"));
    switch (header.integer("Format")) {
    case identity_form:
        return {degree, {}, {}};
    case quantised_quaternion_form:
        return read_quantised_quaternions(*data, degree);
    default:
        throw FormatError("gr2: a curve of a form the reader does not decode: " + header_name);
    }
}

Gr2Scene::TrackGroup read_track_group(const Gr2Object& object) {
    Gr2Scene::TrackGroup group;
    group.name = object.text("Name");
    const auto tracks = object.array("TransformTracks");
    group.transform_tracks.reserve(tracks.size());
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const auto track = tracks[i];
        group.transform_tracks.push_back({track.text("Name"), read_curve(track.part("PositionCurve")),
                                          read_curve(track.part("OrientationCurve")),
                                          read_curve(track.part("ScaleShearCurve"))});
    }
    group.initial_placement = object.transform("InitialPlacement");
    group.accumulation_flags = static_cast<std::int32_t>(object.integer("AccumulationFlags"));
    group.loop_translation = vec3(object, "LoopTranslation");
    return group;
}

// The map usages that Granny takes for diffuse colour, after the art tools it knows.
constexpr std::string_view diffuse_uses[] = {"Diffuse Color", "color", "BaseColor"};

bool is_diffuse_use(std::string_view usage) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    const auto same = [&](std::string_view name) {
        return std::equal(usage.begin(), usage.end(), name.begin(), name.end(),
                          [&](char a, char b) { return lower(a) == lower(b); });
    };
    return std::any_of(std::begin(diffuse_uses), std::end(diffuse_uses), same);
}

std::optional<std::size_t> first_texture(const Gr2Scene& scene, std::size_t material, std::size_t depth) {
    if (material >= scene.materials.size() || depth > scene.materials.size()) {
        return std::nullopt;
    }
    const auto& found = scene.materials[material];
    if (found.texture) {
        return found.texture;
    }
    for (const auto& map : found.maps) {
        if (map.material) {
            if (const auto texture = first_texture(scene, *map.material, depth + 1)) {
                return texture;
            }
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<std::size_t> Gr2Scene::diffuse_texture(std::size_t material) const {
    if (material >= materials.size()) {
        return std::nullopt;
    }
    for (const auto& map : materials[material].maps) {
        if (map.material && is_diffuse_use(map.usage)) {
            if (const auto texture = first_texture(*this, *map.material, 0)) {
                return texture;
            }
        }
    }
    return std::nullopt;
}

Gr2Scene Gr2Scene::read(const Gr2File& file) {
    const auto root = Gr2Object::root(file);
    Catalogue textures;
    Catalogue materials;
    Catalogue skeletons;
    Catalogue meshes;
    Catalogue track_groups;
    textures.add_all(root, "Textures");
    materials.add_all(root, "Materials");
    skeletons.add_all(root, "Skeletons");
    meshes.add_all(root, "Meshes");
    track_groups.add_all(root, "TrackGroups");

    Gr2Scene scene;
    if (const auto tool = root.target("ArtToolInfo")) {
        scene.art_tool = read_art_tool(*tool);
    }

    const auto models = root.array("Models");
    for (std::size_t i = 0; i < models.size(); ++i) {
        const auto source = models[i];
        Model model;
        model.name = source.text("Name");
        model.skeleton = skeletons.index_of(source.target("Skeleton"));
        model.initial_placement = source.transform("InitialPlacement");
        const auto bindings = source.array("MeshBindings");
        for (std::size_t k = 0; k < bindings.size(); ++k) {
            if (const auto mesh = bindings[k].target("Mesh")) {
                model.meshes.push_back(meshes.index_of(*mesh));
            }
        }
        scene.models.push_back(std::move(model));
    }

    const auto animations = root.array("Animations");
    for (std::size_t i = 0; i < animations.size(); ++i) {
        const auto source = animations[i];
        Animation animation;
        animation.name = source.text("Name");
        animation.duration = source.real("Duration");
        animation.time_step = source.real("TimeStep");
        const auto groups = source.array("TrackGroups");
        for (std::size_t k = 0; k < groups.size(); ++k) {
            animation.track_groups.push_back(track_groups.index_of(groups[k]));
        }
        scene.animations.push_back(std::move(animation));
    }

    for (std::size_t i = 0; i < meshes.size(); ++i) {
        scene.meshes.push_back(read_mesh(meshes[i], materials));
    }
    for (std::size_t i = 0; i < materials.size(); ++i) {
        scene.materials.push_back(read_material(materials[i], materials, textures));
    }
    for (std::size_t i = 0; i < textures.size(); ++i) {
        scene.textures.push_back(read_texture(textures[i]));
    }
    for (std::size_t i = 0; i < skeletons.size(); ++i) {
        scene.skeletons.push_back(read_skeleton(skeletons[i]));
    }
    for (std::size_t i = 0; i < track_groups.size(); ++i) {
        scene.track_groups.push_back(read_track_group(track_groups[i]));
    }
    return scene;
}

} // namespace odl::formats
