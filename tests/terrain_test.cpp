#include "byte_builder.h"
#include "temporary_directory.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <vector>

using namespace odl::formats;

namespace {

constexpr std::size_t points = Terrain::points_per_side;

struct Shape {
    std::uint32_t blocks_x = 16;
    std::uint32_t blocks_z = 16;
    std::uint32_t cells = 128;
};

ByteBuilder grid_header(std::uint32_t first_block = 24, const Shape& shape = {}) {
    ByteBuilder header;
    header.u32(first_block).u32(shape.blocks_x).u32(shape.blocks_z).u32(shape.cells).f32(-512.5F).f32(4096.25F);
    return header;
}

// The height encodes the block and the grid coordinates of each point.
ByteBuilder grid_block(float base) {
    ByteBuilder block;
    for (std::size_t z = 0; z < points; ++z) {
        for (std::size_t x = 0; x < points; ++x) {
            block.f32(base + static_cast<float>(z * 1000 + x)).f32(base - 1.0F).u8(static_cast<std::uint8_t>(x + z)).u8(0);
        }
    }
    return block;
}

ByteBuilder quad_header(std::uint32_t nodes = 5461, const Shape& shape = {}) {
    ByteBuilder header;
    header.u32(20).u32(shape.blocks_x).u32(shape.blocks_z).u32(shape.cells).u32(nodes);
    return header;
}

struct TestNode {
    float roughness = 0;
    float highest = 0;
    std::array<std::uint8_t, 4> ground{};
    std::uint16_t texture = 0;
    std::uint16_t texture_flags = 0;
    std::uint16_t flags = 0;
};

// Every node's roughness is its index in the file.
std::vector<TestNode> quad_nodes() {
    std::vector<TestNode> nodes(TerrainQuadtree::node_count);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        nodes[i].roughness = static_cast<float>(i);
        nodes[i].highest = static_cast<float>(i) + 0.5F;
    }
    return nodes;
}

ByteBuilder quad_block(const std::vector<TestNode>& nodes) {
    ByteBuilder block;
    for (const auto& node : nodes) {
        block.f32(node.roughness).f32(node.highest);
        for (const auto ground : node.ground) {
            block.u8(ground);
        }
        block.u16(node.texture).u16(node.texture_flags).u16(node.flags).u16(0);
    }
    return block;
}

ByteBuilder texture_index(std::uint32_t count) {
    ByteBuilder index;
    index.u32(count);
    for (std::uint32_t i = 0; i < TerrainTextureIndex::capacity; ++i) {
        const auto base = static_cast<std::uint8_t>(i < count ? i * 4 : 0);
        index.u8(base).u8(static_cast<std::uint8_t>(base + 1)).u8(static_cast<std::uint8_t>(base + 2));
        index.u8(static_cast<std::uint8_t>(base + 3));
    }
    for (std::uint32_t i = 0; i < TerrainTextureIndex::capacity; ++i) {
        index.u32(i < count ? static_cast<std::uint32_t>(TerrainTextureIndex::size + i * TerrainTextureIndex::texture_bytes) : 0);
    }
    return index;
}

ByteBuilder texture(std::uint16_t first_pixel) {
    ByteBuilder bytes;
    for (std::size_t i = 0; i < TerrainTextureIndex::texture_size * TerrainTextureIndex::texture_size; ++i) {
        bytes.u16(static_cast<std::uint16_t>(first_pixel + i));
    }
    const std::size_t small_pixels = TerrainTextureIndex::small_texture_size * TerrainTextureIndex::small_texture_size;
    for (std::size_t i = 0; i < small_pixels; ++i) {
        bytes.u16(static_cast<std::uint16_t>(first_pixel + 7 * i));
    }
    return bytes;
}

ByteBuilder object_record(std::int16_t number, std::uint16_t flags, float x, float y, float z, float turn, float scale) {
    ByteBuilder record;
    record.i16(number).u16(flags).f32(x).f32(y).f32(z).f32(0).f32(turn).f32(0).f32(scale);
    return record;
}

ByteBuilder object_index(const std::vector<std::pair<std::uint32_t, std::uint32_t>>& first_blocks) {
    ByteBuilder index;
    for (std::size_t i = 0; i < Terrain::block_count; ++i) {
        index.u32(i < first_blocks.size() ? first_blocks[i].first : 0);
    }
    for (std::size_t i = 0; i < Terrain::block_count; ++i) {
        index.u32(i < first_blocks.size() ? first_blocks[i].second : 0);
    }
    return index;
}

ByteBuilder placement_record(std::int32_t kind, std::int32_t id, std::int32_t number, std::uint16_t option,
                             std::uint16_t flags, std::int32_t spawn_flags) {
    ByteBuilder record;
    record.i32(kind).i32(-1).i32(id).i32(number).u16(option).u16(flags).i32(spawn_flags);
    record.f32(1002434.5F).f32(-9902.5F).f32(1309644.75F).f32(0).f32(768).f32(0).i32(-1);
    return record;
}

} // namespace

TEST_CASE("terrain grid") {
    SUBCASE("the header tells where the blocks start and the range of the heights") {
        const auto header = TerrainGridHeader::parse(grid_header().bytes);
        CHECK(header.first_block == 24);
        CHECK(header.lowest == -512.5F);
        CHECK(header.highest == 4096.25F);
        CHECK(header.block_offset(0) == 24);
        CHECK(header.block_offset(3) == 24 + 3 * 129 * 129 * 10);
    }
    SUBCASE("refuses a header of another shape") {
        CHECK_THROWS_WITH_AS(TerrainGridHeader::parse(grid_header(24, {8, 16, 128}).bytes),
                             "terrain grid: not 16 x 16 blocks of 128 x 128 cells", FormatError);
        CHECK_THROWS_AS(TerrainGridHeader::parse(grid_header(24, {16, 15, 128}).bytes), FormatError);
        CHECK_THROWS_AS(TerrainGridHeader::parse(grid_header(24, {16, 16, 64}).bytes), FormatError);
        CHECK_THROWS_WITH_AS(TerrainGridHeader::parse(grid_header(20).bytes),
                             "terrain grid: blocks that start inside the header", FormatError);
        auto cut = grid_header().bytes;
        cut.pop_back();
        CHECK_THROWS_AS(TerrainGridHeader::parse(cut), FormatError);
    }
    SUBCASE("a block is rows of points along x") {
        const auto grid = TerrainGrid::parse(grid_block(500.0F).bytes);
        REQUIRE(grid.points.size() == points * points);
        CHECK(grid.at(0, 0) == TerrainGrid::Point{500.0F, 499.0F, 0});
        CHECK(grid.at(5, 0) == TerrainGrid::Point{505.0F, 499.0F, 5});
        CHECK(grid.at(5, 2) == TerrainGrid::Point{2505.0F, 499.0F, 7});
        CHECK(grid.at(128, 128).height == 500.0F + 128128.0F);
    }
    SUBCASE("refuses a block of the wrong size") {
        auto block = grid_block(0).bytes;
        block.pop_back();
        CHECK_THROWS_WITH_AS(TerrainGrid::parse(block), "terrain grid: a block of the wrong size", FormatError);
    }
}

TEST_CASE("terrain quadtree") {
    SUBCASE("the header tells where the blocks start") {
        const auto header = TerrainQuadHeader::parse(quad_header().bytes);
        CHECK(header.first_block == 20);
        CHECK(header.block_offset(2) == 20 + 2 * 5461 * 20);
        CHECK_THROWS_WITH_AS(TerrainQuadHeader::parse(quad_header(5460).bytes),
                             "terrain quadtree: not 5461 nodes to a block", FormatError);
        CHECK_THROWS_WITH_AS(TerrainQuadHeader::parse(quad_header(5461, {16, 16, 256}).bytes),
                             "terrain quadtree: not 16 x 16 blocks of 128 x 128 cells", FormatError);
    }
    SUBCASE("the levels follow each other from the tiles to the block, each in rows along x") {
        const auto tree = TerrainQuadtree::parse(quad_block(quad_nodes()).bytes);
        const std::array<std::size_t, 7> sizes{4096, 1024, 256, 64, 16, 4, 1};
        std::size_t first = 0;
        for (std::size_t level = 0; level < sizes.size(); ++level) {
            CAPTURE(level);
            REQUIRE(tree.levels[level].size() == sizes[level]);
            CHECK(tree.levels[level].front().roughness == static_cast<float>(first));
            first += sizes[level];
        }
        CHECK(tree.node(0, 3, 0).roughness == 3.0F);
        CHECK(tree.node(0, 3, 2).roughness == 131.0F);
        CHECK(tree.node(0, 3, 2).highest == 131.5F);
        CHECK(tree.node(1, 1, 1).roughness == 4096.0F + 33.0F);
        CHECK(tree.node(6, 0, 0).roughness == 5460.0F);
        CHECK(tree.tiles.size() == 4096);
        CHECK(tree.always_tiles.size() == 1024);
    }
    SUBCASE("a tile has its ground, its texture, water and a piece of road") {
        auto nodes = quad_nodes();
        nodes[64 * 2 + 3] = {1, 2, {9, 10, 11, 12}, 300, 0x4002, 0x1000};
        nodes[5] = {1, 2, {4, 4, 4, 4}, 7, 3, 0x8000 | 0x2000 | 0x0100 | 13};
        nodes[6] = {1, 2, {4, 4, 4, 4}, 7, 0, 0x8000 | 0x1000 | 0x0300};
        nodes[4096 + 32 + 1].flags = 0x4000;
        const auto tree = TerrainQuadtree::parse(quad_block(nodes).bytes);

        const auto& tile = tree.tile(3, 2);
        CHECK(tile.ground == std::array<std::uint8_t, 4>{9, 10, 11, 12});
        CHECK(tile.texture == 300);
        CHECK(tile.quarter_turns == 2);
        CHECK(tile.flipped);
        CHECK(tile.water);
        CHECK(!tile.road);

        CHECK(tree.tile(5, 0).quarter_turns == 3);
        CHECK(!tree.tile(5, 0).flipped);
        CHECK(!tree.tile(5, 0).water);
        CHECK(tree.tile(5, 0).road == TerrainQuadtree::Road{13, 1, true});
        CHECK(tree.tile(6, 0).road == TerrainQuadtree::Road{0, 3, false});
        CHECK(tree.tile(6, 0).water);
        CHECK(tree.tile(0, 0) == TerrainQuadtree::Tile{});

        CHECK(tree.always_tiles[32 + 1]);
        CHECK(!tree.always_tiles[32]);
    }
    SUBCASE("says which corner of its texture each ground of a tile lies at") {
        // Unrotated, the texture's top is the tile's higher z.
        TerrainQuadtree::Tile tile;
        tile.ground = {1, 2, 3, 4};
        const auto with = [&tile](std::uint8_t turns, bool flipped) {
            tile.quarter_turns = turns;
            tile.flipped = flipped;
            return tile.ground_of_texture();
        };
        using Ground = std::array<std::uint8_t, 4>;
        CHECK(with(0, false) == Ground{4, 3, 2, 1});
        CHECK(with(1, false) == Ground{1, 4, 3, 2});
        CHECK(with(2, false) == Ground{2, 1, 4, 3});
        CHECK(with(3, false) == Ground{3, 2, 1, 4});
        CHECK(with(0, true) == Ground{3, 4, 1, 2});
        CHECK(with(1, true) == Ground{4, 1, 2, 3});
        CHECK(with(2, true) == Ground{1, 2, 3, 4});
        CHECK(with(3, true) == Ground{2, 3, 4, 1});
    }
    SUBCASE("refuses flags it does not know and blocks of the wrong size") {
        const auto refuses = [](std::size_t node, auto&& change, const char* message) {
            auto nodes = quad_nodes();
            change(nodes[node]);
            CHECK_THROWS_WITH_AS(TerrainQuadtree::parse(quad_block(nodes).bytes), message, FormatError);
        };
        const char* tile = "terrain quadtree: a tile with flags that are not known";
        const char* node = "terrain quadtree: a node with flags that are not known";
        refuses(0, [](TestNode& n) { n.flags = 0x0800; }, tile);
        refuses(0, [](TestNode& n) { n.flags = 0x4000; }, tile);
        refuses(0, [](TestNode& n) { n.flags = 0x0005; }, tile);
        refuses(0, [](TestNode& n) { n.flags = 0x2000; }, tile);
        refuses(0, [](TestNode& n) { n.flags = 0x8000 | 14; }, tile);
        refuses(0, [](TestNode& n) { n.texture_flags = 0x0004; }, tile);
        refuses(4096, [](TestNode& n) { n.flags = 0x1000; }, node);
        refuses(4096, [](TestNode& n) { n.texture = 1; }, node);
        refuses(5120, [](TestNode& n) { n.flags = 0x4000; }, node);

        auto block = quad_block(quad_nodes()).bytes;
        block.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(TerrainQuadtree::parse(block), "terrain quadtree: a block of the wrong size", FormatError);
    }
}

TEST_CASE("terrain textures") {
    SUBCASE("the index gives the grounds and the file offset of each texture") {
        const auto index = TerrainTextureIndex::parse(texture_index(3).bytes);
        REQUIRE(index.textures.size() == 3);
        CHECK(index.textures[0].ground == std::array<std::uint8_t, 4>{0, 1, 2, 3});
        CHECK(index.textures[2].ground == std::array<std::uint8_t, 4>{8, 9, 10, 11});
        CHECK(index.textures[0].offset == 0x5004);
        CHECK(index.textures[2].offset == 0x5004 + 2 * 163840);
    }
    SUBCASE("refuses an index that makes no sense") {
        CHECK_THROWS_WITH_AS(TerrainTextureIndex::parse(texture_index(2561).bytes),
                             "terrain textures: more textures than the index has room for", FormatError);
        auto inside = texture_index(2);
        inside.bytes[4 + 2560 * 4 + 4] = std::byte{0};
        inside.bytes[4 + 2560 * 4 + 5] = std::byte{0};
        inside.bytes[4 + 2560 * 4 + 6] = std::byte{0};
        CHECK_THROWS_WITH_AS(TerrainTextureIndex::parse(inside.bytes),
                             "terrain textures: a texture that starts inside the index", FormatError);
        auto cut = texture_index(2).bytes;
        cut.pop_back();
        CHECK_THROWS_AS(TerrainTextureIndex::parse(cut), FormatError);
    }
    SUBCASE("a texture is an image and its mip level at half the size") {
        const auto parsed = TerrainTexture::parse(texture(100).bytes);
        REQUIRE(parsed.pixels.size() == 65536);
        REQUIRE(parsed.small_pixels.size() == 16384);
        CHECK(parsed.pixels[0] == 100);
        CHECK(parsed.pixels[256] == 356);
        CHECK(parsed.small_pixels[0] == 100);
        CHECK(parsed.small_pixels[2] == 114);
        auto cut = texture(0).bytes;
        cut.pop_back();
        CHECK_THROWS_WITH_AS(TerrainTexture::parse(cut), "terrain textures: a texture of the wrong size", FormatError);
    }
}

TEST_CASE("terrain objects") {
    SUBCASE("the index gives the records of each block") {
        const auto index = TerrainObjectIndex::parse(object_index({{0x800, 2}, {0x840, 0}, {0x840, 5}}).bytes);
        CHECK(index.blocks[0].offset == 0x800);
        CHECK(index.blocks[0].count == 2);
        CHECK(index.blocks[2].offset == 0x840);
        CHECK(index.blocks[2].count == 5);
        CHECK(index.blocks[255].count == 0);
        CHECK_THROWS_WITH_AS(TerrainObjectIndex::parse(object_index({{0x7FF, 1}}).bytes),
                             "terrain objects: a block that starts inside the index", FormatError);
    }
    SUBCASE("a record is a prop or a sprite") {
        ByteBuilder records;
        records.append(object_record(17, 1, 470016.0F, 0.0F, 1024.0F, 372.0F, 1.16F));
        records.append(object_record(6, 2, 508672.0F, 0.0F, 94976.0F, 0.0F, 0.75F));
        records.append(object_record(507, 5, 58368.0F, 48437.5F, 15360.0F, 1013.0F, 1.0F));
        const auto objects = TerrainObject::parse(records.bytes);
        REQUIRE(objects.size() == 3);
        CHECK(objects[0] == TerrainObject{TerrainObject::Kind::Prop, 17, {470016.0F, 0.0F, 1024.0F}, {0, 372.0F, 0}, 1.16F, false});
        CHECK(objects[1] == TerrainObject{TerrainObject::Kind::Sprite, 6, {508672.0F, 0.0F, 94976.0F}, {}, 0.75F, false});
        CHECK(objects[2].kind == TerrainObject::Kind::Prop);
        CHECK(objects[2].number == 507);
        CHECK(objects[2].position.y == 48437.5F);
        CHECK(objects[2].marked);
        CHECK(TerrainObject::parse({}).empty());
    }
    SUBCASE("refuses flags it does not know and part of a record") {
        const char* unknown = "terrain objects: an object with flags that are not known";
        CHECK_THROWS_WITH_AS(TerrainObject::parse(object_record(1, 0, 0, 0, 0, 0, 1).bytes), unknown, FormatError);
        CHECK_THROWS_WITH_AS(TerrainObject::parse(object_record(1, 4, 0, 0, 0, 0, 1).bytes), unknown, FormatError);
        CHECK_THROWS_WITH_AS(TerrainObject::parse(object_record(1, 9, 0, 0, 0, 0, 1).bytes), unknown, FormatError);
        auto cut = object_record(1, 1, 0, 0, 0, 0, 1).bytes;
        cut.pop_back();
        CHECK_THROWS_WITH_AS(TerrainObject::parse(cut), "terrain objects: part of a record", FormatError);
    }
}

TEST_CASE("terrain placements") {
    ByteBuilder file;
    file.u32(3);
    file.append(placement_record(1, 1, 197, 0, 0x01, 0));
    file.append(placement_record(2, 2, 212, 0, 0x11, 0));
    file.append(placement_record(3, 3, 818, 2, 0x21, 9));

    SUBCASE("lists the props, items and monsters with their numbers") {
        const auto placements = TerrainPlacement::parse(file.bytes);
        REQUIRE(placements.size() == 3);
        CHECK(placements[0].kind == TerrainPlacement::Kind::Prop);
        CHECK(placements[0].id == 1);
        CHECK(placements[0].number == 197);
        CHECK(placements[0].flags == TerrainPlacement::Present);
        CHECK(placements[0].position == Vec3{1002434.5F, -9902.5F, 1309644.75F});
        CHECK(placements[0].angles == Vec3{0, 768.0F, 0});
        CHECK(placements[0].saved_state == -1);
        CHECK(placements[1].kind == TerrainPlacement::Kind::Item);
        CHECK((placements[1].flags & TerrainPlacement::Gone) != 0);
        CHECK(placements[2].kind == TerrainPlacement::Kind::Monster);
        CHECK(placements[2].number == 818);
        CHECK(placements[2].spawn_option == 2);
        CHECK(placements[2].spawn_flags == 9);
        CHECK(placements[2].flags == 0x21);
    }
    SUBCASE("refuses a size that does not fit the count and kinds it does not know") {
        auto longer = file;
        longer.u8(0);
        CHECK_THROWS_WITH_AS(TerrainPlacement::parse(longer.bytes),
                             "terrain placements: the file's size does not fit its count", FormatError);
        ByteBuilder unknown;
        unknown.u32(1).append(placement_record(4, 1, 1, 0, 1, 0));
        CHECK_THROWS_WITH_AS(TerrainPlacement::parse(unknown.bytes), "terrain placements: a kind that is not known",
                             FormatError);
        CHECK(TerrainPlacement::parse(ByteBuilder().u32(0).bytes).empty());
    }
}

TEST_CASE("terrain files are read a block at a time") {
    namespace fs = std::filesystem;
    const TemporaryDirectory game;
    const auto spoke = game.path / "Spoke0";
    fs::create_directories(spoke);

    ByteBuilder grid = grid_header();
    grid.append(grid_block(0)).append(grid_block(1.0e6F));
    write_file(spoke / "terrdata.grd", grid.bytes);

    auto nodes = quad_nodes();
    ByteBuilder quad = quad_header();
    quad.append(quad_block(nodes));
    nodes[0].texture = 1;
    quad.append(quad_block(nodes));
    write_file(spoke / "TERRDATA.QAD", quad.bytes);

    ByteBuilder textures = texture_index(2);
    textures.append(texture(0)).append(texture(5000));
    write_file(spoke / "TERRDATA.TEX", textures.bytes);

    ByteBuilder objects = object_index({{0x800, 1}, {0x820, 0}, {0x820, 2}});
    objects.append(object_record(17, 1, 1, 2, 3, 4, 5));
    objects.append(object_record(6, 2, 6, 0, 7, 0, 1)).append(object_record(8, 2, 8, 0, 9, 0, 1));
    write_file(spoke / "TERRDATA.OBJ", objects.bytes);

    ByteBuilder placements;
    placements.u32(1).append(placement_record(1, 1, 197, 0, 1, 0));
    write_file(spoke / "TERRDATA.LST", placements.bytes);

    SUBCASE("finds the folder of the overworld in the game's folder or in its Spoke0") {
        CHECK(TerrainFiles::find(game.path) == spoke);
        CHECK(TerrainFiles::find(spoke) == spoke);
        const TemporaryDirectory empty;
        CHECK(!TerrainFiles::find(empty.path));
    }
    SUBCASE("reads the headers up front and each block on demand") {
        const TerrainFiles files(spoke);
        CHECK(files.grid_header().highest == 4096.25F);
        CHECK(files.textures().textures.size() == 2);
        CHECK(files.grid(0).at(2, 1).height == 1002.0F);
        CHECK(files.grid(1).at(2, 1).height == 1.0e6F + 1002.0F);
        CHECK(files.quadtree(0).tile(0, 0).texture == 0);
        CHECK(files.quadtree(1).tile(0, 0).texture == 1);
        CHECK(files.texture(1).pixels[1] == 5001);
        CHECK(files.objects(0).size() == 1);
        CHECK(files.objects(1).empty());
        REQUIRE(files.objects(2).size() == 2);
        CHECK(files.objects(2)[1].number == 8);
        CHECK(files.placements().size() == 1);
    }
    SUBCASE("says what it cannot read") {
        const TerrainFiles files(spoke);
        CHECK_THROWS_AS(files.grid(2), std::runtime_error);
        CHECK_THROWS_WITH_AS(files.grid(256), "terrain: no such block", FormatError);
        CHECK_THROWS_WITH_AS(files.quadtree(256), "terrain: no such block", FormatError);
        CHECK_THROWS_WITH_AS(files.objects(256), "terrain: no such block", FormatError);
        CHECK_THROWS_WITH_AS(files.texture(2), "terrain textures: no such texture", FormatError);
        fs::remove(spoke / "TERRDATA.LST");
        CHECK_THROWS_AS(TerrainFiles{spoke}, std::runtime_error);
    }
    SUBCASE("a byte range of a file") {
        const auto part = read_file_part(spoke / "terrdata.grd", 4, 8);
        REQUIRE(part.size() == 8);
        CHECK(part[0] == std::byte{16});
        CHECK(part[4] == std::byte{16});
        CHECK(read_file_part(spoke / "terrdata.grd", grid.bytes.size(), 0).empty());
        CHECK_THROWS_AS(read_file_part(spoke / "terrdata.grd", grid.bytes.size() - 4, 8), std::runtime_error);
        CHECK_THROWS_AS(read_file_part(spoke / "terrdata.grd", grid.bytes.size() + 1, 0), std::runtime_error);
        CHECK_THROWS_AS(read_file_part(spoke / "missing", 0, 1), std::runtime_error);
    }
    SUBCASE("an index that points past the end of its file is an error, however large the count") {
        ByteBuilder endless = object_index({{0x800, 0xFFFFFFFF}});
        write_file(spoke / "TERRDATA.OBJ", endless.bytes);
        CHECK_THROWS_AS(TerrainFiles(spoke).objects(0), std::runtime_error);
    }
}
