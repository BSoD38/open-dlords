#include "byte_builder.h"
#include "temporary_directory.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/rgb565.h"

#include <doctest/doctest.h>

#include <array>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

using namespace odl::formats;

namespace {

constexpr std::size_t lump_count = 15;
constexpr std::size_t header_size = 4 + lump_count * 8;

enum Lump { Entities, Planes, Textures, Vertices, Visibility, Nodes, TextureInfos, Faces, EdgeTags, ClipNodes, Leaves, MarkSurfaces, Edges, SurfaceEdges, Models };

struct BspFile {
    std::uint32_t version = LevelBsp::format_version;
    std::array<ByteBuilder, lump_count> lumps;

    std::vector<std::byte> bytes() const {
        ByteBuilder file;
        file.u32(version);
        std::size_t offset = header_size;
        for (const auto& lump : lumps) {
            file.u32(static_cast<std::uint32_t>(offset)).u32(static_cast<std::uint32_t>(lump.bytes.size()));
            offset += lump.bytes.size();
        }
        for (const auto& lump : lumps) {
            file.append(lump);
        }
        return file.bytes;
    }
};

// One quad in the z = 0 plane between a solid leaf and an open one.
BspFile quad_level() {
    BspFile file;
    file.lumps[Entities].c_string("{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"light\"\n\"origin\" \"1 2 3\"\n}\n");
    file.lumps[Planes].f32(0).f32(0).f32(1).f32(0).i32(2);
    for (const auto& [x, y] : {std::pair{0.F, 0.F}, {64.F, 0.F}, {64.F, 64.F}, {0.F, 64.F}}) {
        file.lumps[Vertices].f32(x).f32(y).f32(0);
    }
    file.lumps[Visibility].u8(0x01);
    file.lumps[Nodes].i32(0).i32(-1).i32(-2).i16(0).i16(0).i16(-8).i16(64).i16(64).i16(8).u32(0).u32(1);
    file.lumps[TextureInfos].f32(0.5F).f32(0).f32(0).f32(4).f32(0).f32(-0.5F).f32(0).f32(8).f32(10).f32(20).f32(0).i32(0x8003).u32(0);
    file.lumps[Faces].u32(0).u16(1).u32(0).u32(4).u32(0).fill(4, 0xFF).i32(-1);
    file.lumps[EdgeTags].u16(0).u16(4).u16(0).u16(7);
    file.lumps[ClipNodes].i32(0).i32(LevelBsp::ClipNode::empty).i32(LevelBsp::ClipNode::solid);
    file.lumps[Leaves].i32(-2).i32(-1).fill(12, 0).u32(0).u32(0).fill(4, 0);
    file.lumps[Leaves].i32(-1).i32(0).i16(0).i16(0).i16(0).i16(64).i16(64).i16(8).u32(0).u32(1).u8(3).fill(3, 0xFF);
    file.lumps[MarkSurfaces].u32(0);
    file.lumps[Edges].u32(0).u32(0).u32(0).u32(1).u32(1).u32(2).u32(3).u32(2).u32(3).u32(0);
    file.lumps[SurfaceEdges].i32(1).i32(2).i32(-3).i32(4);
    file.lumps[Models].f32(0).f32(0).f32(-8).f32(64).f32(64).f32(8).f32(1).f32(2).f32(3).i32(0).i32(0).i32(0).i32(0).i32(1).u32(0).u32(1).u32(
        LevelBsp::Model::SlidingDoor);
    return file;
}

ByteBuilder texture_record(std::string_view stem, std::string_view extension, std::uint32_t width, std::uint32_t height) {
    ByteBuilder record;
    record.c_string(stem).c_string(extension).text("stale").pad_to(80).u32(width).u32(height);
    return record;
}

ByteBuilder lightmap_record(std::int32_t s_min, std::int32_t t_min, std::int32_t width, std::int32_t height, std::uint32_t count,
                            std::int32_t byte_offset) {
    ByteBuilder record;
    record.i32(s_min).i32(t_min).i32(width).i32(height).u32(count).i32(byte_offset);
    return record;
}

ByteBuilder sample_file(std::initializer_list<std::uint16_t> samples) {
    ByteBuilder file;
    file.u32(static_cast<std::uint32_t>(samples.size() * 2));
    for (const auto sample : samples) {
        file.u16(sample);
    }
    return file;
}

ByteBuilder waypoint(float x, std::array<std::int16_t, 6> links, std::uint16_t flags, std::uint16_t id) {
    ByteBuilder record;
    record.f32(x).f32(2).f32(3).u32(0);
    for (const auto link : links) {
        record.i16(link);
    }
    record.u16(flags).u16(id);
    return record;
}

ByteBuilder navigation_file(std::int32_t magic, std::uint32_t next_id, std::uint32_t count, std::initializer_list<ByteBuilder> nodes) {
    ByteBuilder file;
    file.i32(magic).u32(next_id).u32(count);
    for (const auto& node : nodes) {
        file.append(node);
    }
    return file;
}

ByteBuilder object_record(std::string_view name, std::array<std::uint8_t, 4> options) {
    ByteBuilder record;
    record.text(name).f32(1).f32(2).f32(3).f32(0).f32(256).f32(-64).u32(0);
    for (const auto option : options) {
        record.u8(option);
    }
    record.pad_to(64);
    return record;
}

ByteBuilder object_file(std::uint32_t count, std::initializer_list<ByteBuilder> records) {
    ByteBuilder file;
    file.u32(count).pad_to(64);
    for (const auto& record : records) {
        file.append(record);
    }
    return file;
}

} // namespace

TEST_CASE("LevelBsp") {
    SUBCASE("reads every lump") {
        const auto bsp = LevelBsp::parse(quad_level().bytes());

        REQUIRE(bsp.entities.size() == 2);
        CHECK(bsp.entities[0].find("classname") == "worldspawn");
        CHECK(bsp.entities[1].find("origin") == "1 2 3");
        CHECK_FALSE(bsp.entities[1].find("model").has_value());

        REQUIRE(bsp.planes.size() == 1);
        CHECK(bsp.planes[0].normal == Vec3{0, 0, 1});
        CHECK(bsp.planes[0].type == 2);

        REQUIRE(bsp.nodes.size() == 1);
        CHECK(bsp.nodes[0].children == std::array<std::int32_t, 2>{-1, -2});
        CHECK(bsp.nodes[0].mins == std::array<std::int16_t, 3>{0, 0, -8});
        CHECK(bsp.nodes[0].maxs == std::array<std::int16_t, 3>{64, 64, 8});
        CHECK(bsp.nodes[0].face_count == 1);

        REQUIRE(bsp.texture_infos.size() == 1);
        const auto& info = bsp.texture_infos[0];
        CHECK(info.s_axis == std::array<float, 4>{0.5F, 0, 0, 4});
        CHECK(info.t_axis == std::array<float, 4>{0, -0.5F, 0, 8});
        CHECK(info.anchor == Vec3{10, 20, 0});
        CHECK(info.has_texture());
        CHECK(info.texture_index() == 3);
        CHECK(info.texture_flags() == 0x8000);

        REQUIRE(bsp.faces.size() == 1);
        CHECK(bsp.faces[0].side == 1);
        CHECK(bsp.faces[0].edge_count == 4);
        CHECK(bsp.faces[0].styles == std::array<std::uint8_t, 4>{255, 255, 255, 255});
        CHECK(bsp.faces[0].light_offset == -1);

        CHECK(bsp.surface_edge_tags == std::vector<std::uint16_t>{0, 4, 0, 7});
        REQUIRE(bsp.clip_nodes.size() == 1);
        CHECK(bsp.clip_nodes[0].children == std::array<std::int32_t, 2>{-1, -2});

        REQUIRE(bsp.leaves.size() == 2);
        CHECK(bsp.leaves[0].visibility_offset == LevelBsp::Leaf::no_visibility);
        CHECK(bsp.leaves[1].contents == -1);
        CHECK(bsp.leaves[1].maxs == std::array<std::int16_t, 3>{64, 64, 8});
        CHECK(bsp.leaves[1].mark_surface_count == 1);
        CHECK(bsp.leaves[1].ambient == std::array<std::uint8_t, 4>{3, 255, 255, 255});
        CHECK(bsp.mark_surfaces == std::vector<std::uint32_t>{0});

        REQUIRE(bsp.models.size() == 1);
        CHECK(bsp.models[0].maxs == Vec3{64, 64, 8});
        CHECK(bsp.models[0].origin == Vec3{1, 2, 3});
        CHECK(bsp.models[0].visible_leaf_count == 1);
        CHECK(bsp.models[0].kind == LevelBsp::Model::SlidingDoor);
    }
    SUBCASE("a texture info without a texture") {
        LevelBsp::TextureInfo info;
        CHECK_FALSE(info.has_texture());
    }
    SUBCASE("walks a face's edges, taking a negative one from its far end") {
        const auto bsp = LevelBsp::parse(quad_level().bytes());
        CHECK(bsp.face_vertices(bsp.faces[0]) == std::vector<Vec3>{{0, 0, 0}, {64, 0, 0}, {64, 64, 0}, {0, 64, 0}});
    }
    SUBCASE("rejects another version") {
        auto file = quad_level();
        file.version = 29;
        CHECK_THROWS_AS(LevelBsp::parse(file.bytes()), FormatError);
    }
    SUBCASE("rejects a lump outside the file") {
        auto bytes = quad_level().bytes();
        bytes.pop_back();
        CHECK_THROWS_AS(LevelBsp::parse(bytes), FormatError);
    }
    SUBCASE("rejects a lump ending inside a record") {
        auto file = quad_level();
        file.lumps[Vertices].u8(0);
        CHECK_THROWS_AS(LevelBsp::parse(file.bytes()), FormatError);
    }
    SUBCASE("rejects references outside their lump") {
        auto face_edges = quad_level();
        face_edges.lumps[SurfaceEdges].bytes.resize(12);
        face_edges.lumps[EdgeTags].bytes.resize(6);
        CHECK_THROWS_AS(LevelBsp::parse(face_edges.bytes()), FormatError);

        auto edge = quad_level();
        edge.lumps[SurfaceEdges].i32(-5);
        CHECK_THROWS_AS(LevelBsp::parse(edge.bytes()), FormatError);

        auto vertex = quad_level();
        vertex.lumps[Edges].u32(0).u32(4);
        CHECK_THROWS_AS(LevelBsp::parse(vertex.bytes()), FormatError);

        auto node_child = quad_level();
        node_child.lumps[Nodes].i32(0).i32(2).i32(-1).fill(20, 0);
        CHECK_THROWS_AS(LevelBsp::parse(node_child.bytes()), FormatError);

        auto leaf_child = quad_level();
        leaf_child.lumps[Nodes].i32(0).i32(-3).i32(-1).fill(20, 0);
        CHECK_THROWS_AS(LevelBsp::parse(leaf_child.bytes()), FormatError);

        auto marked = quad_level();
        marked.lumps[MarkSurfaces].u32(1);
        CHECK_THROWS_AS(LevelBsp::parse(marked.bytes()), FormatError);

        auto visibility = quad_level();
        visibility.lumps[Leaves].i32(-1).i32(1).fill(24, 0);
        CHECK_THROWS_AS(LevelBsp::parse(visibility.bytes()), FormatError);

        auto plane_type = quad_level();
        plane_type.lumps[Planes].f32(1).f32(0).f32(0).f32(0).i32(6);
        CHECK_THROWS_AS(LevelBsp::parse(plane_type.bytes()), FormatError);
    }
    SUBCASE("rejects nodes that do not form a tree") {
        // Each node is a plane, two children and, in the drawn tree, 20 bytes more.
        const auto parses = [](Lump lump, std::initializer_list<std::array<std::int32_t, 2>> nodes) {
            auto file = quad_level();
            file.lumps[lump] = {};
            for (const auto& children : nodes) {
                file.lumps[lump].i32(0).i32(children[0]).i32(children[1]).fill(lump == Nodes ? 20 : 0, 0);
            }
            try {
                LevelBsp::parse(file.bytes());
                return true;
            } catch (const FormatError&) {
                return false;
            }
        };
        for (const auto lump : {Nodes, ClipNodes}) {
            CAPTURE(lump);
            CHECK(parses(lump, {{1, 2}, {-1, -2}, {-1, -2}}));
            CHECK_FALSE(parses(lump, {{0, -1}}));
            CHECK_FALSE(parses(lump, {{1, -1}, {0, -1}}));
            CHECK_FALSE(parses(lump, {{1, 1}, {-1, -2}}));
            CHECK_FALSE(parses(lump, {{1, 2}, {2, -1}, {-1, -2}}));
        }
    }
    SUBCASE("rejects malformed entity text") {
        CHECK_THROWS_AS(LevelBsp::parse_entities("{ \"classname\" \"light\""), FormatError);
        CHECK_THROWS_AS(LevelBsp::parse_entities("{ \"classname\" }"), FormatError);
        CHECK_THROWS_AS(LevelBsp::parse_entities("\"classname\" \"light\""), FormatError);
        CHECK_THROWS_AS(LevelBsp::parse_entities("{ \"classname\" \"light }"), FormatError);
        CHECK(LevelBsp::parse_entities(" \n").empty());
    }
}

TEST_CASE("LevelBsp visibility") {
    LevelBsp bsp;
    bsp.leaves.resize(20);
    bsp.models.emplace_back().visible_leaf_count = 19;
    // Leaves 1 and 3, one skipped byte for leaves 9 to 16, then leaf 18.
    bsp.visibility = ByteBuilder().u8(0xEE).u8(0x05).u8(0x00).u8(0x01).u8(0x02).u8(0x00).bytes;
    bsp.leaves[4].visibility_offset = 1;
    bsp.leaves[5].visibility_offset = 5;

    SUBCASE("expands the run-length coded bits of a leaf") {
        const auto visible = bsp.visible_leaves(4);
        REQUIRE(visible.size() == 20);
        for (std::size_t leaf = 0; leaf < visible.size(); ++leaf) {
            CAPTURE(leaf);
            CHECK(visible[leaf] == (leaf == 1 || leaf == 3 || leaf == 18));
        }
    }
    SUBCASE("a leaf without visibility data sees every leaf") {
        const auto visible = bsp.visible_leaves(0);
        CHECK(std::count(visible.begin(), visible.end(), true) == 20);
    }
    SUBCASE("rejects data that ends early") {
        CHECK_THROWS_AS(bsp.visible_leaves(5), FormatError);
    }
}

TEST_CASE("LevelTextures") {
    SUBCASE("reads a texture and its mip chain") {
        ByteBuilder file;
        file.i32(-666).u32(1).append(texture_record("walls\\grey", "bmp", 128, 128));
        file.u16(0xF800).fill(128 * 128 * 2 - 2, 0x11).u16(0x07E0).fill(64 * 64 * 2 - 2, 0x22).fill(32 * 32 * 2, 0x33).fill(16 * 16 * 2 - 2, 0x44).u16(0x001F);
        const auto textures = LevelTextures::parse(file.bytes).textures;
        REQUIRE(textures.size() == 1);
        CHECK(textures[0].name == "walls\\grey");
        CHECK(textures[0].extension == "bmp");
        CHECK(textures[0].size == 128);
        REQUIRE(textures[0].mips.size() == 4);
        CHECK(textures[0].mips[0].size() == 128 * 128);
        CHECK(textures[0].mips[0].front() == 0xF800);
        CHECK(textures[0].mips[0].back() == 0x1111);
        CHECK(textures[0].mips[1].front() == 0x07E0);
        CHECK(textures[0].mips[2].size() == 32 * 32);
        CHECK(textures[0].mips[3].size() == 16 * 16);
        CHECK(textures[0].mips[3].back() == 0x001F);
    }
    SUBCASE("a file without the marker has one mip level per texture") {
        ByteBuilder file;
        file.u32(2).append(texture_record("a", "bmp", 128, 128)).fill(128 * 128 * 2, 1).append(texture_record("b", "tga", 256, 256)).fill(256 * 256 * 2, 2);
        const auto textures = LevelTextures::parse(file.bytes).textures;
        REQUIRE(textures.size() == 2);
        CHECK(textures[0].mips.size() == 1);
        CHECK(textures[1].name == "b");
        CHECK(textures[1].extension == "tga");
        CHECK(textures[1].mips[0].size() == 256 * 256);
    }
    SUBCASE("rejects sizes the game refuses") {
        CHECK_THROWS_AS(LevelTextures::parse(ByteBuilder().u32(1).append(texture_record("a", "bmp", 64, 64)).fill(64 * 64 * 2, 0).bytes), FormatError);
        CHECK_THROWS_AS(LevelTextures::parse(ByteBuilder().u32(1).append(texture_record("a", "bmp", 256, 128)).fill(256 * 128 * 2, 0).bytes),
                        FormatError);
    }
    SUBCASE("rejects truncated and oversized files") {
        auto file = ByteBuilder().u32(1).append(texture_record("a", "bmp", 128, 128)).fill(128 * 128 * 2, 0);
        file.bytes.pop_back();
        CHECK_THROWS_AS(LevelTextures::parse(file.bytes), FormatError);
        file.fill(2, 0);
        CHECK_THROWS_AS(LevelTextures::parse(file.bytes), FormatError);
        CHECK_THROWS_AS(LevelTextures::parse(ByteBuilder().u32(0x10000000).bytes), FormatError);
    }
}

TEST_CASE("rgb565_to_rgb888 spreads each channel over the full range") {
    CHECK(rgb565_to_rgb888(0xFFFF) == std::array<std::uint8_t, 3>{255, 255, 255});
    CHECK(rgb565_to_rgb888(0x0000) == std::array<std::uint8_t, 3>{0, 0, 0});
    CHECK(rgb565_to_rgb888(0xF800) == std::array<std::uint8_t, 3>{255, 0, 0});
    CHECK(rgb565_to_rgb888(0x07E0) == std::array<std::uint8_t, 3>{0, 255, 0});
    CHECK(rgb565_to_rgb888(0x001F) == std::array<std::uint8_t, 3>{0, 0, 255});
    CHECK(rgb565_to_rgb888(0x8410) == std::array<std::uint8_t, 3>{132, 130, 132});
}

TEST_CASE("LevelLightmaps") {
    const auto samples = sample_file({10, 11, 12, 13, 14, 15, 99});

    SUBCASE("reads each face's rectangle and its samples") {
        const auto faces = ByteBuilder()
                               .append(lightmap_record(-768, 192, 2, 3, 6, 0))
                               .append(lightmap_record(0, 0, 0, 0, 0, 0))
                               .append(lightmap_record(64, -128, 1, 1, 1, 12));
        const auto lightmaps = LevelLightmaps::parse(faces.bytes, samples.bytes);
        REQUIRE(lightmaps.faces.size() == 3);
        CHECK(lightmaps.samples.size() == 7);

        CHECK(lightmaps.faces[0].s_min == -768);
        CHECK(lightmaps.faces[0].t_min == 192);
        CHECK(lightmaps.faces[0].lit());
        const auto first = lightmaps.samples_of(lightmaps.faces[0]);
        CHECK(std::vector<std::uint16_t>(first.begin(), first.end()) == std::vector<std::uint16_t>{10, 11, 12, 13, 14, 15});

        CHECK_FALSE(lightmaps.faces[1].lit());
        CHECK(lightmaps.samples_of(lightmaps.faces[1]).empty());

        CHECK(lightmaps.faces[2].first_sample == 6);
        CHECK(lightmaps.samples_of(lightmaps.faces[2]).front() == 99);
    }
    SUBCASE("rejects a sample count that is not width times height") {
        CHECK_THROWS_AS(LevelLightmaps::parse(lightmap_record(0, 0, 2, 3, 5, 0).bytes, samples.bytes), FormatError);
        CHECK_THROWS_AS(LevelLightmaps::parse(lightmap_record(0, 0, -2, -3, 6, 0).bytes, samples.bytes), FormatError);
    }
    SUBCASE("rejects samples outside the sample file") {
        CHECK_THROWS_AS(LevelLightmaps::parse(lightmap_record(0, 0, 2, 3, 6, 4).bytes, samples.bytes), FormatError);
        CHECK_THROWS_AS(LevelLightmaps::parse(lightmap_record(0, 0, 1, 1, 1, 14).bytes, samples.bytes), FormatError);
        CHECK_THROWS_AS(LevelLightmaps::parse(lightmap_record(0, 0, 1, 1, 1, -2).bytes, samples.bytes), FormatError);
        CHECK_THROWS_AS(LevelLightmaps::parse(lightmap_record(0, 0, 1, 1, 1, 3).bytes, samples.bytes), FormatError);
    }
    SUBCASE("rejects files of the wrong size") {
        auto short_faces = lightmap_record(0, 0, 1, 1, 1, 0);
        short_faces.bytes.pop_back();
        CHECK_THROWS_AS(LevelLightmaps::parse(short_faces.bytes, samples.bytes), FormatError);
        CHECK_THROWS_AS(LevelLightmaps::parse({}, ByteBuilder().u32(6).u16(1).u16(2).bytes), FormatError);
        CHECK_THROWS_AS(LevelLightmaps::parse({}, ByteBuilder().u32(3).fill(3, 0).bytes), FormatError);
    }
}

TEST_CASE("lightmap_axes follows the plane type, and the slope of a mostly upward plane") {
    const auto plane = [](std::int32_t type, Vec3 normal) { return LevelBsp::Plane{normal, 0, type}; };
    const LightmapAxes z_and_y{2, 1};
    const LightmapAxes x_and_z{0, 2};
    const LightmapAxes x_and_y{0, 1};

    CHECK(lightmap_axes(plane(0, {1, 0, 0})) == z_and_y);
    CHECK(lightmap_axes(plane(1, {0, 1, 0})) == x_and_z);
    CHECK(lightmap_axes(plane(2, {0, 0, 1})) == x_and_y);
    CHECK(lightmap_axes(plane(3, {0.7071F, 0, 0.7071F})) == z_and_y);
    CHECK(lightmap_axes(plane(5, {0.6F, 0, -0.8F})) == x_and_y);

    CHECK(lightmap_axes(plane(4, {0.2F, -0.9798F, 0})) == x_and_z);
    CHECK(lightmap_axes(plane(4, {0.4F, 0.9F, 0.1732F})) == z_and_y);
    CHECK(lightmap_axes(plane(4, {-0.1732F, 0.9F, -0.4F})) == x_and_y);
    CHECK(lightmap_axes(plane(4, {0.5F, 0.7071F, 0.5F})) == x_and_y);
}

TEST_CASE("LevelLights") {
    const auto positions = ByteBuilder().f32(1).f32(2).f32(3).f32(200).f32(-4).f32(5).f32(6).f32(300);
    const auto colours = ByteBuilder().u8(200).u8(100).u8(50).u8(0).u8(1).u8(2).u8(3).u8(0);
    const auto intensities = ByteBuilder().u32(77).u32(100).u32(21).u32(0).u32(150).u32(22).u32(291);

    SUBCASE("joins the three files light by light") {
        const auto lights = LevelLights::parse(positions.bytes, colours.bytes, intensities.bytes).lights;
        REQUIRE(lights.size() == 2);
        CHECK(lights[0].position == Vec3{1, 2, 3});
        CHECK(lights[0].radius == 200.0F);
        CHECK(lights[0].colour == std::array<std::uint8_t, 3>{200, 100, 50});
        CHECK(lights[0].intensity == 100);
        CHECK(lights[0].entity_id == 21);
        CHECK(lights[0].link == 0);
        CHECK(lights[1].position == Vec3{-4, 5, 6});
        CHECK(lights[1].colour == std::array<std::uint8_t, 3>{1, 2, 3});
        CHECK(lights[1].intensity == 150);
        CHECK(lights[1].entity_id == 22);
        CHECK(lights[1].link == 291);
    }
    SUBCASE("lights are white and dark without the colour and intensity files") {
        const auto lights = LevelLights::parse(positions.bytes, {}, {}).lights;
        REQUIRE(lights.size() == 2);
        CHECK(lights[1].colour == std::array<std::uint8_t, 3>{255, 255, 255});
        CHECK(lights[1].intensity == 0);
    }
    SUBCASE("rejects files that disagree on the number of lights") {
        CHECK_THROWS_AS(LevelLights::parse(ByteBuilder().fill(17, 0).bytes, {}, {}), FormatError);
        CHECK_THROWS_AS(LevelLights::parse(positions.bytes, ByteBuilder().fill(4, 0).bytes, {}), FormatError);
        CHECK_THROWS_AS(LevelLights::parse(positions.bytes, {}, ByteBuilder().fill(24, 0).bytes), FormatError);
    }
}

TEST_CASE("LevelNavigation") {
    const auto leaves = ByteBuilder().i32(-1).i32(2).i32(0);

    SUBCASE("reads the waypoints and the waypoint of each leaf") {
        const auto nodes = navigation_file(-666, 9, 3,
                                           {waypoint(10, {1, 2, -1, -1, -1, -1}, 0, 5), waypoint(20, {0, -1, -1, -1, -1, -1}, 0x22, 0),
                                            waypoint(30, {0, -1, -1, -1, -1, -1}, 1, 8)});
        const auto navigation = LevelNavigation::parse(nodes.bytes, leaves.bytes);
        CHECK(navigation.next_id == 9);
        REQUIRE(navigation.nodes.size() == 3);
        CHECK(navigation.nodes[0].position == Vec3{10, 2, 3});
        CHECK(navigation.nodes[0].links == std::array<std::int16_t, 6>{1, 2, -1, -1, -1, -1});
        CHECK(navigation.nodes[0].id == 5);
        CHECK(navigation.nodes[1].flags == 0x22);
        CHECK(navigation.nodes[2].id == 8);
        CHECK(navigation.leaf_nodes == std::vector<std::int32_t>{-1, 2, 0});
    }
    SUBCASE("rejects a bad header") {
        CHECK_THROWS_AS(LevelNavigation::parse(navigation_file(666, 1, 0, {}).bytes, {}), FormatError);
        CHECK_THROWS_AS(LevelNavigation::parse(navigation_file(-666, 1, 2, {waypoint(1, {-1, -1, -1, -1, -1, -1}, 0, 0)}).bytes, {}), FormatError);
    }
    SUBCASE("rejects links and leaf waypoints outside the graph") {
        CHECK_THROWS_AS(LevelNavigation::parse(navigation_file(-666, 1, 1, {waypoint(1, {1, -1, -1, -1, -1, -1}, 0, 0)}).bytes, {}), FormatError);
        CHECK_THROWS_AS(LevelNavigation::parse(navigation_file(-666, 1, 1, {waypoint(1, {-2, -1, -1, -1, -1, -1}, 0, 0)}).bytes, {}), FormatError);
        const auto one = navigation_file(-666, 1, 1, {waypoint(1, {-1, -1, -1, -1, -1, -1}, 0, 0)});
        CHECK_THROWS_AS(LevelNavigation::parse(one.bytes, ByteBuilder().i32(1).bytes), FormatError);
        CHECK_THROWS_AS(LevelNavigation::parse(one.bytes, ByteBuilder().fill(5, 0).bytes), FormatError);
    }
    SUBCASE("rejects an id the game cannot index or that two waypoints share") {
        const std::array<std::int16_t, 6> unlinked{-1, -1, -1, -1, -1, -1};
        CHECK_THROWS_AS(LevelNavigation::parse(navigation_file(-666, 1, 1, {waypoint(1, unlinked, 0, 20000)}).bytes, {}), FormatError);
        CHECK_THROWS_AS(LevelNavigation::parse(navigation_file(-666, 1, 2, {waypoint(1, unlinked, 0, 4), waypoint(2, unlinked, 0, 4)}).bytes, {}),
                        FormatError);
    }
}

TEST_CASE("LevelObjects") {
    SUBCASE("reads the records after the count record") {
        const auto file = object_file(4, {object_record("P010", {1, 0, 1, 2}), object_record("M408", {9, 98, 0, 0}), object_record("B000", {})});
        const auto objects = LevelObjects::parse(file.bytes).objects;
        REQUIRE(objects.size() == 3);
        CHECK(objects[0].kind == LevelObjects::Kind::Prop);
        CHECK(objects[0].number == 10);
        CHECK(objects[0].position == Vec3{1, 2, 3});
        CHECK(objects[0].angles == Vec3{0, 256, -64});
        CHECK(objects[0].options == std::array<std::uint8_t, 4>{1, 0, 1, 2});
        CHECK(objects[1].kind == LevelObjects::Kind::Monster);
        CHECK(objects[1].number == 408);
        CHECK(objects[1].options == std::array<std::uint8_t, 4>{9, 98, 0, 0});
        CHECK(static_cast<char>(objects[2].kind) == 'B');
    }
    SUBCASE("a file with only the count record has no objects") {
        CHECK(LevelObjects::parse(object_file(1, {}).bytes).objects.empty());
    }
    SUBCASE("rejects a count that disagrees with the file size") {
        CHECK_THROWS_AS(LevelObjects::parse(object_file(3, {object_record("I026", {})}).bytes), FormatError);
        CHECK_THROWS_AS(LevelObjects::parse(object_file(0, {}).bytes), FormatError);
        CHECK_THROWS_AS(LevelObjects::parse({}), FormatError);
    }
    SUBCASE("rejects a number that is not three digits") {
        CHECK_THROWS_AS(LevelObjects::parse(object_file(2, {object_record("P1x0", {})}).bytes), FormatError);
    }
}

#ifdef __linux__
TEST_CASE("write_file reports a full disk, however little it writes") {
    CHECK_THROWS_AS(write_file("/dev/full", std::vector<std::byte>(1)), std::runtime_error);
}
#endif

TEST_CASE("find_file_ignoring_case") {
    TemporaryDirectory directory;
    write_file(directory.path / "Inn21.BSP", {});

    CHECK(find_file_ignoring_case(directory.path, "inn21.bsp") == directory.path / "Inn21.BSP");
    CHECK_FALSE(find_file_ignoring_case(directory.path, "inn21.bs").has_value());
    CHECK_FALSE(find_file_ignoring_case(directory.path / "missing", "inn21.bsp").has_value());
}
