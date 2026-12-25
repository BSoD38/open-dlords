#include "engine/formats/terrain.h"

#include "engine/formats/byte_reader.h"

#include <string>

namespace odl::formats {

namespace {

constexpr std::size_t grid_point_bytes = 10;
constexpr std::size_t node_bytes = 20;
constexpr std::size_t placement_bytes = 52;

enum TileFlag : std::uint16_t {
    RoadPiece = 0x00FF,
    RoadTurns = 0x0300,
    Water = 0x1000,
    RoadFlipped = 0x2000,
    AlwaysTiles = 0x4000,
    HasRoad = 0x8000,
};

enum TextureFlag : std::uint16_t {
    TextureTurns = 0x0003,
    TextureFlipped = 0x4000,
};

enum ObjectFlag : std::uint16_t {
    IsProp = 0x01,
    IsSprite = 0x02,
    Marked = 0x04,
};

// Both files start with their own header size, the block counts along x and z and the cell
// count along a block's edge. The game takes the last three for granted.
std::uint32_t read_shape(ByteReader& reader, std::size_t header_size, const char* file) {
    const auto first_block = reader.read<std::uint32_t>();
    const auto blocks_x = reader.read<std::uint32_t>();
    const auto blocks_z = reader.read<std::uint32_t>();
    const auto cells = reader.read<std::uint32_t>();
    if (first_block < header_size) {
        throw FormatError(std::string(file) + ": blocks that start inside the header");
    }
    if (blocks_x != Terrain::blocks_per_side || blocks_z != Terrain::blocks_per_side ||
        cells != Terrain::cells_per_block) {
        throw FormatError(std::string(file) + ": not 16 x 16 blocks of 128 x 128 cells");
    }
    return first_block;
}

Vec3 read_vec3(ByteReader& reader) {
    Vec3 value;
    value.x = reader.read<float>();
    value.y = reader.read<float>();
    value.z = reader.read<float>();
    return value;
}

std::array<std::uint8_t, 4> read_ground(ByteReader& reader) {
    std::array<std::uint8_t, 4> ground{};
    for (auto& number : ground) {
        number = reader.read<std::uint8_t>();
    }
    return ground;
}

} // namespace

TerrainGridHeader TerrainGridHeader::parse(std::span<const std::byte> start_of_file) {
    ByteReader reader(start_of_file);
    TerrainGridHeader header;
    header.first_block = read_shape(reader, size, "terrain grid");
    header.lowest = reader.read<float>();
    header.highest = reader.read<float>();
    return header;
}

TerrainGrid TerrainGrid::parse(std::span<const std::byte> block) {
    if (block.size() != TerrainGridHeader::block_bytes) {
        throw FormatError("terrain grid: a block of the wrong size");
    }
    ByteReader reader(block);
    TerrainGrid grid;
    grid.points.resize(block.size() / grid_point_bytes);
    for (auto& point : grid.points) {
        point.height = reader.read<float>();
        point.water_height = reader.read<float>();
        point.shade = reader.read<std::uint8_t>();
        // The game keeps the light of passing light sources in this byte.
        reader.read<std::uint8_t>();
    }
    return grid;
}

TerrainQuadHeader TerrainQuadHeader::parse(std::span<const std::byte> start_of_file) {
    ByteReader reader(start_of_file);
    TerrainQuadHeader header;
    header.first_block = read_shape(reader, size, "terrain quadtree");
    if (reader.read<std::uint32_t>() != TerrainQuadtree::node_count) {
        throw FormatError("terrain quadtree: not 5461 nodes to a block");
    }
    return header;
}

std::size_t TerrainQuadHeader::block_offset(std::size_t block) const {
    return first_block + block * TerrainQuadtree::block_bytes;
}

TerrainQuadtree TerrainQuadtree::parse(std::span<const std::byte> block) {
    if (block.size() != block_bytes) {
        throw FormatError("terrain quadtree: a block of the wrong size");
    }
    ByteReader reader(block);
    TerrainQuadtree tree;
    for (std::size_t level = 0; level < level_count; ++level) {
        const std::size_t count = nodes_per_side(level) * nodes_per_side(level);
        tree.levels[level].reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            Node node;
            node.roughness = reader.read<float>();
            node.highest = reader.read<float>();
            const auto ground = read_ground(reader);
            const auto texture = reader.read<std::uint16_t>();
            const auto texture_flags = reader.read<std::uint16_t>();
            const auto flags = reader.read<std::uint16_t>();
            reader.read<std::uint16_t>();
            tree.levels[level].push_back(node);

            if (level == 0) {
                const bool has_road = (flags & HasRoad) != 0;
                const std::uint16_t known = Water | (has_road ? HasRoad | RoadPiece | RoadTurns | RoadFlipped : 0);
                if ((flags & ~known) != 0 || (texture_flags & ~(TextureTurns | TextureFlipped)) != 0 ||
                    (has_road && (flags & RoadPiece) >= road_pieces)) {
                    throw FormatError("terrain quadtree: a tile with flags that are not known");
                }
                Tile tile;
                tile.ground = ground;
                tile.texture = texture;
                tile.quarter_turns = static_cast<std::uint8_t>(texture_flags & TextureTurns);
                tile.flipped = (texture_flags & TextureFlipped) != 0;
                tile.water = (flags & Water) != 0;
                if (has_road) {
                    tile.road = Road{static_cast<std::uint8_t>(flags & RoadPiece),
                                     static_cast<std::uint8_t>((flags & RoadTurns) >> 8), (flags & RoadFlipped) != 0};
                }
                tree.tiles.push_back(tile);
            } else {
                const std::uint16_t known = level == 1 ? AlwaysTiles : 0;
                if ((flags & ~known) != 0 || texture != 0 || texture_flags != 0) {
                    throw FormatError("terrain quadtree: a node with flags that are not known");
                }
                if (level == 1) {
                    tree.always_tiles.push_back((flags & AlwaysTiles) != 0);
                }
            }
        }
    }
    return tree;
}

std::array<std::uint8_t, 4> TerrainQuadtree::Tile::ground_of_texture() const {
    std::array<std::uint8_t, 4> of_texture{};
    for (std::size_t corner = 0; corner < of_texture.size(); ++corner) {
        const std::size_t from = flipped ? corner + quarter_turns + 2 : 3 + quarter_turns - corner;
        of_texture[corner] = ground[from & 3];
    }
    return of_texture;
}

TerrainTextureIndex TerrainTextureIndex::parse(std::span<const std::byte> start_of_file) {
    ByteReader reader(start_of_file);
    const auto count = reader.read<std::uint32_t>();
    if (count > capacity) {
        throw FormatError("terrain textures: more textures than the index has room for");
    }
    TerrainTextureIndex index;
    index.textures.resize(count);
    for (auto& entry : index.textures) {
        entry.ground = read_ground(reader);
    }
    reader.seek(sizeof(std::uint32_t) + capacity * 4);
    for (auto& entry : index.textures) {
        entry.offset = reader.read<std::uint32_t>();
        if (entry.offset < size) {
            throw FormatError("terrain textures: a texture that starts inside the index");
        }
    }
    reader.seek(size);
    return index;
}

TerrainTexture TerrainTexture::parse(std::span<const std::byte> texture) {
    if (texture.size() != TerrainTextureIndex::texture_bytes) {
        throw FormatError("terrain textures: a texture of the wrong size");
    }
    ByteReader reader(texture);
    TerrainTexture result;
    result.pixels.resize(TerrainTextureIndex::texture_size * TerrainTextureIndex::texture_size);
    result.small_pixels.resize(TerrainTextureIndex::small_texture_size * TerrainTextureIndex::small_texture_size);
    for (auto* pixels : {&result.pixels, &result.small_pixels}) {
        for (auto& pixel : *pixels) {
            pixel = reader.read<std::uint16_t>();
        }
    }
    return result;
}

TerrainObjectIndex TerrainObjectIndex::parse(std::span<const std::byte> start_of_file) {
    ByteReader reader(start_of_file);
    TerrainObjectIndex index;
    for (auto& range : index.blocks) {
        range.offset = reader.read<std::uint32_t>();
    }
    for (auto& range : index.blocks) {
        range.count = reader.read<std::uint32_t>();
        if (range.count != 0 && range.offset < size) {
            throw FormatError("terrain objects: a block that starts inside the index");
        }
    }
    return index;
}

std::vector<TerrainObject> TerrainObject::parse(std::span<const std::byte> records) {
    if (records.size() % size != 0) {
        throw FormatError("terrain objects: part of a record");
    }
    ByteReader reader(records);
    std::vector<TerrainObject> objects;
    objects.reserve(records.size() / size);
    while (!reader.at_end()) {
        TerrainObject object;
        object.number = reader.read<std::int16_t>();
        const auto flags = reader.read<std::uint16_t>();
        object.position = read_vec3(reader);
        object.angles = read_vec3(reader);
        object.scale = reader.read<float>();
        if ((flags & ~(IsProp | IsSprite | Marked)) != 0 || (flags & (IsProp | IsSprite)) == 0) {
            throw FormatError("terrain objects: an object with flags that are not known");
        }
        // The game looks at the prop's flag first.
        object.kind = (flags & IsProp) != 0 ? Kind::Prop : Kind::Sprite;
        object.marked = (flags & Marked) != 0;
        objects.push_back(object);
    }
    return objects;
}

std::vector<TerrainPlacement> TerrainPlacement::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    const auto count = reader.read<std::uint32_t>();
    if (reader.remaining() != std::size_t{count} * placement_bytes) {
        throw FormatError("terrain placements: the file's size does not fit its count");
    }
    std::vector<TerrainPlacement> placements(count);
    for (auto& placement : placements) {
        const auto kind = reader.read<std::int32_t>();
        if (kind < 1 || kind > 3) {
            throw FormatError("terrain placements: a kind that is not known");
        }
        placement.kind = static_cast<Kind>(kind);
        // A handle the game fills in while the object exists.
        reader.read<std::int32_t>();
        placement.id = reader.read<std::int32_t>();
        placement.number = reader.read<std::int32_t>();
        placement.spawn_option = reader.read<std::uint16_t>();
        placement.flags = reader.read<std::uint16_t>();
        placement.spawn_flags = reader.read<std::int32_t>();
        placement.position = read_vec3(reader);
        placement.angles = read_vec3(reader);
        placement.saved_state = reader.read<std::int32_t>();
    }
    return placements;
}

} // namespace odl::formats
