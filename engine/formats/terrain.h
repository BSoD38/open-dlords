#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace odl::formats {

// The overworld: a square grid of blocks, each a square grid of cells. Block b lies at column
// b % 16 along x and row b / 16 along z. Every TERRDATA file keeps its data by block, so that
// one block can be read without the others.
struct Terrain {
    static constexpr std::size_t blocks_per_side = 16;
    static constexpr std::size_t block_count = blocks_per_side * blocks_per_side;
    static constexpr std::size_t cells_per_block = 128;
    static constexpr std::size_t points_per_side = cells_per_block + 1;
    static constexpr float cell_size = 1024.0F; // world units
    static constexpr float block_size = cell_size * cells_per_block;
    static constexpr float angle_units_per_turn = 1024.0F;
};

// TERRDATA.GRD: the heightmap, the height of the ground at every corner of a cell.
struct TerrainGridHeader {
    static constexpr std::size_t size = 24;
    static constexpr std::size_t block_bytes = Terrain::points_per_side * Terrain::points_per_side * 10;

    std::uint32_t first_block = 0; // offset of block 0
    float min_height = 0;
    float max_height = 0;

    static TerrainGridHeader parse(std::span<const std::byte> start_of_file);

    std::size_t block_offset(std::size_t block) const { return first_block + block * block_bytes; }
};

struct TerrainGrid {
    struct Point {
        float height = 0;
        // Height of the water surface, which the game draws over tiles marked as water.
        float water_height = 0;
        std::uint8_t shade = 0;

        bool operator==(const Point&) const = default;
    };

    // Rows of 129 points along x, 129 rows along z. The last row and column are the first
    // of the next block.
    std::vector<Point> points;

    static TerrainGrid parse(std::span<const std::byte> block);

    const Point& at(std::size_t x, std::size_t z) const { return points[z * Terrain::points_per_side + x]; }
};

// TERRDATA.QAD: over each block a quadtree, whose leaf nodes are the tiles of 2 x 2 cells
// that carry the ground's texture.
struct TerrainQuadHeader {
    static constexpr std::size_t size = 20;

    std::uint32_t first_block = 0;

    static TerrainQuadHeader parse(std::span<const std::byte> start_of_file);

    std::size_t block_offset(std::size_t block) const;
};

struct TerrainQuadtree {
    static constexpr std::size_t level_count = 7;
    static constexpr std::size_t tiles_per_side = Terrain::cells_per_block / 2;
    static constexpr std::size_t node_count = 5461;
    static constexpr std::size_t block_bytes = node_count * 20;
    static constexpr std::uint8_t road_pieces = 14;

    struct Node {
        // The larger this value, the farther from the camera the game still draws the node's four children.
        float roughness = 0;
        // The highest ground among the node's corners, edge midpoints and centre.
        float max_height = 0;

        bool operator==(const Node&) const = default;
    };

    // A frame of roadway/roadway.al8 drawn over the tile.
    struct Road {
        std::uint8_t piece = 0;
        std::uint8_t quarter_turns = 0;
        bool flipped = false;

        bool operator==(const Road&) const = default;
    };

    struct Tile {
        // The ground at the corners (x, z + 2), (x + 2, z + 2), (x + 2, z) and (x, z).
        // Neighbouring tiles agree on the kind of ground at a corner, not on its number.
        std::array<std::uint8_t, 4> ground{};
        std::uint16_t texture = 0; // into TERRDATA.TEX
        std::uint8_t quarter_turns = 0;    // 90-degree rotations of the texture
        bool flipped = false;
        bool water = false;
        std::optional<Road> road;

        // The ground numbers that the texture's own corners have to hold for this tile, in
        // the order TerrainTextureIndex keeps them.
        std::array<std::uint8_t, 4> ground_of_texture() const;

        bool operator==(const Tile&) const = default;
    };

    // levels[0] holds the tiles' nodes, levels[6] the root node that spans the block. Each
    // is rows along x.
    std::array<std::vector<Node>, level_count> levels;
    std::vector<Tile> tiles;
    // One flag per node of level 1. The game draws a flagged node as its four tiles at any distance.
    std::vector<bool> forced_tile_nodes;

    static TerrainQuadtree parse(std::span<const std::byte> block);

    static constexpr std::size_t nodes_per_side(std::size_t level) { return tiles_per_side >> level; }
    const Node& node(std::size_t level, std::size_t x, std::size_t z) const {
        return levels[level][z * nodes_per_side(level) + x];
    }
    const Tile& tile(std::size_t x, std::size_t z) const { return tiles[z * tiles_per_side + x]; }
};

// TERRDATA.TEX: a texture for each combination of four ground types that a tile shows.
struct TerrainTextureIndex {
    static constexpr std::size_t size = 0x5004;
    static constexpr std::size_t capacity = 2560;
    static constexpr std::size_t texture_size = 256;
    static constexpr std::size_t small_texture_size = 128;
    static constexpr std::size_t texture_bytes =
        (texture_size * texture_size + small_texture_size * small_texture_size) * 2;

    struct Entry {
        // The ground at the texture's bottom left, bottom right, top right and top left.
        std::array<std::uint8_t, 4> ground{};
        std::uint32_t offset = 0;
    };

    std::vector<Entry> textures;

    static TerrainTextureIndex parse(std::span<const std::byte> start_of_file);
};

struct TerrainTexture {
    std::vector<std::uint16_t> pixels;       // RGB565, 256 x 256, rows top to bottom
    std::vector<std::uint16_t> small_pixels; // the same texture at 128 x 128

    static TerrainTexture parse(std::span<const std::byte> texture);
};

// TERRDATA.OBJ: the trees, rocks and plants of each block.
struct TerrainObjectIndex {
    static constexpr std::size_t size = 0x800;

    struct Range {
        std::uint32_t offset = 0;
        std::uint32_t count = 0;
    };

    std::array<Range, Terrain::block_count> blocks{};

    static TerrainObjectIndex parse(std::span<const std::byte> start_of_file);
};

struct TerrainObject {
    static constexpr std::size_t size = 32;

    enum class Kind {
        Prop,   // number is a D6PROP.DAT record
        Sprite, // number is one of the executable's sprite kinds
    };

    Kind kind = Kind::Prop;
    std::int16_t number = 0;
    // In world units. A height of 0 stands for the ground at that position.
    Vec3 position;
    Vec3 angles;
    float scale = 1;
    // The flag 0x04 of the record, which the game does not read.
    bool marked = false;

    static std::vector<TerrainObject> parse(std::span<const std::byte> records);

    bool operator==(const TerrainObject&) const = default;
};

// TERRDATA.LST: the props, items and monsters placed on the overworld by hand.
struct TerrainPlacement {
    enum class Kind : std::int32_t { Prop = 1, Item = 2, Monster = 3 };

    enum Flag : std::uint16_t {
        Present = 0x01,
        Gone = 0x10,
    };

    Kind kind = Kind::Prop;
    // Counted from 1. The game keeps a handle for each placement under this number.
    std::int32_t id = 0;
    std::int32_t number = 0; // a D6PROP.DAT record, an item or a D6MONS.DAT record
    // The game creates the object only when `Present` is set and `Gone` is not. The bits 0x02, 0x04, 0x08 and 0x20
    // each set a flag of a monster.
    std::uint16_t flags = 0;
    // Passed to the game's routine that spawns a monster.
    std::uint16_t spawn_option = 0;
    std::int32_t spawn_flags = 0;
    Vec3 position; // in world units
    Vec3 angles;
    // Where a saved game records the object's state, or -1.
    std::int32_t saved_state = -1;

    static std::vector<TerrainPlacement> parse(std::span<const std::byte> file);

    bool operator==(const TerrainPlacement&) const = default;
};

} // namespace odl::formats
