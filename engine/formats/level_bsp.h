#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::formats {

// The game's world units per unit of length in the .bsp, .lgt and .nvs files.
constexpr float world_units_per_level_unit = 16.0F;

// .bsp: the geometry of one level, a Quake-style BSP with 32-bit indices. Y is up.
struct LevelBsp {
    static constexpr std::uint32_t format_version = 28;

    struct Entity {
        std::vector<std::pair<std::string, std::string>> properties;

        std::optional<std::string_view> find(std::string_view key) const;
    };

    struct Plane {
        Vec3 normal;
        float distance = 0;
        std::int32_t type = 0; // 0..2: normal along x, y, z; 3..5: normal mostly along x, y, z
    };

    struct Node {
        std::int32_t plane = 0;
        std::array<std::int32_t, 2> children{}; // a negative child is leaf -(child + 1)
        std::array<std::int16_t, 3> mins{};
        std::array<std::int16_t, 3> maxs{};
        std::uint32_t first_face = 0;
        std::uint32_t face_count = 0;
    };

    struct TextureInfo {
        static constexpr std::uint32_t index_mask = 0xFFF;

        std::array<float, 4> s_axis{}; // texture s, in texels = 4 * dot(position - anchor, xyz) + w
        std::array<float, 4> t_axis{};
        Vec3 anchor; // on the face's plane
        std::int32_t texture = -1;
        std::uint32_t flags = 0;

        bool has_texture() const { return texture >= 0; }
        std::size_t texture_index() const { return static_cast<std::uint32_t>(texture) & index_mask; }
        std::uint32_t texture_flags() const { return static_cast<std::uint32_t>(texture) & ~index_mask; }
    };

    struct Face {
        std::uint32_t plane = 0;
        std::uint16_t side = 0; // 1: the face's normal is opposite to the plane's
        std::uint32_t first_edge = 0;
        std::uint32_t edge_count = 0;
        std::uint32_t texture_info = 0;
        std::array<std::uint8_t, 4> styles{};
        std::int32_t light_offset = -1;
    };

    struct ClipNode {
        static constexpr std::int32_t empty = -1;
        static constexpr std::int32_t solid = -2;

        std::int32_t plane = 0;
        std::array<std::int32_t, 2> children{}; // a negative child is the contents on that side
    };

    struct Leaf {
        static constexpr std::int32_t no_visibility = -1;

        std::int32_t contents = 0;
        std::int32_t visibility_offset = no_visibility;
        std::array<std::int16_t, 3> mins{};
        std::array<std::int16_t, 3> maxs{};
        std::uint32_t first_mark_surface = 0;
        std::uint32_t mark_surface_count = 0;
        std::array<std::uint8_t, 4> ambient{};
    };

    struct Edge {
        std::array<std::uint32_t, 2> vertices{};
    };

    struct Model {
        enum Kind : std::uint32_t { World = 0, SlidingDoor = 1, RotatingDoor = 2 };

        Vec3 mins;
        Vec3 maxs;
        Vec3 origin;
        std::array<std::int32_t, 4> head_nodes{}; // [0] in nodes, [1] and [2] in clip_nodes
        std::int32_t visible_leaf_count = 0;
        std::uint32_t first_face = 0;
        std::uint32_t face_count = 0;
        std::uint32_t kind = World;
    };

    std::vector<Entity> entities;
    std::vector<Plane> planes;
    std::vector<Vec3> vertices;
    std::vector<std::byte> visibility;
    std::vector<Node> nodes;
    std::vector<TextureInfo> texture_infos;
    std::vector<Face> faces;
    std::vector<std::uint16_t> surface_edge_tags; // one per surface edge, meaning unknown
    std::vector<ClipNode> clip_nodes;
    std::vector<Leaf> leaves;
    std::vector<std::uint32_t> mark_surfaces;
    std::vector<Edge> edges;
    std::vector<std::int32_t> surface_edges; // negative: edge -n walked from its second vertex
    std::vector<Model> models;

    static LevelBsp parse(std::span<const std::byte> data);
    static std::vector<Entity> parse_entities(std::string_view text);

    std::vector<Vec3> face_vertices(const Face& face) const;

    // The potentially visible set of a leaf: element i tells whether leaf i is visible from it.
    std::vector<bool> visible_leaves(std::size_t leaf) const;
};

} // namespace odl::formats
