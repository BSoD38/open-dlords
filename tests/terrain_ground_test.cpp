#include "engine/formats/byte_reader.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/land.h"
#include "engine/terrain/rules.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

using namespace odl;
using formats::Terrain;
using formats::TerrainGrid;
using formats::TerrainQuadtree;
using terrain::GroundMesh;
using terrain::GroundPoint;

namespace {

constexpr std::size_t tiles = TerrainQuadtree::tiles_per_side;
constexpr std::size_t points = Terrain::points_per_side;

// Four across and two down, each pixel ten times its index in the image.
formats::IndexedImage noise_of_eight() {
    return {4, 2, {0, 10, 20, 30, 40, 50, 60, 70}};
}

float height_at(std::size_t x, std::size_t z) {
    return static_cast<float>(x) * 3.0F - static_cast<float>(z) * 7.0F;
}

float water_at(std::size_t x, std::size_t z) {
    return 500.0F + static_cast<float>(x) + static_cast<float>(z) * 2.0F;
}

std::uint8_t shade_at(std::size_t x, std::size_t z) {
    return static_cast<std::uint8_t>((x * 5 + z * 11) % 256);
}

TerrainGrid sloping_grid() {
    TerrainGrid grid;
    for (std::size_t z = 0; z < points; ++z) {
        for (std::size_t x = 0; x < points; ++x) {
            grid.points.push_back({height_at(x, z), water_at(x, z), shade_at(x, z)});
        }
    }
    return grid;
}

TerrainQuadtree bare_tiles() {
    TerrainQuadtree tree;
    tree.tiles.resize(tiles * tiles);
    return tree;
}

} // namespace

TEST_CASE("the terrain's noise image gives a point three values, each sampled its own way") {
    const auto noise = noise_of_eight();
    CHECK(terrain::noise_at(noise, 2, 1) == std::array<std::uint8_t, 3>{60, 10, 60});
    CHECK(terrain::noise_at(noise, 1, 1) == std::array<std::uint8_t, 3>{50, 50, 70});
    // Green is read with x and z swapped, so the values repeat after a length that
    // both of the image's dimensions divide.
    CHECK(terrain::noise_at(noise, 5, 5) == terrain::noise_at(noise, 1, 1));
    CHECK(terrain::noise_at(noise, 130, 129) == terrain::noise_at(noise, 2, 1));
    CHECK(terrain::noise_at(noise, 5, 3) != terrain::noise_at(noise, 1, 1));

    SUBCASE("the blue that the game reads from past the image's end wraps to its start") {
        CHECK(terrain::noise_at(noise, 3, 0) == std::array<std::uint8_t, 3>{30, 40, 10});
        CHECK(terrain::noise_at(noise, 0, 1) == std::array<std::uint8_t, 3>{40, 10, 0});
    }
    SUBCASE("an image without its pixels is refused") {
        CHECK_THROWS_AS(terrain::noise_at({}, 0, 0), formats::FormatError);
        CHECK_THROWS_AS(terrain::noise_at({4, 2, {1, 2, 3}}, 0, 0), formats::FormatError);
        CHECK_THROWS_AS(terrain::noise_at({0, 2, {}}, 0, 0), formats::FormatError);
    }
}

TEST_CASE("a point of the terrain has its shade offset by the noise, clamped to a byte") {
    const auto colour = terrain::colour_of(100, {0, 128, 255});
    CHECK(colour[0] == doctest::Approx(82.0F));
    CHECK(colour[1] == doctest::Approx(100.0F));
    CHECK(colour[2] == doctest::Approx(117.859375F));
    CHECK(terrain::colour_of(10, {0, 0, 128}) == std::array<float, 3>{0.0F, 0.0F, 10.0F});
    CHECK(terrain::colour_of(250, {255, 128, 255}) == std::array<float, 3>{255.0F, 250.0F, 255.0F});
}

TEST_CASE("the terrain's water is one colour, darker with the shade of the ground under it") {
    CHECK(terrain::water_colour(255) == std::array<std::uint8_t, 3>{108, 162, 135});
    CHECK(terrain::water_colour(128) == std::array<std::uint8_t, 3>{54, 81, 67});
    CHECK(terrain::water_colour(0) == std::array<std::uint8_t, 3>{0, 0, 0});
}

TEST_CASE("a texture is mapped onto a tile so that its corners show the ground the tile has there") {
    // The corners of a tile in the order a tile keeps its ground numbers, across and up the tile,
    // and the texture coordinates of the corners in the order the texture file keeps them.
    constexpr std::array<std::array<float, 2>, 4> tile_corners{{{0, 1}, {1, 1}, {1, 0}, {0, 0}}};
    constexpr std::array<std::array<float, 2>, 4> quad_texture_coordinates{{{0, 1}, {1, 1}, {1, 0}, {0, 0}}};

    for (const bool flipped : {false, true}) {
        for (std::uint8_t turns = 0; turns < 4; ++turns) {
            CAPTURE(flipped);
            CAPTURE(turns);
            TerrainQuadtree::Tile tile;
            tile.ground = {10, 11, 12, 13};
            tile.quarter_turns = turns;
            tile.flipped = flipped;
            const auto corner_grounds = tile.ground_of_texture();
            for (std::size_t corner = 0; corner < tile_corners.size(); ++corner) {
                const auto laid =
                    terrain::tile_texture_coordinates(tile_corners[corner][0], tile_corners[corner][1], turns, flipped,
                                                      0.0F);
                std::size_t shown = 0;
                while (quad_texture_coordinates[shown] != laid) {
                    REQUIRE(++shown < quad_texture_coordinates.size());
                }
                CHECK(corner_grounds[shown] == tile.ground[corner]);
            }
            CHECK(terrain::tile_texture_coordinates(0.5F, 0.5F, turns, flipped, 0.0F) ==
                  std::array<float, 2>{0.5F, 0.5F});
        }
    }
    // Only two bits of the turns count.
    CHECK(terrain::tile_texture_coordinates(1.0F, 0.0F, 5, false, 0.0F) ==
          terrain::tile_texture_coordinates(1.0F, 0.0F, 1, false, 0.0F));
    // Between the corners the texture coordinates are interpolated linearly.
    CHECK(terrain::tile_texture_coordinates(0.25F, 0.125F, 0, false, 0.0F) == std::array<float, 2>{0.25F, 0.875F});
    CHECK(terrain::tile_texture_coordinates(0.25F, 0.125F, 0, true, 0.0F) == std::array<float, 2>{0.75F, 0.875F});
    CHECK(terrain::tile_texture_coordinates(0.25F, 0.125F, 1, false, 0.0F) == std::array<float, 2>{0.875F, 0.75F});
    CHECK(terrain::tile_texture_coordinates(0.25F, 0.125F, 1, true, 0.0F) == std::array<float, 2>{0.125F, 0.75F});
}

TEST_CASE("a tile's texture coordinates are inset from the texture's edge, by more in the Steam release") {
    const auto within = [](const terrain::Rules& rules, float across, float up) {
        return terrain::tile_texture_coordinates(across, up, 0, false, rules.texture_inset);
    };
    CHECK(within(terrain::collectors_rules, 0.0F, 0.0F) == std::array<float, 2>{1.0F / 512.0F, 511.0F / 512.0F});
    CHECK(within(terrain::collectors_rules, 1.0F, 1.0F) == std::array<float, 2>{511.0F / 512.0F, 1.0F / 512.0F});
    CHECK(within(terrain::collectors_rules, 0.5F, 1.0F) == std::array<float, 2>{0.5F, 1.0F / 512.0F});
    CHECK(within(terrain::steam_rules, 0.0F, 0.0F) == std::array<float, 2>{1.0F / 32.0F, 31.0F / 32.0F});
    CHECK(within(terrain::steam_rules, 1.0F, 0.5F) == std::array<float, 2>{31.0F / 32.0F, 0.5F});
    // The part of the texture inside the inset is mapped linearly over the tile.
    CHECK(within(terrain::steam_rules, 0.25F, 0.75F) == std::array<float, 2>{8.5F / 32.0F, 8.5F / 32.0F});
    // A rotated texture is inset as much.
    CHECK(terrain::tile_texture_coordinates(0.0F, 0.0F, 1, false, 1.0F / 32.0F) ==
          std::array<float, 2>{31.0F / 32.0F, 31.0F / 32.0F});
}

TEST_CASE("every block of terrain has the same indices: each tile a fan of eight triangles about its centre") {
    const auto indices = GroundMesh::indices();
    REQUIRE(indices.size() == tiles * tiles * GroundMesh::indices_per_tile);
    CHECK(GroundMesh::centre_of(0, 0) == points + 1);
    CHECK(GroundMesh::centre_of(63, 63) == points * points - points - 2);
    // The first triangle: the first tile's centre, then the point beside its corner, then the corner.
    CHECK(indices[0] == points + 1);
    CHECK(indices[1] == 1);
    CHECK(indices[2] == 0);

    std::vector<bool> named(points * points, false);
    for (std::size_t tile_z = 0; tile_z < tiles; ++tile_z) {
        for (std::size_t tile_x = 0; tile_x < tiles; ++tile_x) {
            CAPTURE(tile_x);
            CAPTURE(tile_z);
            const std::size_t first = (tile_z * tiles + tile_x) * GroundMesh::indices_per_tile;
            // Twice the signed area of each triangle on the ground, negative for one wound
            // clockwise with x to the right and z upwards.
            float double_area = 0.0F;
            bool all_clockwise = true;
            bool all_within = true;
            for (std::size_t corner = first; corner < first + GroundMesh::indices_per_tile; corner += 3) {
                const auto at = [&](std::size_t which) {
                    const std::size_t point = indices[corner + which];
                    named[point] = true;
                    const std::size_t x = point % points;
                    const std::size_t z = point / points;
                    all_within = all_within && x >= tile_x * 2 && x <= tile_x * 2 + 2 && z >= tile_z * 2 &&
                                 z <= tile_z * 2 + 2;
                    return std::array<float, 2>{static_cast<float>(x), static_cast<float>(z)};
                };
                const auto a = at(0);
                const auto b = at(1);
                const auto c = at(2);
                const float turning = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
                all_clockwise = all_clockwise && turning < 0.0F;
                double_area -= turning;
                all_within = all_within && indices[corner] == GroundMesh::centre_of(tile_x, tile_z);
            }
            CHECK(all_clockwise);
            CHECK(all_within);
            CHECK(double_area == 8.0F);
        }
    }
    CHECK(std::all_of(named.begin(), named.end(), [](bool point) { return point; }));

    const auto water = GroundMesh::water_indices();
    REQUIRE(water.size() == tiles * tiles * GroundMesh::indices_per_water_quad);
    CHECK(std::vector<std::uint16_t>(water.begin(), water.begin() + 12) ==
          std::vector<std::uint16_t>{0, 1, 2, 1, 2, 3, 4, 5, 6, 5, 6, 7});
}

TEST_CASE("the height of the ground at a position is that of the triangle of its tile's fan under it") {
    // Non-coplanar heights, so that a cell triangulated the other way would give others.
    TerrainGrid grid;
    for (std::size_t z = 0; z < points; ++z) {
        for (std::size_t x = 0; x < points; ++x) {
            grid.points.push_back({static_cast<float>((x * 37 + z * 91 + x * z * 13) % 53) * 10.0F, 0.0F, 0});
        }
    }
    const auto indices = GroundMesh::indices();
    const auto mesh_height = [&](float x, float z) -> std::optional<float> {
        const auto tile = static_cast<std::size_t>(z / 2048.0F) * tiles + static_cast<std::size_t>(x / 2048.0F);
        const std::size_t first = tile * GroundMesh::indices_per_tile;
        for (std::size_t corner = first; corner < first + GroundMesh::indices_per_tile; corner += 3) {
            const auto at = [&](std::size_t which) {
                const std::size_t point = indices[corner + which];
                return std::array<float, 3>{static_cast<float>(point % points) * 1024.0F,
                                            static_cast<float>(point / points) * 1024.0F, grid.points[point].height};
            };
            const auto a = at(0);
            const auto b = at(1);
            const auto c = at(2);
            const float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
            const float weight_b = ((x - a[0]) * (c[1] - a[1]) - (z - a[1]) * (c[0] - a[0])) / area;
            const float weight_c = ((b[0] - a[0]) * (z - a[1]) - (b[1] - a[1]) * (x - a[0])) / area;
            if (weight_b >= 0.0F && weight_c >= 0.0F && weight_b + weight_c <= 1.0F) {
                return a[2] + (b[2] - a[2]) * weight_b + (c[2] - a[2]) * weight_c;
            }
        }
        return std::nullopt;
    };

    const std::array<std::array<std::size_t, 2>, 4> some_tiles{{{0, 0}, {5, 9}, {40, 3}, {63, 63}}};
    const std::array<std::array<float, 2>, 6> some_places{
        {{0.25F, 0.6F}, {0.7F, 0.2F}, {0.9F, 0.95F}, {0.05F, 0.1F}, {0.3F, 0.9F}, {0.8F, 0.4F}}};
    for (const auto& tile : some_tiles) {
        for (std::size_t cell = 0; cell < 4; ++cell) {
            for (const auto& place : some_places) {
                const float x = (static_cast<float>(tile[0] * 2 + cell % 2) + place[0]) * 1024.0F;
                const float z = (static_cast<float>(tile[1] * 2 + cell / 2) + place[1]) * 1024.0F;
                CAPTURE(x);
                CAPTURE(z);
                const auto expected = mesh_height(x, z);
                REQUIRE(expected.has_value());
                CHECK(terrain::height_at(grid, x, z) == doctest::Approx(*expected).epsilon(0.0001));
            }
        }
    }

    SUBCASE("at a grid point it is the point's height") {
        CHECK(terrain::height_at(grid, 0.0F, 0.0F) == grid.at(0, 0).height);
        CHECK(terrain::height_at(grid, 7.0F * 1024.0F, 12.0F * 1024.0F) == grid.at(7, 12).height);
        CHECK(terrain::height_at(grid, 128.0F * 1024.0F, 128.0F * 1024.0F) == grid.at(128, 128).height);
        CHECK(terrain::height_at(grid, 128.0F * 1024.0F, 3.0F * 1024.0F) == grid.at(128, 3).height);
    }
    SUBCASE("a position outside the block is clamped to the block's nearest edge") {
        CHECK(terrain::height_at(grid, -500.0F, 2560.0F) == terrain::height_at(grid, 0.0F, 2560.0F));
        CHECK(terrain::height_at(grid, 3000.0F, -1.0F) == terrain::height_at(grid, 3000.0F, 0.0F));
        CHECK(terrain::height_at(grid, 200000.0F, 300000.0F) == grid.at(128, 128).height);
    }
}

TEST_CASE("the height of the water at a position is between those at its tile's corners, where the tile has any") {
    auto grid = sloping_grid();
    auto tree = bare_tiles();
    tree.tiles[3 * tiles + 2].water = true;
    tree.tiles[tiles * tiles - 1].water = true;
    const auto water = [&](float x, float z) { return terrain::water_height_at(grid, tree, x, z); };
    // The tile's corners are the points 4 and 6 along x, 6 and 8 along z.
    CHECK(water(4 * 1024.0F, 6 * 1024.0F) == water_at(4, 6));
    REQUIRE(water(4.5F * 1024.0F, 7.5F * 1024.0F));
    CHECK(*water(4.5F * 1024.0F, 7.5F * 1024.0F) == doctest::Approx(500.0F + 4.5F + 15.0F));
    // The water ignores the grid points between the corners.
    grid.points[7 * points + 5].water_height = 9000.0F;
    CHECK(*water(5 * 1024.0F, 7 * 1024.0F) == doctest::Approx(500.0F + 5.0F + 14.0F));
    CHECK(!water(3.9F * 1024.0F, 7 * 1024.0F));
    CHECK(!water(5 * 1024.0F, 8.1F * 1024.0F));
    // The block's far edges belong to the last tile.
    CHECK(water(formats::Terrain::block_size, formats::Terrain::block_size) == water_at(128, 128));
}

TEST_CASE("a block's ground is the points of its grid, and the centre point of a tile says what covers it") {
    const auto grid = sloping_grid();
    const auto noise = noise_of_eight();
    auto tree = bare_tiles();
    auto& turned = tree.tiles[5 * tiles + 3];
    turned.texture = 7;
    turned.quarter_turns = 1;
    turned.flipped = true;
    turned.road = TerrainQuadtree::Road{2, 3, false};
    auto& plain = tree.tiles[63 * tiles + 63];
    plain.texture = 600;
    plain.quarter_turns = 2;
    // The game has no texture for a road piece with this number, and draws no road.
    tree.tiles[9].road = TerrainQuadtree::Road{TerrainQuadtree::road_pieces, 1, true};

    const auto mesh = terrain::build_ground(grid, tree, noise);
    REQUIRE(mesh.points.size() == points * points);
    CHECK(mesh.road_tiles == 1);
    CHECK(mesh.water.empty());

    std::size_t tileless = 0;
    for (std::size_t z = 0; z < points; ++z) {
        for (std::size_t x = 0; x < points; ++x) {
            const auto& point = mesh.points[z * points + x];
            const bool matches_grid = point.height == height_at(x, z) &&
                                      point.noise == terrain::noise_at(noise, x, z) && point.shade == shade_at(x, z);
            if (!matches_grid) {
                CAPTURE(x);
                CAPTURE(z);
                FAIL_CHECK("a point that is not the grid's");
            }
            if (x % 2 == 0 || z % 2 == 0) {
                const bool bare = point.texture == 0 && point.road == GroundPoint::no_road && point.orientation == 0;
                tileless += bare ? 1 : 0;
            }
        }
    }
    CHECK(tileless == points * points - tiles * tiles);

    const auto& with_road = mesh.tile(3, 5);
    CHECK(&with_road == &mesh.points[11 * points + 7]);
    CHECK(with_road.texture == 7);
    CHECK(with_road.road == 2);
    CHECK(with_road.orientation == (1 | GroundPoint::mirrored | 3 << GroundPoint::road_shift));

    const auto& last = mesh.tile(63, 63);
    CHECK(&last == &mesh.points[127 * points + 127]);
    CHECK(last.texture == 600);
    CHECK(last.road == GroundPoint::no_road);
    CHECK(last.orientation == 2);

    CHECK(mesh.tile(9, 0).road == GroundPoint::no_road);
    CHECK(mesh.tile(9, 0).orientation == 0);
    CHECK(mesh.tile(0, 0) == GroundPoint{height_at(1, 1), terrain::noise_at(noise, 1, 1), shade_at(1, 1)});

    CHECK(GroundPoint::orientation_of(0, false) == 0);
    CHECK(GroundPoint::orientation_of(3, true) == 7);
    CHECK(GroundPoint::orientation_of(6, false) == 2);
}

TEST_CASE("a tile with water has a water quad whose corners are at the water's heights there") {
    const auto grid = sloping_grid();
    auto tree = bare_tiles();
    tree.tiles[2 * tiles + 1].water = true;
    tree.tiles[40 * tiles + 20].water = true;

    const auto mesh = terrain::build_ground(grid, tree, noise_of_eight());
    REQUIRE(mesh.water.size() == 2 * GroundMesh::vertices_per_water_quad);
    const std::array<std::array<std::size_t, 2>, 4> corners{{{2, 6}, {4, 6}, {2, 4}, {4, 4}}};
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        CAPTURE(corner);
        const std::size_t x = corners[corner][0];
        const std::size_t z = corners[corner][1];
        CHECK(mesh.water[corner].position ==
              formats::Vec3{static_cast<float>(x) * 1024.0F, water_at(x, z), static_cast<float>(z) * 1024.0F});
        CHECK(mesh.water[corner].ground == height_at(x, z));
        CHECK(mesh.water[corner].shade == shade_at(x, z));
    }
    CHECK(mesh.water[4].position == formats::Vec3{40.0F * 1024.0F, water_at(40, 82), 82.0F * 1024.0F});
}

TEST_CASE("what is not the grid and the tiles of a block makes no ground") {
    const auto grid = sloping_grid();
    const auto tree = bare_tiles();
    const auto noise = noise_of_eight();
    CHECK_NOTHROW(terrain::build_ground(grid, tree, noise));

    auto short_grid = grid;
    short_grid.points.pop_back();
    CHECK_THROWS_AS(terrain::build_ground(short_grid, tree, noise), formats::FormatError);
    auto short_tree = tree;
    short_tree.tiles.pop_back();
    CHECK_THROWS_AS(terrain::build_ground(grid, short_tree, noise), formats::FormatError);
    CHECK_THROWS_AS(terrain::build_ground(grid, tree, {}), formats::FormatError);
    CHECK_THROWS_AS(terrain::build_ground({}, {}, noise), formats::FormatError);
}

TEST_CASE("a ground texture's mip levels are each the mean of the one above, to the nearest 16-bit colour") {
    constexpr std::uint16_t red = 0xF800;
    constexpr std::uint16_t green = 0x07E0;
    constexpr std::uint16_t blue = 0x001F;
    constexpr std::uint16_t white = 0xFFFF;
    const std::vector<std::uint16_t> pixels{red,   0,     white, white, 0,    red,  white, white,
                                            green, green, blue,  blue,  green, green, blue,  blue};
    const auto levels = terrain::ground_mip_levels(pixels);
    REQUIRE(levels.size() == 3);
    CHECK(levels[0] == pixels);
    // Half red is 128 of 255, which is nearest to 16 of 31.
    CHECK(levels[1] == std::vector<std::uint16_t>{0x8000, white, green, blue});
    // Averaged from the previous mip level before its quantisation to 16 bits: 96, 128 and 128 of 255.
    CHECK(levels[2] == std::vector<std::uint16_t>{0x6410});

    CHECK(terrain::ground_mip_levels(std::vector<std::uint16_t>{blue}) ==
          std::vector<std::vector<std::uint16_t>>{{blue}});
    CHECK_THROWS_AS(terrain::ground_mip_levels(std::vector<std::uint16_t>(8, red)), formats::FormatError);
    CHECK_THROWS_AS(terrain::ground_mip_levels({}), formats::FormatError);
}

TEST_CASE("the day lights the overworld white at noon and blue at night, each release by its own numbers") {
    const auto noon = terrain::day_colours(terrain::collectors_rules, 1.0F, false);
    CHECK(noon == terrain::DayColours{});
    CHECK(terrain::day_colours(terrain::steam_rules, 1.0F, false) == terrain::DayColours{});

    const auto night = terrain::day_colours(terrain::collectors_rules, 0.0F, false);
    CHECK(night.ground == std::array<float, 3>{64.0F, 64.0F, 96.0F});
    CHECK(terrain::day_colours(terrain::steam_rules, 0.0F, false).ground ==
          std::array<float, 3>{112.0F, 112.0F, 144.0F});
    CHECK(terrain::day_colours(terrain::collectors_rules, 0.5F, false).ground ==
          std::array<float, 3>{160.0F, 160.0F, 176.0F});
    CHECK(terrain::day_colours(terrain::steam_rules, 0.5F, false).ground ==
          std::array<float, 3>{184.0F, 184.0F, 200.0F});

    SUBCASE("the water is lit a little more than the ground") {
        CHECK(night.water[0] == doctest::Approx(64.0F + 32.0F * 191.0F / 255.0F));
        CHECK(night.water[1] == night.water[0]);
        CHECK(night.water[2] == doctest::Approx(96.0F + 32.0F * 159.0F / 255.0F));
    }
    SUBCASE("daylight is a fraction of the full day, clamped to 0 and 1") {
        CHECK(terrain::day_colours(terrain::collectors_rules, 3.0F, false) == noon);
        CHECK(terrain::day_colours(terrain::collectors_rules, -1.0F, false) == night);
    }
    SUBCASE("under the red sky the ground stays red and dim all day") {
        CHECK(terrain::day_colours(terrain::collectors_rules, 1.0F, true).ground ==
              std::array<float, 3>{96.0F, 96.0F, 96.0F});
        CHECK(terrain::day_colours(terrain::collectors_rules, 0.0F, true).ground ==
              std::array<float, 3>{96.0F, 64.0F, 64.0F});
        CHECK(terrain::day_colours(terrain::steam_rules, 0.0F, true).ground ==
              std::array<float, 3>{128.0F, 96.0F, 96.0F});
        CHECK(terrain::day_colours(terrain::steam_rules, 0.25F, true).ground ==
              std::array<float, 3>{128.0F, 104.0F, 104.0F});
    }
}

TEST_CASE("the day lights an object by a light of its own, positioned and coloured by its bounding sphere and shade") {
    const data::LightFactors factors{1.33F, 0.5F, 0.5F};
    const auto& collectors = terrain::collectors_rules;
    const auto& steam = terrain::steam_rules;
    const std::array<float, 3> day{200.0F, 150.0F, 255.0F};
    const formats::Vec3 centre{1000, 50, 2000};
    const auto same = [](const level::Colour& colour, float red, float green, float blue) {
        CHECK(colour[0] == doctest::Approx(red).epsilon(0.0001));
        CHECK(colour[1] == doctest::Approx(green).epsilon(0.0001));
        CHECK(colour[2] == doctest::Approx(blue).epsilon(0.0001));
    };
    // A shade of 102 is four tenths of the full one.
    const auto light = terrain::sunlight(collectors, day, 9.0F, centre, 100.0F, 102, factors);
    CHECK(light.position == formats::Vec3{600, 4146, 1600});
    CHECK(light.range == 3200.0F);
    same(light.colour, 1.33F * 200.0F * 0.4F / 255.0F, 1.33F * 150.0F * 0.4F / 255.0F, 1.33F * 0.4F);
    const float lifted = 0.5F * 57.5F / 255.0F;
    same(light.ambient, 0.165F * 200.0F * 0.4F / 255.0F + lifted, 0.165F * 150.0F * 0.4F / 255.0F + lifted,
         0.165F * 0.4F + lifted);

    SUBCASE("the hour changes nothing in the Collector's Edition") {
        CHECK(terrain::sunlight(collectors, day, 0.0F, centre, 100.0F, 102, factors) == light);
    }
    SUBCASE("the ambient light is boosted by the square of the day's blue") {
        const auto dusk = terrain::sunlight(collectors, {0.0F, 0.0F, 128.0F}, 9.0F, {}, 100.0F, 102, factors);
        const float less = 0.5F * 57.5F / 255.0F * (128.0F / 255.0F) * (128.0F / 255.0F);
        same(dusk.ambient, less, less, 0.165F * 128.0F * 0.4F / 255.0F + less);
        const auto unshaded = terrain::sunlight(collectors, {0.0F, 0.0F, 255.0F}, 9.0F, {}, 100.0F, 0, factors);
        same(unshaded.ambient, 16.0F / 255.0F, 16.0F / 255.0F, 16.0F / 255.0F);
        same(unshaded.colour, 0.0F, 0.0F, 0.0F);
    }
    SUBCASE("the object's factors scale the diffuse light and the ambient light") {
        const auto other = terrain::sunlight(collectors, day, 9.0F, centre, 100.0F, 102, {0.5F, 9.0F, 2.0F});
        same(other.colour, 0.5F * 200.0F * 0.4F / 255.0F, 0.5F * 150.0F * 0.4F / 255.0F, 0.5F * 0.4F);
        same(other.ambient, 0.66F * 200.0F * 0.4F / 255.0F + lifted, 0.66F * 150.0F * 0.4F / 255.0F + lifted,
             0.66F * 0.4F + lifted);
    }
    SUBCASE("the light of a small object still has a range of one world unit") {
        CHECK(terrain::sunlight(collectors, {}, 9.0F, {}, 0.01F, 0, factors).range == 1.0F);
        CHECK(terrain::sunlight(collectors, {}, 9.0F, {}, 0.5F, 0, factors).range == 16.0F);
    }
    SUBCASE("the Steam release blends in a blue of the sky, half of it at noon and all of it at midnight") {
        const auto noon = terrain::sunlight(steam, day, 12.0F, centre, 100.0F, 102, factors);
        CHECK(noon.position == light.position);
        CHECK(noon.range == light.range);
        same(noon.colour, 1.33F * 170.25F * 0.4F / 255.0F, 1.33F * 135.45F * 0.4F / 255.0F,
             1.33F * 255.1875F * 0.4F / 255.0F);
        const float lifted_at_noon = 0.9F * 57.5F / 255.0F;
        same(noon.ambient, 0.165F * 170.25F * 0.4F / 255.0F + lifted_at_noon,
             0.165F * 135.45F * 0.4F / 255.0F + lifted_at_noon, 0.165F * 255.1875F * 0.4F / 255.0F + lifted_at_noon);

        const auto midnight = terrain::sunlight(steam, day, 0.0F, centre, 100.0F, 102, factors);
        same(midnight.colour, 1.33F * 140.5F * 0.4F / 255.0F, 1.33F * 120.9F * 0.4F / 255.0F,
             1.33F * 255.375F * 0.4F / 255.0F);
        const float lifted_at_midnight = 57.5F / 255.0F;
        same(midnight.ambient, 0.165F * 140.5F * 0.4F / 255.0F + lifted_at_midnight,
             0.165F * 120.9F * 0.4F / 255.0F + lifted_at_midnight,
             0.165F * 255.375F * 0.4F / 255.0F + lifted_at_midnight);
        CHECK(terrain::sunlight(steam, day, 24.0F, centre, 100.0F, 102, factors) == midnight);

        // Six hours either side of noon the day has a quarter and the sky three quarters.
        const auto evening = terrain::sunlight(steam, day, 18.0F, centre, 100.0F, 102, factors);
        same(evening.colour, 1.33F * (50.0F + 0.375F * 281.0F) * 0.4F / 255.0F,
             1.33F * (37.5F + 0.375F * 241.8F) * 0.4F / 255.0F, 1.33F * (63.75F + 0.375F * 510.75F) * 0.4F / 255.0F);
        CHECK(terrain::sunlight(steam, day, 6.0F, centre, 100.0F, 102, factors) == evening);
        const float less = 0.95F * 57.5F / 255.0F * 128.0F / 255.0F;
        const auto dusk = terrain::sunlight(steam, {0.0F, 0.0F, 128.0F}, 18.0F, {}, 100.0F, 102, {0.0F, 0.0F, 0.0F});
        same(dusk.ambient, less, less, less);
    }
    SUBCASE("what is the same for every object is computed once, and an object takes its share of it") {
        const auto sun = terrain::sun_of(collectors, day, 9.0F, factors);
        CHECK(sun.offset_per_radius == formats::Vec3{-4, 0, -4});
        CHECK(sun.offset == formats::Vec3{0, 4096, 0});
        CHECK(sun.range_per_radius == 32.0F);
        same(sun.colour, 1.33F * 200.0F / 255.0F, 1.33F * 150.0F / 255.0F, 1.33F);
        same(sun.ambient, 0.165F * 200.0F / 255.0F, 0.165F * 150.0F / 255.0F, 0.165F);
        CHECK(sun.ambient_boost_in_shade == doctest::Approx(0.5F * 32.0F / 255.0F));
        CHECK(sun.ambient_boost_by_light == doctest::Approx(0.125F));
        CHECK(terrain::sunlight(sun, centre, 100.0F, 102) == light);
        CHECK(terrain::sun_of(collectors, day, 0.0F, factors) == sun);

        const auto at_midnight = terrain::sun_of(steam, day, 0.0F, factors);
        CHECK(at_midnight.offset_per_radius == sun.offset_per_radius);
        same(at_midnight.colour, 1.33F * 140.5F / 255.0F, 1.33F * 120.9F / 255.0F, 1.33F * 255.375F / 255.0F);
        CHECK(at_midnight.ambient_boost_in_shade == doctest::Approx(32.0F / 255.0F));
        CHECK(at_midnight.ambient_boost_by_light == doctest::Approx(0.25F));
        CHECK(terrain::sun_of(steam, day, 12.0F, factors).ambient_boost_by_light == doctest::Approx(0.225F));

        // An object of zero radius in no shade, a thousand units up.
        const auto bare = terrain::sunlight(sun, {0, 1000, 0}, 0.0F, 255);
        CHECK(bare.position == formats::Vec3{0, 5096, 0});
        CHECK(bare.range == 1.0F);
        CHECK(bare.colour == sun.colour);
    }
    SUBCASE("the ambient boost never gives more than the full light") {
        const auto glare =
            terrain::sunlight(collectors, {0.0F, 0.0F, 2000.0F}, 9.0F, {}, 100.0F, 255, {0.0F, 0.0F, 0.0F});
        same(glare.ambient, 1.0F, 1.0F, 1.0F);
    }
}

TEST_CASE("a colour in daylight is truncated to an integer") {
    CHECK(terrain::in_daylight({117.859375F, 100.0F, 82.0F}, {160.0F, 160.0F, 176.0F}) ==
          std::array<float, 3>{73.0F, 62.0F, 56.0F});
    CHECK(terrain::in_daylight({200.0F, 0.0F, 255.0F}, {255.0F, 255.0F, 255.0F}) ==
          std::array<float, 3>{200.0F, 0.0F, 255.0F});
}

TEST_CASE("the red sky lies over the south-west of the overworld and brings its own fog") {
    CHECK(terrain::under_red_sky(0.0, 0.0));
    CHECK(terrain::under_red_sky(393215.0, 786431.0));
    CHECK_FALSE(terrain::under_red_sky(393216.0, 0.0));
    CHECK_FALSE(terrain::under_red_sky(0.0, 786432.0));

    data::SegmentSettings settings;
    settings.terrain = true;
    settings.water_texture = "sky.bmp";
    settings.view_distance = 106496.0F;
    settings.fog_colour = 7;
    settings.fog_start = 3072.0F;
    settings.fog_end = 10400.0F;
    settings.device_fog_start = 30720.0F;
    settings.device_fog_end = 106496.0F;

    const auto red = terrain::under_red_sky(settings);
    CHECK(red.fog_colour == 5);
    CHECK(red.fog_start == 2560.0F);
    CHECK(red.fog_end == 6540.0F);
    CHECK(red.device_fog_start == 25600.0F);
    CHECK(red.device_fog_end == 65400.0F);
    CHECK(red.terrain);
    CHECK(red.water_texture == "sky.bmp");
    CHECK(red.view_distance == 106496.0F);
}

TEST_CASE("under water the overworld's fog is that of rule 4, as near as each release has it") {
    data::SegmentSettings settings;
    settings.terrain = true;
    settings.view_distance = 106496.0F;
    settings.fog_colour = 0;
    settings.fog_start = 3072.0F;
    settings.fog_end = 10400.0F;
    settings.device_fog_start = 30720.0F;
    settings.device_fog_end = 106496.0F;

    const auto collectors = terrain::under_water(terrain::collectors_rules, settings);
    CHECK(collectors.fog_colour == 4);
    CHECK(collectors.fog_start == 0.0F);
    CHECK(collectors.fog_end == 640.0F);
    CHECK(collectors.device_fog_start == -7072.0F);
    CHECK(collectors.device_fog_end == 7072.0F);
    CHECK(collectors.terrain);
    CHECK(collectors.view_distance == 106496.0F);

    const auto steam = terrain::under_water(terrain::steam_rules, settings);
    CHECK(steam.fog_colour == 4);
    CHECK(steam.fog_start == 0.0F);
    CHECK(steam.fog_end == 1728.0F);
    CHECK(steam.device_fog_start == 0.0F);
    CHECK(steam.device_fog_end == 53248.0F);
}

TEST_CASE("the overworld's fog counts ten world units to one of the settings' on the ground") {
    data::SegmentSettings settings;
    settings.fog_start = 3072.0F;
    settings.fog_end = 10400.0F;
    settings.device_fog_start = 30720.0F;
    settings.device_fog_end = 106496.0F;
    const level::Colour haze{0.25F, 0.5F, 0.75F};
    CHECK(terrain::fog_of(settings, haze) == level::Fog{haze, 30720.0F, 104000.0F, 30720.0F, 106496.0F});
}

TEST_CASE("the fog of a longer view distance starts and ends as many times as far, in the same colour") {
    const level::Fog fog{{0.25F, 0.5F, 0.75F}, 25600.0F, 65400.0F, 25600.0F, 65400.0F};
    CHECK(terrain::stretched(fog, 4.0F) == level::Fog{fog.colour, 102400.0F, 261600.0F, 102400.0F, 261600.0F});
    CHECK(terrain::stretched(fog, 0.5F) == level::Fog{fog.colour, 12800.0F, 32700.0F, 12800.0F, 32700.0F});
    CHECK(terrain::stretched(fog, 1.0F) == fog);
}

TEST_CASE("the land has each block's ground where the block is, read once") {
    constexpr float side = formats::Terrain::block_size;
    constexpr std::size_t third_row_second_block = 2 * formats::Terrain::blocks_per_side + 1;
    std::vector<std::size_t> read;
    const terrain::Land land([&](std::size_t block) {
        read.push_back(block);
        if (block == 0) {
            throw std::runtime_error("it cannot be read");
        }
        auto tree = bare_tiles();
        tree.tiles[0].water = true;
        return terrain::Land::Block{sloping_grid(), tree};
    });
    CHECK(terrain::Land::block_at(side * 1.5, side * 2.1) == third_row_second_block);
    CHECK(terrain::Land::block_at(-5.0, 1e9) == 15 * formats::Terrain::blocks_per_side);

    CHECK(land.height_at(side + 7 * 1024.0, 2 * side + 12 * 1024.0) == double{height_at(7, 12)});
    CHECK(land.shade_at(128 + 7, 256 + 12) == shade_at(7, 12));
    CHECK(!land.shade_at(-1, 0));
    CHECK(!land.shade_at(0, 128 * 16));
    // The first tile's water is 500 over the ground and more.
    CHECK(land.under_water({side + 1024.0F, 400.0F, 2 * side + 1024.0F}));
    CHECK(!land.under_water({side + 1024.0F, 600.0F, 2 * side + 1024.0F}));
    CHECK(!land.under_water({side + 9 * 1024.0F, -400.0F, 2 * side + 1024.0F}));
    CHECK(read == std::vector{third_row_second_block});

    CHECK(land.height_at(1000.0, 1000.0) == 0.0);
    CHECK(!land.under_water({1000.0F, -10.0F, 1000.0F}));
    CHECK(read == std::vector<std::size_t>{third_row_second_block, 0});

    SUBCASE("a creature high over the ground is on a prop as long as the props are not there") {
        constexpr float max_step_height = 512.0F;
        const formats::Vec3 high{side + 1024.0F, 5000.0F, 2 * side + 1024.0F};
        const formats::Vec3 low{high.x, 500.0F, high.z};
        const auto ground = static_cast<float>(land.height_at(high.x, high.z));
        CHECK(land.floor_under(high, max_step_height, false) == 5000.0F);
        CHECK(land.floor_under(low, max_step_height, false) == ground);
        CHECK(land.floor_under(high, max_step_height, true) == ground);
    }
}
