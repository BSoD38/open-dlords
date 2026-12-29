#include "engine/formats/level_bsp.h"

#include "engine/formats/level_reading.h"

#include <algorithm>
#include <cctype>

namespace odl::formats {

namespace {

enum Lump : std::size_t {
    EntityLump,
    PlaneLump,
    TextureLump, // empty: the textures are in the .twd
    VertexLump,
    VisibilityLump,
    NodeLump,
    TextureInfoLump,
    FaceLump,
    SurfaceEdgeTagLump,
    ClipNodeLump,
    LeafLump,
    MarkSurfaceLump,
    EdgeLump,
    SurfaceEdgeLump,
    ModelLump,
    lump_count,
};

template <typename ReadRecord>
auto read_records(std::span<const std::byte> lump, std::size_t record_size, ReadRecord read_record) {
    if (lump.size() % record_size != 0) {
        throw FormatError("level bsp: a lump ends inside a record");
    }
    ByteReader reader(lump);
    std::vector<decltype(read_record(reader))> records;
    records.reserve(lump.size() / record_size);
    while (!reader.at_end()) {
        records.push_back(read_record(reader));
    }
    return records;
}

template <typename T, std::size_t N>
std::array<T, N> read_array(ByteReader& reader) {
    std::array<T, N> values;
    for (auto& value : values) {
        value = reader.read<T>();
    }
    return values;
}

LevelBsp::Plane read_plane(ByteReader& reader) {
    LevelBsp::Plane plane;
    plane.normal = read_vec3(reader);
    plane.distance = reader.read<float>();
    plane.type = reader.read<std::int32_t>();
    return plane;
}

LevelBsp::Node read_node(ByteReader& reader) {
    LevelBsp::Node node;
    node.plane = reader.read<std::int32_t>();
    node.children = read_array<std::int32_t, 2>(reader);
    node.mins = read_array<std::int16_t, 3>(reader);
    node.maxs = read_array<std::int16_t, 3>(reader);
    node.first_face = reader.read<std::uint32_t>();
    node.face_count = reader.read<std::uint32_t>();
    return node;
}

LevelBsp::TextureInfo read_texture_info(ByteReader& reader) {
    LevelBsp::TextureInfo info;
    info.s_axis = read_array<float, 4>(reader);
    info.t_axis = read_array<float, 4>(reader);
    info.anchor = read_vec3(reader);
    info.texture = reader.read<std::int32_t>();
    info.flags = reader.read<std::uint32_t>();
    return info;
}

LevelBsp::Face read_face(ByteReader& reader) {
    LevelBsp::Face face;
    face.plane = reader.read<std::uint32_t>();
    face.side = reader.read<std::uint16_t>();
    face.first_edge = reader.read<std::uint32_t>();
    face.edge_count = reader.read<std::uint32_t>();
    face.texture_info = reader.read<std::uint32_t>();
    face.styles = read_array<std::uint8_t, 4>(reader);
    face.light_offset = reader.read<std::int32_t>();
    return face;
}

LevelBsp::ClipNode read_clip_node(ByteReader& reader) {
    LevelBsp::ClipNode node;
    node.plane = reader.read<std::int32_t>();
    node.children = read_array<std::int32_t, 2>(reader);
    return node;
}

LevelBsp::Leaf read_leaf(ByteReader& reader) {
    LevelBsp::Leaf leaf;
    leaf.contents = reader.read<std::int32_t>();
    leaf.visibility_offset = reader.read<std::int32_t>();
    leaf.mins = read_array<std::int16_t, 3>(reader);
    leaf.maxs = read_array<std::int16_t, 3>(reader);
    leaf.first_mark_surface = reader.read<std::uint32_t>();
    leaf.mark_surface_count = reader.read<std::uint32_t>();
    leaf.ambient = read_array<std::uint8_t, 4>(reader);
    return leaf;
}

LevelBsp::Model read_model(ByteReader& reader) {
    LevelBsp::Model model;
    model.mins = read_vec3(reader);
    model.maxs = read_vec3(reader);
    model.origin = read_vec3(reader);
    model.head_nodes = read_array<std::int32_t, 4>(reader);
    model.visible_leaf_count = reader.read<std::int32_t>();
    model.first_face = reader.read<std::uint32_t>();
    model.face_count = reader.read<std::uint32_t>();
    model.kind = reader.read<std::uint32_t>();
    return model;
}

void require(bool condition, const char* message) {
    if (!condition) {
        throw FormatError(message);
    }
}

bool within(std::uint32_t first, std::uint32_t count, std::size_t size) {
    return first <= size && count <= size - first;
}

bool is_index(std::int32_t value, std::size_t size) {
    return value >= 0 && static_cast<std::size_t>(value) < size;
}

bool is_node_or_leaf(std::int32_t child, const LevelBsp& bsp) {
    return child >= 0 ? is_index(child, bsp.nodes.size()) : is_index(-(child + 1), bsp.leaves.size());
}

bool is_clip_node_or_contents(std::int32_t child, const LevelBsp& bsp) {
    return child < 0 || is_index(child, bsp.clip_nodes.size());
}

// Checks that each node has one parent and comes after it, so that a tree walk terminates and visits no node twice.
template <typename Node>
void check_trees(const std::vector<Node>& nodes, const char* message) {
    std::vector<bool> has_parent(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        for (const auto child : nodes[i].children) {
            if (child < 0) {
                continue;
            }
            const auto index = static_cast<std::size_t>(child);
            require(index > i && !has_parent[index], message);
            has_parent[index] = true;
        }
    }
}

void check_references(const LevelBsp& bsp) {
    for (const auto& plane : bsp.planes) {
        require(plane.type >= 0 && plane.type <= 5, "level bsp: unknown plane type");
    }
    for (const auto& node : bsp.nodes) {
        require(is_index(node.plane, bsp.planes.size()), "level bsp: node plane out of range");
        require(is_node_or_leaf(node.children[0], bsp) && is_node_or_leaf(node.children[1], bsp),
                "level bsp: node child out of range");
        require(within(node.first_face, node.face_count, bsp.faces.size()), "level bsp: node faces out of range");
    }
    for (const auto& face : bsp.faces) {
        require(face.plane < bsp.planes.size(), "level bsp: face plane out of range");
        require(within(face.first_edge, face.edge_count, bsp.surface_edges.size()), "level bsp: face edges out of range");
        require(face.texture_info < bsp.texture_infos.size(), "level bsp: face texture info out of range");
    }
    for (const auto& node : bsp.clip_nodes) {
        require(is_index(node.plane, bsp.planes.size()), "level bsp: clip node plane out of range");
        require(is_clip_node_or_contents(node.children[0], bsp) && is_clip_node_or_contents(node.children[1], bsp),
                "level bsp: clip node child out of range");
    }
    check_trees(bsp.nodes, "level bsp: the nodes are not a tree");
    check_trees(bsp.clip_nodes, "level bsp: the clip nodes are not a tree");
    for (const auto& leaf : bsp.leaves) {
        require(within(leaf.first_mark_surface, leaf.mark_surface_count, bsp.mark_surfaces.size()),
                "level bsp: leaf surfaces out of range");
        require(leaf.visibility_offset == LevelBsp::Leaf::no_visibility || is_index(leaf.visibility_offset, bsp.visibility.size()),
                "level bsp: leaf visibility out of range");
    }
    for (const auto surface : bsp.mark_surfaces) {
        require(surface < bsp.faces.size(), "level bsp: marked surface out of range");
    }
    for (const auto& edge : bsp.edges) {
        require(edge.vertices[0] < bsp.vertices.size() && edge.vertices[1] < bsp.vertices.size(),
                "level bsp: edge vertex out of range");
    }
    for (const auto edge : bsp.surface_edges) {
        const auto magnitude = edge < 0 ? -std::int64_t{edge} : std::int64_t{edge};
        require(static_cast<std::uint64_t>(magnitude) < bsp.edges.size(), "level bsp: surface edge out of range");
    }
    for (const auto& model : bsp.models) {
        require(is_node_or_leaf(model.head_nodes[0], bsp), "level bsp: model head node out of range");
        require(is_clip_node_or_contents(model.head_nodes[1], bsp) && is_clip_node_or_contents(model.head_nodes[2], bsp),
                "level bsp: model clip node out of range");
        require(within(model.first_face, model.face_count, bsp.faces.size()), "level bsp: model faces out of range");
        require(model.visible_leaf_count >= 0, "level bsp: negative visible leaf count");
    }
}

class EntityText {
public:
    explicit EntityText(std::string_view text) : text_(text) {}

    bool skip_space_and_check_end() {
        while (position_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[position_])) != 0) {
            ++position_;
        }
        return position_ == text_.size();
    }

    bool accept(char expected) {
        if (skip_space_and_check_end() || text_[position_] != expected) {
            return false;
        }
        ++position_;
        return true;
    }

    std::string quoted() {
        if (!accept('"')) {
            throw FormatError("level bsp: malformed entity text");
        }
        const auto end = text_.find('"', position_);
        if (end == std::string_view::npos) {
            throw FormatError("level bsp: malformed entity text");
        }
        std::string value(text_.substr(position_, end - position_));
        position_ = end + 1;
        return value;
    }

private:
    std::string_view text_;
    std::size_t position_ = 0;
};

} // namespace

std::optional<std::string_view> LevelBsp::Entity::find(std::string_view key) const {
    const auto found = std::find_if(properties.begin(), properties.end(), [&](const auto& property) { return property.first == key; });
    if (found == properties.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::vector<LevelBsp::Entity> LevelBsp::parse_entities(std::string_view text) {
    EntityText reader(text);
    std::vector<Entity> entities;
    while (!reader.skip_space_and_check_end()) {
        if (!reader.accept('{')) {
            throw FormatError("level bsp: malformed entity text");
        }
        Entity entity;
        while (!reader.accept('}')) {
            auto key = reader.quoted();
            entity.properties.emplace_back(std::move(key), reader.quoted());
        }
        entities.push_back(std::move(entity));
    }
    return entities;
}

LevelBsp LevelBsp::parse(std::span<const std::byte> data) {
    ByteReader header(data);
    if (header.read<std::uint32_t>() != format_version) {
        throw FormatError("level bsp: unsupported version");
    }
    std::array<std::span<const std::byte>, lump_count> lumps;
    for (auto& lump : lumps) {
        const auto offset = header.read<std::uint32_t>();
        lump = header.slice(offset, header.read<std::uint32_t>());
    }

    LevelBsp bsp;
    bsp.entities = parse_entities(c_string(lumps[EntityLump]));
    bsp.planes = read_records(lumps[PlaneLump], 20, read_plane);
    bsp.vertices = read_records(lumps[VertexLump], 12, read_vec3);
    bsp.visibility.assign(lumps[VisibilityLump].begin(), lumps[VisibilityLump].end());
    bsp.nodes = read_records(lumps[NodeLump], 32, read_node);
    bsp.texture_infos = read_records(lumps[TextureInfoLump], 52, read_texture_info);
    bsp.faces = read_records(lumps[FaceLump], 26, read_face);
    bsp.surface_edge_tags = read_records(lumps[SurfaceEdgeTagLump], 2, [](ByteReader& reader) { return reader.read<std::uint16_t>(); });
    bsp.clip_nodes = read_records(lumps[ClipNodeLump], 12, read_clip_node);
    bsp.leaves = read_records(lumps[LeafLump], 32, read_leaf);
    bsp.mark_surfaces = read_records(lumps[MarkSurfaceLump], 4, [](ByteReader& reader) { return reader.read<std::uint32_t>(); });
    bsp.edges = read_records(lumps[EdgeLump], 8, [](ByteReader& reader) { return Edge{read_array<std::uint32_t, 2>(reader)}; });
    bsp.surface_edges = read_records(lumps[SurfaceEdgeLump], 4, [](ByteReader& reader) { return reader.read<std::int32_t>(); });
    bsp.models = read_records(lumps[ModelLump], 68, read_model);
    check_references(bsp);
    return bsp;
}

std::vector<Vec3> LevelBsp::face_vertices(const Face& face) const {
    std::vector<Vec3> corners;
    corners.reserve(face.edge_count);
    for (std::size_t i = 0; i < face.edge_count; ++i) {
        const auto edge = surface_edges.at(face.first_edge + i);
        const auto vertex = edge >= 0 ? edges.at(static_cast<std::size_t>(edge)).vertices[0]
                                      : edges.at(static_cast<std::size_t>(-std::int64_t{edge})).vertices[1];
        corners.push_back(vertices.at(vertex));
    }
    return corners;
}

std::vector<bool> LevelBsp::visible_leaves(std::size_t leaf) const {
    const auto offset = leaves.at(leaf).visibility_offset;
    if (offset == Leaf::no_visibility) {
        return std::vector<bool>(leaves.size(), true);
    }

    // Run-length coded bits, one per leaf from leaf 1: a zero byte is followed by the number of zero bytes it stands for.
    const std::size_t last_leaf = std::min(leaves.size() - 1, models.empty() ? 0 : static_cast<std::size_t>(models.front().visible_leaf_count));
    std::vector<bool> visible(leaves.size(), false);
    ByteReader reader(visibility);
    reader.seek(static_cast<std::size_t>(offset));
    for (std::size_t first = 1; first <= last_leaf;) {
        const auto bits = reader.read<std::uint8_t>();
        if (bits == 0) {
            first += std::size_t{8} * reader.read<std::uint8_t>();
            continue;
        }
        for (std::size_t bit = 0; bit < 8 && first + bit <= last_leaf; ++bit) {
            visible[first + bit] = (bits >> bit & 1) != 0;
        }
        first += 8;
    }
    return visible;
}

} // namespace odl::formats
