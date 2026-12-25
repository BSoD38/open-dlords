#include "level_faces.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/rgb565.h"
#include "engine/level/level_mesh.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <span>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using formats::Vec3;

namespace {

const std::array<float, 4> across{0.5F, 0, 0, 0};
const std::array<float, 4> down{0, -0.5F, 0, 0};

struct Patch {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    bool disjoint_from(const Patch& other) const {
        return x + width <= other.x || other.x + other.width <= x || y + height <= other.y ||
               other.y + other.height <= y;
    }
};

// Where in the lightmap the samples of a face lie, given where its first vertex falls among them.
Patch patch_of(const level::LevelMesh& mesh, std::size_t first_vertex, std::array<float, 2> among_its_samples,
               std::uint32_t width, std::uint32_t height) {
    const auto at = mesh.vertices.at(first_vertex).lightmap_coordinates;
    const std::array<float, 2> corner{at[0] - among_its_samples[0], at[1] - among_its_samples[1]};
    REQUIRE(corner[0] == std::floor(corner[0]));
    REQUIRE(corner[1] == std::floor(corner[1]));
    REQUIRE(corner[0] >= 0.0F);
    REQUIRE(corner[1] >= 0.0F);
    const Patch patch{static_cast<std::uint32_t>(corner[0]), static_cast<std::uint32_t>(corner[1]), width, height};
    REQUIRE(patch.x + width <= mesh.lightmap.width);
    REQUIRE(patch.y + height <= mesh.lightmap.height);
    return patch;
}

std::array<std::uint8_t, 4> texel(const formats::Image& image, std::uint32_t x, std::uint32_t y) {
    std::array<std::uint8_t, 4> parts{};
    for (std::size_t part = 0; part < parts.size(); ++part) {
        parts[part] = std::to_integer<std::uint8_t>(image.rgba.at((std::size_t{y} * image.width + x) * 4 + part));
    }
    return parts;
}

bool holds(const formats::Image& image, const Patch& patch, std::span<const std::uint16_t> samples) {
    bool same = samples.size() == std::size_t{patch.width} * patch.height;
    for (std::uint32_t row = 0; same && row < patch.height; ++row) {
        for (std::uint32_t column = 0; column < patch.width; ++column) {
            const auto colour = formats::rgb565_to_rgb888(level::brightened(samples[row * patch.width + column]));
            same &= texel(image, patch.x + column, patch.y + row) ==
                    std::array<std::uint8_t, 4>{colour[0], colour[1], colour[2], 255};
        }
    }
    return same;
}

} // namespace

TEST_CASE("a level texture's coordinates are measured from its anchor, four texels to a unit of its axes") {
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

    // The same axes without the flag scale the texture down instead.
    const auto packed = texture_info({1, 0, 0, 0}, {0, -1, 0, 0}, {0, 0, 0}, 0);
    CHECK(level::texture_coordinates(packed, {256, -128, 0}, 256) == std::array<float, 2>{4.0F, 2.0F});

    // An offset is divided by as much as the axis is longer than the usual 0.5.
    const auto offset = texture_info({1, 0, 0, 16}, {0, -2, 0, 16}, {0, 0, 0}, flag);
    CHECK(level::texture_coordinates(offset, {0, 0, 0}, 256) == std::array<float, 2>{8.0F / 256, 4.0F / 256});

    const auto no_axis = texture_info({0, 0, 0, 16}, {0, -1, 0, 0}, {0, 0, 0}, flag);
    CHECK(level::texture_coordinates(no_axis, {5, 0, 0}, 256)[0] == 16.0F / 256);
}

TEST_CASE("a level mesh batches the walls of each model by texture, with the winding flipped for the game's world") {
    LevelBsp bsp;
    bsp.planes = {{{0, 0, 1}, 0, 2}};
    bsp.texture_infos = {
        texture_info(across, down, {0, 0, 0}, 1),
        texture_info(across, down, {0, 0, 0}, 0),
        texture_info(across, down, {0, 0, 0}, -1),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x8000 | 1)),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x2000 | 1)),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x1000 | 1)),
    };
    // Seen from -z with y up, the vertices of each face wind counter-clockwise, as in the files.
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
    CHECK(mesh.water_faces == 1);
    CHECK(mesh.faces_without_texture == 1);
    REQUIRE(mesh.batches.size() == 3);
    CHECK(mesh.batches[0] == level::Batch{0, 0, 0, 3});
    CHECK(mesh.batches[1] == level::Batch{0, 1, 3, 15});
    CHECK(mesh.batches[2] == level::Batch{1, 1, 18, 3});
    CHECK(mesh.first_water_index == 21);
    CHECK(mesh.water_index_count == 3);
    REQUIRE(mesh.vertices.size() == 18);
    CHECK(mesh.vertices[1].position == Vec3{32, 0, 0});
    CHECK(mesh.vertices[1].texture_coordinates == std::array{0.5F, 0.0F});
    CHECK(mesh.vertices[5].position == Vec3{64, 64, 0});
    CHECK(mesh.vertices[5].texture_coordinates == std::array{0.5F, -0.5F});
    CHECK(mesh.vertices[14].position == Vec3{100, 32, 0});
    CHECK(mesh.vertices[14].texture_coordinates == std::array{200.0F / 256, -0.25F});
    CHECK(mesh.indices == std::vector<std::uint32_t>{0,  2,  1, 3,  5,  4,  3,  6,  5,  7,  9,  8,
                                                     7,  10, 9, 7,  11, 10, 12, 14, 13, 15, 17, 16});
}

TEST_CASE("a level mesh has the water of every model after the walls: flagged faces on the front of their planes") {
    LevelBsp bsp;
    bsp.planes = {{{0, 1, 0}, 0, 1}};
    bsp.texture_infos = {
        texture_info(across, down, {0, 0, 0}, 0),
        // The texture a water face names is not drawn, and the level need not have it.
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x8000 | 9)),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x2000 | 0)),
        texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x8000 | 0x2000 | 0)),
    };
    add_face(bsp, {{0, 10, 0}, {0, 10, 512}, {256, 10, 512}, {256, 10, 0}}, 1);
    add_face(bsp, {{0, 10, 0}, {256, 10, 0}, {256, 10, 512}, {0, 10, 512}}, 1);
    bsp.faces.back().side = 1;
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 2);
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 0);
    add_face(bsp, {{-1024, 5, 2048}, {-512, 5, 2048}, {-512, 9, 3072}}, 3);
    add_model(bsp, 0, 4);
    add_model(bsp, 4, 1);
    const std::vector<std::uint32_t> sizes{128};

    const auto mesh = level::LevelMesh::build(bsp, sizes);

    CHECK(mesh.drawn_faces == 1);
    CHECK(mesh.liquid_faces == 4);
    CHECK(mesh.water_faces == 2);
    REQUIRE(mesh.batches.size() == 1);
    CHECK(mesh.batches[0] == level::Batch{0, 0, 0, 3});
    CHECK(mesh.first_water_index == 3);
    CHECK(mesh.water_index_count == 9);
    CHECK(mesh.indices == std::vector<std::uint32_t>{0, 2, 1, 3, 5, 4, 3, 6, 5, 7, 9, 8});
    REQUIRE(mesh.vertices.size() == 10);
    // The wave bump map is mapped by x and z, tiling every 1024 units.
    CHECK(mesh.vertices[3].position == Vec3{0, 10, 0});
    CHECK(mesh.vertices[3].texture_coordinates == std::array{0.0F, 0.0F});
    CHECK(mesh.vertices[4].texture_coordinates == std::array{0.0F, 0.5F});
    CHECK(mesh.vertices[5].position == Vec3{256, 10, 512});
    CHECK(mesh.vertices[5].texture_coordinates == std::array{0.25F, 0.5F});
    CHECK(mesh.vertices[6].texture_coordinates == std::array{0.25F, 0.0F});
    CHECK(mesh.vertices[7].texture_coordinates == std::array{-1.0F, 2.0F});
    CHECK(mesh.vertices[9].position == Vec3{-512, 9, 3072});
    CHECK(mesh.vertices[9].texture_coordinates == std::array{-0.5F, 3.0F});
}

TEST_CASE("a level mesh lights the vertices of water by the height of their face's highest vertex") {
    LevelBsp bsp;
    bsp.texture_infos = {texture_info(across, down, {0, 0, 0}, static_cast<std::int32_t>(0x8000 | 0))};
    bsp.planes = {{{0, 0, 1}, 0, 2}, {{0, 1, 0}, 0, 1}};
    // Vertical water, in the xy plane.
    add_face(bsp, {{0, 0, 0}, {64, 0, 0}, {64, 128, 0}, {0, 128, 0}}, 0);
    add_face(bsp, {{0, 0, 0}, {0, 0, 128}, {64, 0, 128}}, 0);
    bsp.faces.back().plane = 1;
    add_face(bsp, {{0, 0, 0}, {0, 0, 128}, {64, 0, 128}}, 0);
    bsp.faces.back().plane = 1;
    add_face(bsp, {{0, 0, 0}, {0, 0, 128}, {64, 0, 128}}, 0);
    bsp.faces.back().plane = 1;
    add_model(bsp, 0, 4);
    formats::LevelLightmaps lightmaps;
    for (std::uint32_t i = 0; i < 32; ++i) {
        lightmaps.samples.push_back(static_cast<std::uint16_t>(i * 977 + 5));
    }
    lightmaps.faces = {{0, 0, 2, 3, 0}, {0, 0, 2, 3, 6}, {}, {0, 0, 17, 1, 12}};

    const auto mesh = level::LevelMesh::build(bsp, {}, &lightmaps);

    CHECK(mesh.water_faces == 3);
    CHECK(mesh.faces_with_too_large_a_lightmap == 1);
    CHECK(mesh.first_water_index == 0);
    CHECK(mesh.water_index_count == 12);
    REQUIRE(mesh.vertices.size() == 10);

    const auto upright = patch_of(mesh, 0, {0, 2}, 2, 3);
    CHECK(holds(mesh.lightmap, upright, std::span(lightmaps.samples).subspan(0, 6)));
    const auto on_upright = [&](std::size_t vertex) {
        const auto at = mesh.vertices[vertex].lightmap_coordinates;
        return std::array{at[0] - static_cast<float>(upright.x), at[1] - static_cast<float>(upright.y)};
    };
    CHECK(mesh.vertices[1].position == Vec3{64, 0, 0});
    CHECK(on_upright(1) == std::array{1.0F, 2.0F});
    CHECK(on_upright(2) == std::array{1.0F, 2.0F});
    CHECK(on_upright(3) == std::array{0.0F, 2.0F});

    const auto level_water = patch_of(mesh, 4, {0, 0}, 2, 3);
    CHECK(holds(mesh.lightmap, level_water, std::span(lightmaps.samples).subspan(6, 6)));
    CHECK(mesh.vertices[6].lightmap_coordinates ==
          std::array{static_cast<float>(level_water.x) + 1.0F, static_cast<float>(level_water.y) + 2.0F});

    // Water without samples is in full light.
    const auto white = patch_of(mesh, 7, {1, 1}, 2, 2);
    CHECK(mesh.vertices[9].lightmap_coordinates == mesh.vertices[7].lightmap_coordinates);
    CHECK(texel(mesh.lightmap, white.x, white.y) == std::array<std::uint8_t, 4>{255, 255, 255, 255});

    // What paints a light on the level finds the samples of its water as it finds those of its walls.
    REQUIRE(mesh.patches.size() == 2);
    CHECK(mesh.patches[0] == level::LightmapPatch{0, upright.x, upright.y, 2, 3, 0, 0});
    CHECK(mesh.patches[1] == level::LightmapPatch{1, level_water.x, level_water.y, 2, 3, 0, 0});
}

TEST_CASE("a level's lightmap samples are a little brighter in each channel once loaded, saturating at full") {
    CHECK(level::brightened(0) == (2 << 11 | 4 << 5 | 3));
    CHECK(level::brightened(10 << 11 | 20 << 5 | 5) == (12 << 11 | 24 << 5 | 8));
    CHECK(level::brightened(30 << 11 | 61 << 5 | 29) == 0xFFFF);
    CHECK(level::brightened(0xFFFF) == 0xFFFF);
    CHECK(level::brightened(31 << 11) == (31 << 11 | 4 << 5 | 3));
}

TEST_CASE("a level mesh packs the samples of each lit face into its lightmap, and maps the face's vertices onto them") {
    LevelBsp bsp;
    bsp.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
    bsp.planes = {{{0, 0, 1}, 0, 2}, {{0, 1, 0}, 0, 1}};
    add_face(bsp, {{64, 64, 0}, {192, 64, 0}, {192, 128, 0}, {64, 128, 0}}, 0);
    add_face(bsp, {{0, 0, 0}, {0, 0, 100}, {40, 0, 100}}, 0);
    bsp.faces.back().plane = 1;
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 0);
    add_face(bsp, {{0, 0, 0}, {960, 0, 0}, {0, 32, 0}}, 0);
    add_model(bsp, 0, 4);
    formats::LevelLightmaps lightmaps;
    for (std::uint32_t i = 0; i < 49; ++i) {
        lightmaps.samples.push_back(static_cast<std::uint16_t>(i * 1301 + 7));
    }
    lightmaps.faces = {{0, 0, 5, 4, 0}, {-64, -64, 3, 4, 20}, {}, {0, 0, 17, 1, 32}};
    const std::vector<std::uint32_t> sizes{128};

    const auto mesh = level::LevelMesh::build(bsp, sizes, &lightmaps);

    CHECK(mesh.drawn_faces == 3);
    CHECK(mesh.faces_with_too_large_a_lightmap == 1);
    REQUIRE(mesh.vertices.size() == 10);
    CHECK(mesh.lightmap.width == 16);
    CHECK(mesh.lightmap.height == 16);
    REQUIRE(mesh.lightmap.rgba.size() == 16 * 16 * 4);

    // The wall lies in the xy plane, a sample to 64 units from where its lightmap begins.
    const auto wall = patch_of(mesh, 0, {1, 1}, 5, 4);
    CHECK(holds(mesh.lightmap, wall, std::span(lightmaps.samples).subspan(0, 20)));
    const auto from_wall = [&](std::size_t vertex) {
        const auto at = mesh.vertices[vertex].lightmap_coordinates;
        return std::array{at[0] - static_cast<float>(wall.x), at[1] - static_cast<float>(wall.y)};
    };
    CHECK(from_wall(1) == std::array{3.0F, 1.0F});
    CHECK(from_wall(2) == std::array{3.0F, 2.0F});
    CHECK(from_wall(3) == std::array{1.0F, 2.0F});

    // The floor lies in the xz plane.
    const auto floor = patch_of(mesh, 4, {1, 1}, 3, 4);
    CHECK(holds(mesh.lightmap, floor, std::span(lightmaps.samples).subspan(20, 12)));
    CHECK(mesh.vertices[5].lightmap_coordinates ==
          std::array{static_cast<float>(floor.x) + 1.0F, static_cast<float>(floor.y) + 164.0F / 64});
    CHECK(mesh.vertices[6].lightmap_coordinates ==
          std::array{static_cast<float>(floor.x) + 104.0F / 64, static_cast<float>(floor.y) + 164.0F / 64});

    // The face without samples has all its vertices at the centre of four white texels.
    const auto white = patch_of(mesh, 7, {1, 1}, 2, 2);
    CHECK(mesh.vertices[8].lightmap_coordinates == mesh.vertices[7].lightmap_coordinates);
    CHECK(mesh.vertices[9].lightmap_coordinates == mesh.vertices[7].lightmap_coordinates);
    for (const std::uint32_t x : {0U, 1U}) {
        for (const std::uint32_t y : {0U, 1U}) {
            CHECK(texel(mesh.lightmap, white.x + x, white.y + y) == std::array<std::uint8_t, 4>{255, 255, 255, 255});
        }
    }

    CHECK(wall.disjoint_from(floor));
    CHECK(wall.disjoint_from(white));
    CHECK(floor.disjoint_from(white));

    // Every vertex has the plane normal of its face and the axes of the face's lightmap, lit or not.
    for (const std::size_t vertex : {0U, 3U, 7U, 9U}) {
        CHECK(mesh.vertices[vertex].normal == Vec3{0, 0, 1});
        CHECK(mesh.vertices[vertex].lightmap_axes == std::array<std::uint16_t, 2>{0, 1});
    }
    for (const std::size_t vertex : {4U, 6U}) {
        CHECK(mesh.vertices[vertex].normal == Vec3{0, 1, 0});
        CHECK(mesh.vertices[vertex].lightmap_axes == std::array<std::uint16_t, 2>{0, 2});
    }

    // The mesh says where the samples of each lit face it draws are, and where they begin on the face.
    REQUIRE(mesh.patches.size() == 2);
    CHECK(mesh.patches[0] == level::LightmapPatch{0, wall.x, wall.y, 5, 4, 0, 0});
    CHECK(mesh.patches[1] == level::LightmapPatch{1, floor.x, floor.y, 3, 4, -64, -64});
}

TEST_CASE("a level mesh without lightmaps has a white one, and every vertex mapped onto it") {
    LevelBsp bsp;
    bsp.planes = {{{0, 0, 1}, 0, 2}};
    bsp.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 0);
    add_model(bsp, 0, 1);
    const std::vector<std::uint32_t> sizes{128};

    const auto mesh = level::LevelMesh::build(bsp, sizes);

    CHECK(mesh.lightmap.width > 0);
    CHECK(mesh.lightmap.rgba.size() == std::size_t{mesh.lightmap.width} * mesh.lightmap.height * 4);
    CHECK(std::all_of(mesh.lightmap.rgba.begin(), mesh.lightmap.rgba.end(),
                      [](std::byte part) { return part == std::byte{0xFF}; }));
    for (const auto& vertex : mesh.vertices) {
        CHECK(vertex.lightmap_coordinates == std::array{1.0F, 1.0F});
    }
    CHECK(mesh.patches.empty());
}

TEST_CASE("a level mesh packs many lightmaps without overlap, in an atlas that grows to hold them") {
    LevelBsp bsp;
    bsp.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
    bsp.planes = {{{0, 0, 1}, 0, 2}};
    formats::LevelLightmaps lightmaps;
    constexpr std::uint32_t count = 300;
    for (std::uint32_t i = 0; i < count; ++i) {
        add_face(bsp, {{64, 64, 0}, {96, 64, 0}, {64, 96, 0}}, 0);
        const auto width = static_cast<std::int32_t>(3 + i % 14);
        const auto height = static_cast<std::int32_t>(3 + i * 7 % 14);
        lightmaps.faces.push_back({0, 0, width, height, static_cast<std::uint32_t>(lightmaps.samples.size())});
        lightmaps.samples.insert(lightmaps.samples.end(), static_cast<std::size_t>(width * height),
                                 static_cast<std::uint16_t>(i * 211));
    }
    add_model(bsp, 0, count);
    const std::vector<std::uint32_t> sizes{128};

    const auto mesh = level::LevelMesh::build(bsp, sizes, &lightmaps);

    CHECK(mesh.lightmap.width > 16);
    CHECK(mesh.lightmap.width <= 256);
    CHECK(mesh.lightmap.height <= 256);
    std::vector<Patch> patches;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto& face = lightmaps.faces[i];
        patches.push_back(patch_of(mesh, std::size_t{i} * 3, {1, 1}, static_cast<std::uint32_t>(face.width),
                                   static_cast<std::uint32_t>(face.height)));
        CHECK(holds(mesh.lightmap, patches.back(), lightmaps.samples_of(face)));
    }
    bool apart = true;
    for (std::size_t a = 0; a < patches.size(); ++a) {
        for (std::size_t b = a + 1; b < patches.size(); ++b) {
            apart &= patches[a].disjoint_from(patches[b]);
        }
    }
    CHECK(apart);
}

TEST_CASE("a level mesh refuses faces that reference what the level does not have") {
    LevelBsp sound;
    sound.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
    sound.planes = {{{0, 0, 1}, 0, 2}};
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
    bad = sound;
    bad.faces[0].plane = 1;
    refused(bad, sizes);
}

TEST_CASE("a level mesh refuses lightmaps that are not those of its faces") {
    LevelBsp bsp;
    bsp.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
    bsp.planes = {{{0, 0, 1}, 0, 2}};
    add_face(bsp, {{0, 0, 0}, {32, 0, 0}, {0, 32, 0}}, 0);
    add_model(bsp, 0, 1);
    const std::vector<std::uint32_t> sizes{128};
    formats::LevelLightmaps sound;
    sound.samples.assign(9, 0x1234);
    sound.faces = {{-64, -64, 3, 3, 0}};
    CHECK(level::LevelMesh::build(bsp, sizes, &sound).drawn_faces == 1);

    const auto refused = [&](const LevelBsp& level, const formats::LevelLightmaps& lightmaps) {
        CHECK_THROWS_AS(level::LevelMesh::build(level, sizes, &lightmaps), formats::FormatError);
    };
    auto bad = sound;
    bad.faces.push_back({});
    refused(bsp, bad);
    refused(bsp, {});
    bad = sound;
    bad.samples.pop_back();
    refused(bsp, bad);
    bad = sound;
    bad.faces[0].first_sample = 1;
    refused(bsp, bad);
    auto without_plane = bsp;
    without_plane.faces[0].plane = 1;
    refused(without_plane, sound);
}

TEST_CASE("a level texture's images expand its RGB565 colours, mip level by mip level") {
    formats::LevelTextures::Texture texture;
    texture.size = 2;
    texture.mips = {{0xF800, 0x07E0, 0x001F, 0xFFFF}, {0x8410}};
    const auto levels = level::images(texture);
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
    CHECK_THROWS_AS(level::images(texture), formats::FormatError);
    texture.mips = {{0, 0, 0, 0}, {0}, {}};
    CHECK_THROWS_AS(level::images(texture), formats::FormatError);
}
