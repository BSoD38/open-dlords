#include "odl/formats/byte_reader.h"
#include "odl/level/level_mesh.h"

#include <doctest/doctest.h>

#include <initializer_list>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using formats::Vec3;

namespace {

LevelBsp::TextureInfo texture_info(std::array<float, 4> s_axis, std::array<float, 4> t_axis, Vec3 anchor,
                                   std::int32_t texture) {
    LevelBsp::TextureInfo info;
    info.s_axis = s_axis;
    info.t_axis = t_axis;
    info.anchor = anchor;
    info.texture = texture;
    return info;
}

// Adds a face with the given corners, each with an edge of its own that every second corner
// reads backwards. Edge 0 cannot be read backwards, so it stays unused.
void add_face(LevelBsp& bsp, std::initializer_list<Vec3> corners, std::uint32_t info) {
    if (bsp.edges.empty()) {
        bsp.edges.push_back({});
    }
    LevelBsp::Face face;
    face.first_edge = static_cast<std::uint32_t>(bsp.surface_edges.size());
    face.edge_count = static_cast<std::uint32_t>(corners.size());
    face.texture_info = info;
    bool backwards = false;
    for (const auto& corner : corners) {
        const auto vertex = static_cast<std::uint32_t>(bsp.vertices.size());
        const auto edge = static_cast<std::int32_t>(bsp.edges.size());
        bsp.vertices.push_back(corner);
        bsp.vertices.push_back({-1, -1, -1});
        LevelBsp::Edge made;
        made.vertices = backwards ? decltype(made.vertices){vertex + 1, vertex} : decltype(made.vertices){vertex, vertex + 1};
        bsp.edges.push_back(made);
        bsp.surface_edges.push_back(backwards ? -edge : edge);
        backwards = !backwards;
    }
    bsp.faces.push_back(face);
}

void add_model(LevelBsp& bsp, std::uint32_t first_face, std::uint32_t face_count) {
    LevelBsp::Model model;
    model.first_face = first_face;
    model.face_count = face_count;
    bsp.models.push_back(model);
}

const std::array<float, 4> across{0.5F, 0, 0, 0};
const std::array<float, 4> down{0, -0.5F, 0, 0};

} // namespace

TEST_CASE("a level texture is measured from its anchor, four texels to a unit of its axes") {
    const auto plain = texture_info(across, down, {0, 0, 0}, 0);
    CHECK(level::texture_coordinates(plain, {128, 0, 7}, 256) == std::array<float, 2>{1.0F, 0.0F});
    CHECK(level::texture_coordinates(plain, {64, -64, 0}, 256) == std::array<float, 2>{0.5F, 0.5F});
    CHECK(level::texture_coordinates(plain, {64, -64, 0}, 128) == std::array<float, 2>{1.0F, 1.0F});

    const auto shifted = texture_info({0.5F, 0, 0, 4}, {0, -0.5F, 0, 8}, {10, 20, 0}, 0);
    CHECK(level::texture_coordinates(shifted, {10, 20, 0}, 256) == std::array<float, 2>{4.0F / 256, 8.0F / 256});
    CHECK(level::texture_coordinates(shifted, {42, 4, 5}, 256) == std::array<float, 2>{68.0F / 256, 40.0F / 256});
}

TEST_CASE("a stretched level texture has texels as wide as its axes are long") {
    const auto flag = static_cast<std::int32_t>(level::stretched_flag);
    const auto unit = texture_info({1, 0, 0, 0}, {0, -1, 0, 0}, {0, 0, 0}, flag);
    CHECK(level::texture_coordinates(unit, {256, -128, 0}, 256) == std::array<float, 2>{1.0F, 0.5F});

    const auto shorter = texture_info({-0.875F, 0, 0, 0}, {0, 0, -0.875F, 0}, {100, 0, 50}, flag | 3);
    const auto corner = level::texture_coordinates(shorter, {100 - 224, 9, 50 - 112}, 256);
    CHECK(corner[0] == doctest::Approx(1.0));
    CHECK(corner[1] == doctest::Approx(0.5));

    // The same axes without the flag pack the texture closer instead.
    const auto packed = texture_info({1, 0, 0, 0}, {0, -1, 0, 0}, {0, 0, 0}, 0);
    CHECK(level::texture_coordinates(packed, {256, -128, 0}, 256) == std::array<float, 2>{4.0F, 2.0F});

    // An offset is cut by as much as the axis is longer than the usual 0.5.
    const auto offset = texture_info({1, 0, 0, 16}, {0, -2, 0, 16}, {0, 0, 0}, flag);
    CHECK(level::texture_coordinates(offset, {0, 0, 0}, 256) == std::array<float, 2>{8.0F / 256, 4.0F / 256});

    const auto no_axis = texture_info({0, 0, 0, 16}, {0, -1, 0, 0}, {0, 0, 0}, flag);
    CHECK(level::texture_coordinates(no_axis, {5, 0, 0}, 256)[0] == 16.0F / 256);
}

TEST_CASE("a level mesh has the walls of each model by texture, turned for the game's world") {
    LevelBsp bsp;
    bsp.texture_infos = {
        texture_info(across, down, {0, 0, 0}, 1),
        texture_info(across, down, {0, 0, 0}, 0),
        texture_info(across, down, {0, 0, 0}, -1),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x8000 | 1)),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x2000 | 1)),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x1000 | 1)),
    };
    // Seen from -z with y up, the corners of each face turn counter-clockwise, as in the files.
    add_face(bsp, {{0, 0, 0}, {64, 0, 0}, {64, 64, 0}, {0, 64, 0}}, 0);
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 1);
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 2);
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 3);
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 4);
    add_face(bsp, {{0, 0, 0}, {16, 0, 0}, {32, 0, 0}, {32, 32, 0}, {0, 32, 0}}, 5);
    add_face(bsp, {{100, 0, 0}, {132, 0, 0}, {100, 32, 0}}, 0);
    add_model(bsp, 0, 6);
    add_model(bsp, 6, 1);
    const std::vector<std::uint32_t> sizes{128, 256};

    const auto mesh = level::LevelMesh::build(bsp, sizes);

    CHECK(mesh.drawn_faces == 4);
    CHECK(mesh.liquid_faces == 2);
    CHECK(mesh.faces_without_texture == 1);
    REQUIRE(mesh.batches.size() == 3);
    CHECK(mesh.batches[0] == level::Batch{0, 0, 0, 3});
    CHECK(mesh.batches[1] == level::Batch{0, 1, 3, 15});
    CHECK(mesh.batches[2] == level::Batch{1, 1, 18, 3});
    REQUIRE(mesh.vertices.size() == 15);
    CHECK(mesh.vertices[1] == level::Vertex{{32, 0, 0}, {0.5F, 0.0F}});
    CHECK(mesh.vertices[5] == level::Vertex{{64, 64, 0}, {0.5F, -0.5F}});
    CHECK(mesh.vertices[14] == level::Vertex{{100, 32, 0}, {200.0F / 256, -0.25F}});
    CHECK(mesh.indices == std::vector<std::uint32_t>{0, 2, 1, 3, 5, 4, 3, 6, 5, 7, 9, 8, 7, 10, 9, 7, 11, 10, 12, 14, 13});
}

TEST_CASE("a level mesh refuses faces that name what the level does not have") {
    LevelBsp sound;
    sound.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
    add_face(sound, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 0);
    add_model(sound, 0, 1);
    const std::vector<std::uint32_t> sizes{128};
    CHECK(level::LevelMesh::build(sound, sizes).drawn_faces == 1);

    const auto refused = [&](const LevelBsp& bsp, const std::vector<std::uint32_t>& texture_sizes) {
        CHECK_THROWS_AS(level::LevelMesh::build(bsp, texture_sizes), formats::FormatError);
    };
    refused(sound, {});
    refused(sound, {0});
    auto bad = sound;
    bad.models[0].face_count = 2;
    refused(bad, sizes);
    bad = sound;
    bad.faces[0].texture_info = 1;
    refused(bad, sizes);
    bad = sound;
    bad.surface_edges[1] = 9;
    refused(bad, sizes);
    bad = sound;
    bad.edges[2].vertices = {40, 41};
    refused(bad, sizes);
}

TEST_CASE("a level texture's pictures widen its colours, level by level") {
    formats::LevelTextures::Texture texture;
    texture.size = 2;
    texture.mips = {{0xF800, 0x07E0, 0x001F, 0xFFFF}, {0x8410}};
    const auto levels = level::pictures(texture);
    REQUIRE(levels.size() == 2);
    CHECK(levels[0].width == 2);
    CHECK(levels[0].height == 2);
    const auto bytes = [](std::initializer_list<int> values) {
        std::vector<std::byte> made;
        for (const int value : values) {
            made.push_back(static_cast<std::byte>(value));
        }
        return made;
    };
    CHECK(levels[0].rgba == bytes({255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255}));
    CHECK(levels[1].width == 1);
    CHECK(levels[1].rgba == bytes({132, 130, 132, 255}));

    texture.mips[1].push_back(0);
    CHECK_THROWS_AS(level::pictures(texture), formats::FormatError);
    texture.mips = {{0, 0, 0, 0}, {0}, {}};
    CHECK_THROWS_AS(level::pictures(texture), formats::FormatError);
}
