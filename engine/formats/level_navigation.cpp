#include "engine/formats/level_navigation.h"

#include "engine/formats/level_reading.h"

namespace odl::formats {

namespace {

constexpr std::int32_t magic = -666;
constexpr std::size_t header_size = 12;
constexpr std::size_t node_record_size = 32;

} // namespace

LevelNavigation LevelNavigation::parse(std::span<const std::byte> nodes_file, std::span<const std::byte> leaves_file) {
    ByteReader reader(nodes_file);
    if (reader.read<std::int32_t>() != magic) {
        throw FormatError("level navigation: bad magic");
    }
    LevelNavigation navigation;
    navigation.next_id = reader.read<std::uint32_t>();
    const auto count = reader.read<std::uint32_t>();
    if (nodes_file.size() - header_size != std::size_t{count} * node_record_size) {
        throw FormatError("level navigation: node count does not match the file size");
    }

    std::vector<bool> id_taken(std::size_t{max_id} + 1, false);
    navigation.nodes.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        Node node;
        node.position = read_vec3(reader);
        reader.read<std::uint32_t>();
        for (auto& link : node.links) {
            link = reader.read<std::int16_t>();
            if (link < none || (link != none && static_cast<std::uint32_t>(link) >= count)) {
                throw FormatError("level navigation: link out of range");
            }
        }
        node.flags = reader.read<std::uint16_t>();
        node.id = reader.read<std::uint16_t>();
        if (node.id > max_id || id_taken[node.id]) {
            throw FormatError("level navigation: node id out of range or used twice");
        }
        id_taken[node.id] = true;
        navigation.nodes.push_back(node);
    }

    if (leaves_file.size() % 4 != 0) {
        throw FormatError("level navigation: leaf file ends inside a record");
    }
    ByteReader leaves(leaves_file);
    navigation.leaf_nodes.reserve(leaves_file.size() / 4);
    while (!leaves.at_end()) {
        const auto node = leaves.read<std::int32_t>();
        if (node < none || (node != none && static_cast<std::uint32_t>(node) >= count)) {
            throw FormatError("level navigation: leaf node out of range");
        }
        navigation.leaf_nodes.push_back(node);
    }
    return navigation;
}

} // namespace odl::formats
