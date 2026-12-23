#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// .nvs and .l2n: the waypoint graph of one level and the waypoint of each BSP leaf.
struct LevelNavigation {
    static constexpr std::int32_t none = -1;
    static constexpr std::uint16_t max_id = 19999;

    struct Node {
        Vec3 position;
        std::array<std::int16_t, 6> links{none, none, none, none, none, none};
        std::uint16_t flags = 0;
        std::uint16_t id = 0; // unique in the level
    };

    std::uint32_t next_id = 0;
    std::vector<Node> nodes;
    std::vector<std::int32_t> leaf_nodes; // by BSP leaf: an index into nodes, or none

    static LevelNavigation parse(std::span<const std::byte> nodes_file, std::span<const std::byte> leaves_file);
};

} // namespace odl::formats
