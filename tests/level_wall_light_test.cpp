#include "level_faces.h"

#include "engine/formats/level_lighting.h"
#include "engine/level/level_mesh.h"
#include "engine/level/wall_light.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using level::LevelMesh;
using level::WallLight;

namespace {

using Rgb = std::array<std::uint8_t, 3>;

// What the game's brightening makes of a black sample.
constexpr Rgb dark{16, 16, 24};

std::int32_t leaf(std::int32_t number) {
    return -(number + 1);
}

// A wall on z = 0 and a floor on y = 0, each from 64 to 448 one way and to 320 the other, a wall
// far off on x = 4096, and behind the first wall another piece of floor. The tree splits at the
// wall: in front of it at the floor and then at the far wall, behind it at the other piece of floor.
struct Room {
    static constexpr std::uint32_t wall = 0;
    static constexpr std::uint32_t floor = 1;
    static constexpr std::uint32_t far_wall = 2;
    static constexpr std::uint32_t floor_behind = 3;

    LevelBsp bsp;
    formats::LevelLightmaps lightmaps;

    Room() {
        const std::array<float, 4> across{0.5F, 0, 0, 0};
        const std::array<float, 4> down{0, -0.5F, 0, 0};
        bsp.texture_infos = {texture_info(across, down, {0, 0, 0}, 0)};
        bsp.planes = {{{0, 0, 1}, 0, 2}, {{0, 1, 0}, 0, 1}, {{1, 0, 0}, 4096, 0}};
        add_face(bsp, {{64, 64, 0}, {448, 64, 0}, {448, 320, 0}, {64, 320, 0}}, 0);
        add_face(bsp, {{64, 0, 64}, {64, 0, 320}, {448, 0, 320}, {448, 0, 64}}, 0);
        add_face(bsp, {{4096, 64, 64}, {4096, 320, 64}, {4096, 320, 320}, {4096, 64, 320}}, 0);
        add_face(bsp, {{64, 0, -320}, {64, 0, -64}, {448, 0, -64}, {448, 0, -320}}, 0);
        bsp.faces[floor].plane = 1;
        bsp.faces[far_wall].plane = 2;
        bsp.faces[floor_behind].plane = 1;
        add_model(bsp, 0, 4);
        bsp.nodes = {{0, {1, 3}, {}, {}, wall, 1},
                     {1, {2, leaf(0)}, {}, {}, floor, 1},
                     {2, {leaf(1), leaf(2)}, {}, {}, far_wall, 1},
                     {1, {leaf(3), leaf(4)}, {}, {}, floor_behind, 1}};
        lightmaps.faces = {{0, 0, 9, 7, 0}, {0, 0, 9, 7, 63}, {0, 0, 7, 7, 126}, {0, -384, 9, 7, 175}};
        lightmaps.samples.assign(238, 0);
    }

    LevelMesh mesh() const {
        const std::vector<std::uint32_t> sizes{128};
        return LevelMesh::build(bsp, sizes, &lightmaps);
    }
};

Rgb sample(const LevelMesh& mesh, std::uint32_t face, std::uint32_t column, std::uint32_t row) {
    const auto& patch = mesh.patches.at(face);
    REQUIRE(patch.face == face);
    const auto at = (std::size_t{patch.y + row} * mesh.lightmap.width + patch.x + column) * 4;
    return {std::to_integer<std::uint8_t>(mesh.lightmap.rgba.at(at)),
            std::to_integer<std::uint8_t>(mesh.lightmap.rgba.at(at + 1)),
            std::to_integer<std::uint8_t>(mesh.lightmap.rgba.at(at + 2))};
}

std::size_t samples_changed(const LevelMesh& before, const LevelMesh& after, std::uint32_t face) {
    const auto& patch = before.patches.at(face);
    std::size_t changed = 0;
    for (std::uint32_t row = 0; row < patch.height; ++row) {
        for (std::uint32_t column = 0; column < patch.width; ++column) {
            changed += sample(before, face, column, row) != sample(after, face, column, row);
        }
    }
    return changed;
}

// 100 in front of the wall and 150 above the floor. Its range is a power of two, so that what it gives
// a sample is computed without rounding.
constexpr WallLight lamp{{200, 150, 100}, 256, {255, 180, 80}};

} // namespace

TEST_CASE("paint raises the samples around the foot of a light on each wall, less the further from it") {
    const Room room;
    const auto unlit = room.mesh();
    auto mesh = unlit;
    REQUIRE(sample(mesh, Room::wall, 3, 2) == dark);

    CHECK(level::paint(mesh, room.bsp, lamp) == 15);

    // On the wall the light has a range of 156 left, around its foot at 200 along and 150 up. The
    // sample at 192 and 128 is 22 one way and 8 the other from the foot, which counts as 26.
    CHECK(sample(mesh, Room::wall, 3, 2) == Rgb{132, 89, 41});
    // At 256 and 192: 56 and 42, which counts as 77. Its blue stays what it was.
    CHECK(sample(mesh, Room::wall, 4, 3) == Rgb{74, 52, 24});
    // At 128 and 64: 72 and 86, which counts as 122.
    CHECK(sample(mesh, Room::wall, 2, 1) == Rgb{33, 20, 24});
    // At 320 and 128, which counts as 131, the light still shows; at 64 and 64, as 179, it has ended.
    CHECK(sample(mesh, Room::wall, 5, 2) == Rgb{24, 16, 24});
    CHECK(sample(mesh, Room::wall, 1, 1) == dark);
    CHECK(samples_changed(unlit, mesh, Room::wall) == 11);

    // The floor is 150 from the light, which has a range of 106 left on it. At 192 and 128: 8 and 28,
    // which counts as 32.
    CHECK(sample(mesh, Room::floor, 3, 2) == Rgb{74, 52, 24});
    CHECK(samples_changed(unlit, mesh, Room::floor) == 4);

    CHECK(samples_changed(unlit, mesh, Room::far_wall) == 0);
    CHECK(samples_changed(unlit, mesh, Room::floor_behind) == 0);

    SUBCASE("a second time it raises nothing") {
        const auto once = mesh;
        CHECK(level::paint(mesh, room.bsp, lamp) == 0);
        CHECK(mesh.lightmap.rgba == once.lightmap.rgba);
    }
}

TEST_CASE("paint keeps each channel of a sample that is brighter than the light") {
    Room room;
    room.lightmaps.samples[2 * 9 + 3] = 0xFFFF;
    room.lightmaps.samples[3 * 9 + 4] = 31 << 11;
    auto mesh = room.mesh();

    CHECK(level::paint(mesh, room.bsp, lamp) == 14);

    CHECK(sample(mesh, Room::wall, 3, 2) == Rgb{255, 255, 255});
    CHECK(sample(mesh, Room::wall, 4, 3) == Rgb{255, 52, 24});
}

TEST_CASE("paint lights a wall from behind as from in front of it") {
    const Room room;
    auto from_before = room.mesh();
    auto from_behind = from_before;
    level::paint(from_before, room.bsp, lamp);
    auto behind = lamp;
    behind.position.z = -100;

    level::paint(from_behind, room.bsp, behind);

    for (std::uint32_t row = 0; row < 7; ++row) {
        for (std::uint32_t column = 0; column < 9; ++column) {
            CHECK(sample(from_behind, Room::wall, column, row) == sample(from_before, Room::wall, column, row));
        }
    }
}

TEST_CASE("paint descends the level's BSP tree, and skips the subtree behind a plane the light does not reach") {
    Room room;
    // The piece of floor behind the wall is said to have its samples in front of it, where the light is.
    room.lightmaps.faces[Room::floor_behind].t_min = 0;
    const auto unlit = room.mesh();
    auto mesh = unlit;
    // 300 in front of the wall is out of the light's range of it, and so of the subtree behind it.
    auto far_from_the_wall = lamp;
    far_from_the_wall.position.z = 300;

    CHECK(level::paint(mesh, room.bsp, far_from_the_wall) > 0);

    CHECK(samples_changed(unlit, mesh, Room::floor) > 0);
    CHECK(samples_changed(unlit, mesh, Room::wall) == 0);
    CHECK(samples_changed(unlit, mesh, Room::floor_behind) == 0);

    SUBCASE("the same piece of floor is painted where the light reaches the wall") {
        auto near_the_wall = lamp;
        near_the_wall.position.z = 240;
        auto reached = unlit;
        level::paint(reached, room.bsp, near_the_wall);
        CHECK(samples_changed(unlit, reached, Room::floor_behind) > 0);
    }
}

TEST_CASE("paint does nothing with a light that reaches no wall, or reaches one by less than a unit") {
    const Room room;
    const auto unlit = room.mesh();
    auto mesh = unlit;
    auto high = lamp;
    high.position = {200, 1000, 1000};
    CHECK(level::paint(mesh, room.bsp, high) == 0);
    auto short_of_the_wall = lamp;
    short_of_the_wall.position = {200, 1000, 255.5F};
    CHECK(level::paint(mesh, room.bsp, short_of_the_wall) == 0);
    auto nowhere = lamp;
    nowhere.position.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(level::paint(mesh, room.bsp, nowhere) == 0);
    CHECK(mesh.lightmap.rgba == unlit.lightmap.rgba);
}

TEST_CASE("paint takes a light with a range of less than a unit as having a range of one") {
    const Room room;
    auto mesh = room.mesh();
    WallLight spark{{192, 128, 0}, 0.5F, {255, 180, 80}};

    CHECK(level::paint(mesh, room.bsp, spark) == 1);

    // The light's full colour, quantised as the game's samples hold a colour.
    CHECK(sample(mesh, Room::wall, 3, 2) == Rgb{255, 182, 82});

    SUBCASE("and searches for walls no further than the light's range") {
        spark.position = {256, 128, 0.75F};
        CHECK(level::paint(mesh, room.bsp, spark) == 0);
    }
}

TEST_CASE("paint terminates on a file whose tree is malformed, and skips what the file lacks") {
    Room room;
    auto mesh = room.mesh();

    SUBCASE("nodes that form a cycle") {
        room.bsp.nodes[0].children = {0, 0};
        CHECK(level::paint(mesh, room.bsp, lamp) == 11);
    }
    SUBCASE("a node whose plane the level does not have ends its subtree") {
        room.bsp.nodes[1].plane = 7;
        CHECK(level::paint(mesh, room.bsp, lamp) == 11);
    }
    SUBCASE("a node with more faces than the level has") {
        room.bsp.nodes[0].face_count = 900;
        CHECK(level::paint(mesh, room.bsp, lamp) == 15);
    }
    SUBCASE("a level without a tree, or built without lightmaps") {
        room.bsp.nodes.clear();
        CHECK(level::paint(mesh, room.bsp, lamp) == 0);
        const Room whole;
        const std::vector<std::uint32_t> sizes{128};
        auto without_lightmaps = LevelMesh::build(whole.bsp, sizes);
        CHECK(level::paint(without_lightmaps, whole.bsp, lamp) == 0);
    }
}
