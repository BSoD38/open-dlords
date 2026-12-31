#include "game_data.h"
#include "installs.h"

#include "engine/data/body_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/formats/terrain_files.h"
#include "engine/level/props.h"
#include "engine/model/drawable.h"
#include "engine/model/world_transform.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/scenery.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

RELEASE_TEST_CASE("game data: the sky has its textures, and the levels of eight segments lie under it") {
    using odl::data::SegmentLevel;
    using odl::data::SegmentTable;
    namespace sky = odl::sky;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto images = [&](const std::string& name) {
            return AlTexture::parse(read_file(game_file(root, name)));
        };
        const auto moon = images("moon\\.al4");
        CHECK(moon.frames.size() > sky::moon_phase);
        CHECK(moon.width == 128);
        CHECK(moon.height == 128);
        CHECK(moon.frame_as_image(sky::moon_phase).has_alpha);
        // The red sky's cloud textures are as large as the others, so a cloud keeps its size under both.
        for (const std::string kind : {"cloud", "firecloud"}) {
            CAPTURE(kind);
            const auto large = images(kind + "-lg\\.al8");
            const auto small = images(kind + "-sm\\.al8");
            CHECK(large.frames.size() == 1);
            CHECK(small.frames.size() == 1);
            CHECK(large.width == 512);
            CHECK(large.height == 512);
            CHECK(small.width == 256);
            CHECK(small.height == 256);
            CHECK(large.frame_as_image(0).has_alpha);
            CHECK(small.frame_as_image(0).has_alpha);
        }

        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        std::vector<std::size_t> under_the_sky;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            CAPTURE(number);
            const auto& segment = table.segment(number);
            const bool first_is = sky::over_level(table, number, 1);
            if (first_is) {
                under_the_sky.push_back(number);
            }
            for (std::size_t level = 1; level <= segment.levels.size(); ++level) {
                CAPTURE(level);
                const bool is = sky::over_level(table, number, level);
                CHECK(is == (first_is && (number != 46 || level == 1)));
                if (!is) {
                    continue;
                }
                const auto& placed = segment.levels[level - 1];
                CHECK_FALSE(placed.settings);
                // The whole of the level lies where the Collector's Edition takes the sky for
                // the red one: it shows neither moon nor stars over any of them.
                const double east = double{SegmentLevel::cell_size} * (placed.x + placed.min_x + placed.width);
                const double north = double{SegmentLevel::cell_size} * (placed.z + placed.min_z + placed.depth);
                CHECK(sky::under_red_sky(sky::collectors_rules, number, east, north));
                CHECK_FALSE(sky::under_red_sky(sky::steam_rules, number, east, north));
                CHECK_FALSE(sky::clouds_of_the_red_sky(number, east, north));
            }
        }
        CHECK(under_the_sky == std::vector<std::size_t>{15, 36, 37, 39, 40, 41, 43, 46});
        CHECK_FALSE(sky::over_level(table, 0, 1));
    }
}

RELEASE_TEST_CASE("game data: the terrain files parse and agree with each other") {
    using odl::data::SegmentTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        CHECK((*directory != root) == steam);
        const TerrainFiles terrain(*directory);

        const auto& textures = terrain.textures().textures;
        CHECK(textures.size() == (steam ? 659 : 674));
        for (std::size_t i = 0; i < textures.size(); ++i) {
            CHECK(textures[i].offset == TerrainTextureIndex::size + i * TerrainTextureIndex::texture_bytes);
        }
        CHECK(fs::file_size(*find_file_ignoring_case(*directory, "TERRDATA.TEX")) ==
              TerrainTextureIndex::size + textures.size() * TerrainTextureIndex::texture_bytes);

        struct Edges {
            std::vector<float> west, east, south, north;
        };
        std::vector<Edges> edges(Terrain::block_count);
        float lowest = 1.0e30F;
        float highest = -1.0e30F;
        std::size_t water_tiles = 0;
        std::size_t road_tiles = 0;
        std::size_t tiles_kept_fine = 0;
        std::size_t texture_of_other_ground = 0;
        std::size_t props = 0;
        std::size_t sprites = 0;
        std::set<std::int16_t> sprite_kinds;
        std::size_t wrong_highest = 0;
        std::size_t objects_outside_their_block = 0;
        std::size_t odd_objects = 0;
        std::size_t tiles_without_texture = 0;
        std::size_t dry_water_tiles = 0;
        std::size_t wet_tiles_without_water = 0;

        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            const auto grid = terrain.grid(block);
            for (const auto& point : grid.points) {
                lowest = std::min(lowest, point.height);
                highest = std::max(highest, point.height);
            }
            for (std::size_t i = 0; i < Terrain::points_per_side; ++i) {
                edges[block].west.push_back(grid.at(0, i).height);
                edges[block].east.push_back(grid.at(Terrain::cells_per_block, i).height);
                edges[block].south.push_back(grid.at(i, 0).height);
                edges[block].north.push_back(grid.at(i, Terrain::cells_per_block).height);
            }

            const auto tree = terrain.quadtree(block);
            for (std::size_t level = 0; level < TerrainQuadtree::level_count; ++level) {
                const std::size_t half = std::size_t{1} << level;
                for (std::size_t z = 0; z < TerrainQuadtree::nodes_per_side(level); ++z) {
                    for (std::size_t x = 0; x < TerrainQuadtree::nodes_per_side(level); ++x) {
                        float top = -1.0e30F;
                        for (std::size_t dz = 0; dz <= 2; ++dz) {
                            for (std::size_t dx = 0; dx <= 2; ++dx) {
                                top = std::max(top, grid.at((2 * x + dx) * half, (2 * z + dz) * half).height);
                            }
                        }
                        wrong_highest += tree.node(level, x, z).highest == top ? 0 : 1;
                    }
                }
            }
            for (std::size_t z = 0; z < TerrainQuadtree::tiles_per_side; ++z) {
                for (std::size_t x = 0; x < TerrainQuadtree::tiles_per_side; ++x) {
                    const auto& tile = tree.tile(x, z);
                    if (tile.texture >= textures.size()) {
                        ++tiles_without_texture;
                        continue;
                    }
                    texture_of_other_ground += tile.ground_of_texture() == textures[tile.texture].ground ? 0 : 1;
                    road_tiles += tile.road ? 1 : 0;
                    bool wet = false;
                    for (const std::size_t dz : {0, 2}) {
                        for (const std::size_t dx : {0, 2}) {
                            const auto& corner = grid.at(2 * x + dx, 2 * z + dz);
                            wet = wet || corner.water_height > corner.height;
                        }
                    }
                    water_tiles += tile.water ? 1 : 0;
                    dry_water_tiles += tile.water && !wet ? 1 : 0;
                    wet_tiles_without_water += wet && !tile.water ? 1 : 0;
                }
            }
            tiles_kept_fine += static_cast<std::size_t>(std::count(tree.always_tiles.begin(), tree.always_tiles.end(), true));

            const float west = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float south = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            for (const auto& object : terrain.objects(block)) {
                const auto& at = object.position;
                const bool inside = at.x >= west && at.x < west + Terrain::block_size && at.z >= south &&
                                    at.z < south + Terrain::block_size;
                objects_outside_their_block += inside ? 0 : 1;
                bool usual = object.angles.x == 0.0F && object.angles.z == 0.0F && object.scale > 0.25F &&
                             object.scale < 4.0F;
                if (object.kind == TerrainObject::Kind::Sprite) {
                    ++sprites;
                    sprite_kinds.insert(object.number);
                    usual = usual && at.y == 0.0F && object.angles.y == 0.0F && !object.marked;
                } else {
                    ++props;
                    usual = usual && object.angles.y >= 0.0F && object.angles.y < Terrain::angle_units_per_turn;
                }
                odd_objects += usual ? 0 : 1;
            }
        }

        CHECK(lowest == terrain.grid_header().lowest);
        CHECK(highest == terrain.grid_header().highest);
        CHECK(lowest == (steam ? -48748.01171875F : -45792.48046875F));
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            if (block % Terrain::blocks_per_side + 1 < Terrain::blocks_per_side) {
                CHECK(edges[block].east == edges[block + 1].west);
            }
            if (block + Terrain::blocks_per_side < Terrain::block_count) {
                CHECK(edges[block].north == edges[block + Terrain::blocks_per_side].south);
            }
        }
        CHECK(wrong_highest == 0);
        CHECK(water_tiles == 97423);
        CHECK(road_tiles == 12688);
        CHECK(tiles_kept_fine == 30909);
        // The water flag and the water heights are two things: the surface lies above the ground at a
        // corner of most flagged tiles and of few others.
        CHECK(dry_water_tiles < water_tiles / 8);
        CHECK(wet_tiles_without_water < 5000);
        // A few hundred tiles have a texture whose grounds are not theirs.
        CHECK(texture_of_other_ground < 1000);
        CHECK(tiles_without_texture == 0);
        CHECK(objects_outside_their_block == 0);
        // Sprites are unrotated and on the ground; props are rotated about the vertical axis only.
        CHECK(odd_objects == 0);
        CHECK(props == (steam ? 32040 : 37973));
        CHECK(sprites == (steam ? 1147148 : 1010990));
        CHECK(sprite_kinds == std::set<std::int16_t>{6, 8, 9, 10, 11, 12, 13, 14, 24, 25, 26, 27, 28});

        const auto placements = terrain.placements();
        REQUIRE(placements.size() == 910);
        std::map<TerrainPlacement::Kind, std::size_t> by_kind;
        for (std::size_t i = 0; i < placements.size(); ++i) {
            CAPTURE(i);
            const auto& placement = placements[i];
            ++by_kind[placement.kind];
            CHECK(placement.id == static_cast<std::int32_t>(i) + 1);
            CHECK((placement.flags & TerrainPlacement::Present) != 0);
            CHECK((placement.flags & ~0x23) == 0);
            CHECK(placement.saved_state == -1);
            CHECK(placement.position.x >= 0.0F);
            CHECK(placement.position.x < Terrain::block_size * Terrain::blocks_per_side);
            CHECK(placement.position.z >= 0.0F);
            CHECK(placement.position.z < Terrain::block_size * Terrain::blocks_per_side);
            if (placement.kind != TerrainPlacement::Kind::Monster) {
                CHECK(placement.spawn_option == 0);
                CHECK(placement.spawn_flags == 0);
            }
        }
        CHECK(by_kind[TerrainPlacement::Kind::Prop] == 809);
        CHECK(by_kind[TerrainPlacement::Kind::Item] == 6);
        CHECK(by_kind[TerrainPlacement::Kind::Monster] == 95);

        // A texture of one ground is that ground's bitmap, with the colours truncated to RGB565.
        const auto bitmap_folder = find_file_ignoring_case(root, "terrtex_tf");
        REQUIRE(bitmap_folder);
        const auto bitmap_path = find_file_ignoring_case(*bitmap_folder, "terraintexture91.bmp");
        REQUIRE(bitmap_path);
        const auto bitmap = read_file(*bitmap_path);
        const auto uniform = std::find_if(textures.begin(), textures.end(), [](const auto& entry) {
            return entry.ground == std::array<std::uint8_t, 4>{10, 10, 10, 10};
        });
        REQUIRE(uniform != textures.end());
        const auto texture = terrain.texture(static_cast<std::size_t>(uniform - textures.begin()));
        constexpr std::size_t bitmap_header = 54;
        constexpr std::size_t side = TerrainTextureIndex::texture_size;
        REQUIRE(bitmap.size() >= bitmap_header + side * side * 3);
        std::size_t other_pixels = 0;
        for (std::size_t y = 0; y < side; ++y) {
            for (std::size_t x = 0; x < side; ++x) {
                // A BMP stores its rows bottom-up.
                const auto* bgr = &bitmap[bitmap_header + ((side - 1 - y) * side + x) * 3];
                const auto word = static_cast<std::uint16_t>(((std::to_integer<unsigned>(bgr[2]) >> 3) << 11) |
                                                             ((std::to_integer<unsigned>(bgr[1]) >> 2) << 5) |
                                                             (std::to_integer<unsigned>(bgr[0]) >> 3));
                other_pixels += texture.pixels[y * side + x] == word ? 0 : 1;
            }
        }
        CHECK(other_pixels == 0);
    }
}

RELEASE_TEST_CASE("game data: every block of the overworld builds a ground mesh, with the game's roads, water and "
                  "noise") {
    using odl::terrain::GroundMesh;
    using odl::terrain::GroundPoint;
    const auto in_folder = [](const fs::path& root, std::string_view folder, std::string_view name) {
        const auto found = find_file_ignoring_case(root, folder);
        REQUIRE(found);
        const auto file = find_file_ignoring_case(*found, name);
        REQUIRE(file);
        return read_file(*file);
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);

        // Its dimensions divide a block's, so the noise of a point is the same counted from the
        // block's corner as from the corner of the blocks the game holds.
        const auto noise = read_indexed_bmp(in_folder(root, "terrmap", "RGBBUMPMAP.BMP"));
        CHECK(noise.width == 64);
        CHECK(noise.height == 64);
        const auto roads = AlTexture::parse(in_folder(root, "roadway", "roadway.al8"));
        CHECK(roads.frames.size() == TerrainQuadtree::road_pieces);
        CHECK(roads.width == 256);
        CHECK(roads.height == 256);

        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);
        const auto texture_count = terrain.textures().textures.size();
        std::size_t road_tiles = 0;
        std::size_t sheets = 0;
        std::size_t level_water_quads = 0;
        std::size_t out_of_place = 0;
        std::set<std::uint16_t> pieces;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            const auto quadtree = terrain.quadtree(block);
            const auto mesh = odl::terrain::build_ground(terrain.grid(block), quadtree, noise);
            REQUIRE(mesh.points.size() == Terrain::points_per_side * Terrain::points_per_side);
            REQUIRE(mesh.water.size() % GroundMesh::vertices_per_water_quad == 0);
            road_tiles += mesh.road_tiles;
            sheets += mesh.water.size() / GroundMesh::vertices_per_water_quad;
            for (std::size_t z = 0; z < TerrainQuadtree::tiles_per_side; ++z) {
                for (std::size_t x = 0; x < TerrainQuadtree::tiles_per_side; ++x) {
                    const auto& covered = mesh.tile(x, z);
                    const auto& tile = quadtree.tile(x, z);
                    const bool as_the_file = covered.texture == tile.texture && covered.texture < texture_count &&
                                             (covered.orientation & 7) ==
                                                 GroundPoint::orientation_of(tile.quarter_turns, tile.flipped);
                    out_of_place += as_the_file ? 0 : 1;
                    if (covered.road != GroundPoint::no_road) {
                        pieces.insert(covered.road);
                    }
                }
            }
            for (std::size_t sheet = 0; sheet < mesh.water.size(); sheet += GroundMesh::vertices_per_water_quad) {
                const float height = mesh.water[sheet].position.y;
                level_water_quads += std::all_of(mesh.water.begin() + static_cast<std::ptrdiff_t>(sheet),
                                                 mesh.water.begin() + static_cast<std::ptrdiff_t>(sheet + 4),
                                                 [height](const auto& corner) { return corner.position.y == height; })
                                    ? 1
                                    : 0;
            }
        }
        CHECK(road_tiles == 12688);
        CHECK(sheets == 97423);
        CHECK(out_of_place == 0);
        CHECK(pieces.size() == TerrainQuadtree::road_pieces);
        CHECK(*pieces.rbegin() == TerrainQuadtree::road_pieces - 1);
        // The water of the overworld slopes with the ground: hardly a water quad has its corners
        // at one height.
        CHECK(level_water_quads == (steam ? 615 : 0));
    }
}

TEST_CASE("game data: the imported sprite kinds name image files of the game and cover the terrain's sprites") {
    using odl::data::SpriteKind;
    using odl::data::SpriteKindTable;
    std::vector<SpriteKindTable> tables;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = SpriteKindTable::parse(read_file(imported / SpriteKindTable::file_name));
        REQUIRE(table.kinds.size() == (is_steam_edition(root) ? 43 : 30));
        CHECK(table.kind(0) == SpriteKind{"FERNA_256.BMP", 5.0F, 1.0F});
        CHECK(table.kind(9) == SpriteKind{"FLOWERSA.AL8", 768.0F, 0.35F});
        CHECK(table.kind(29) == SpriteKind{"TREANTA.AL8", 1024.0F, 1.0F});

        const auto folder = find_file_ignoring_case(root, "sprites");
        REQUIRE(folder);
        for (const auto& kind : table.kinds) {
            CAPTURE(kind.file);
            const auto image = find_file_ignoring_case(*folder, kind.file);
            REQUIRE(image);
            if (kind.file.ends_with(".AL8")) {
                const auto texture = AlTexture::parse(read_file(*image));
                CHECK(texture.frames.size() == 1);
                CHECK(texture.height >= texture.width);
            }
        }

        const auto terrain_directory = TerrainFiles::find(root);
        REQUIRE(terrain_directory);
        const TerrainFiles terrain(*terrain_directory);
        std::set<std::int16_t> used;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            for (const auto& object : terrain.objects(block)) {
                if (object.kind == TerrainObject::Kind::Sprite) {
                    used.insert(object.number);
                }
            }
        }
        for (const auto number : used) {
            CAPTURE(number);
            REQUIRE(number >= 0);
            const auto& kind = table.kind(static_cast<std::size_t>(number));
            CHECK(kind.file.ends_with(".AL8"));
            // Sizes in world units; the kinds with .BMP images have sizes of a few units.
            CHECK(kind.size >= 768.0F);
        }
        tables.push_back(table);
    }
    if (tables.size() == 2) {
        // The Steam release only adds kinds.
        CHECK(std::equal(tables[0].kinds.begin(), tables[0].kinds.end(), tables[1].kinds.begin()));
    }
}

RELEASE_TEST_CASE("game data: the overworld's ground cover is made of every sprite of its blocks, placed on the "
                  "ground") {
    using odl::data::SpriteKindTable;
    using odl::terrain::Cover;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& rules = steam ? odl::terrain::steam_rules : odl::terrain::collectors_rules;
        const auto table = SpriteKindTable::parse(read_file(imported_from(root) / SpriteKindTable::file_name));
        const auto folder = find_file_ignoring_case(root, "sprites");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::map<std::size_t, std::pair<std::uint32_t, std::uint32_t>> sizes;
        const auto height_per_width = [&](std::size_t kind) -> std::optional<std::uint32_t> {
            auto found = sizes.find(kind);
            if (found == sizes.end()) {
                const auto file = find_file_ignoring_case(*folder, table.kind(kind).file);
                REQUIRE(file);
                const auto image = AlTexture::parse(read_file(*file)).frame_as_image(0);
                found = sizes.emplace(kind, std::pair{image.width, image.height}).first;
            }
            return found->second.second / found->second.first;
        };
        const odl::terrain::ShadeAt everywhere = [](std::int32_t, std::int32_t) {
            return std::optional<std::uint8_t>(255);
        };

        std::size_t sprites = 0;
        std::size_t mirrored = 0;
        std::size_t max_per_cell = 0;
        std::size_t blocks_with_cover = 0;
        float widest = 0.0F;
        float highest = 0.0F;
        std::set<std::uint16_t> kinds;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const auto grid = terrain.grid(block);
            const auto objects = terrain.objects(block);
            const auto cover = odl::terrain::cover_of(objects, block, grid, {table.kinds, height_per_width}, everywhere,
                                                      rules);
            CHECK(cover.refused == 0);
            CHECK(cover.without_texture == 0);
            sprites += cover.sprites.size();
            blocks_with_cover += cover.sprites.empty() ? 0 : 1;
            const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            std::map<std::pair<int, int>, std::size_t> by_square;
            auto made = cover.sprites.begin();
            for (const auto& object : objects) {
                if (object.kind != TerrainObject::Kind::Sprite) {
                    continue;
                }
                REQUIRE(made != cover.sprites.end());
                const auto& sprite = *made++;
                kinds.insert(sprite.kind);
                mirrored += sprite.mirrored ? 1 : 0;
                widest = std::max(widest, sprite.width);
                highest = std::max(highest, sprite.height);
                // The file leaves the height of every sprite to the game.
                CHECK(object.position.y == 0.0F);
                CHECK(sprite.width > 0.0F);
                CHECK(sprite.height >= sprite.width);
                const float ground =
                    odl::terrain::height_at(grid, sprite.position.x - corner_x, sprite.position.z - corner_z);
                CHECK(sprite.position.y == ground + sprite.height * 0.5F);
                const auto square = std::pair{static_cast<int>(sprite.position.x / Cover::cell_size),
                                              static_cast<int>(sprite.position.z / Cover::cell_size)};
                max_per_cell = std::max(max_per_cell, ++by_square[square]);
            }
            CHECK(made == cover.sprites.end());
        }
        CHECK(sprites == (steam ? 1147148 : 1010990));
        CHECK(blocks_with_cover == (steam ? 235 : 236));
        // Fewer than the release lets a cell hold, and on Steam more than the other release would.
        CHECK(max_per_cell == (steam ? 65 : 43));
        CHECK(max_per_cell <= rules.cover_per_cell);
        CHECK(mirrored * 2 > sprites * 9 / 10);
        CHECK(mirrored * 2 < sprites);
        CHECK(widest <= 2048.0F);
        CHECK(highest <= 2048.0F);
        CHECK(kinds == std::set<std::uint16_t>{6, 8, 9, 10, 11, 12, 13, 14, 24, 25, 26, 27, 28});
        for (const auto kind : kinds) {
            CAPTURE(kind);
            const auto& [width, height] = sizes.at(kind);
            if (kind == 9 || kind == 10) {
                CHECK(height == 2 * width);
            } else if (kind == 26) {
                // Not twice as high as wide by five rows, so the game makes its sprites as high as wide.
                CHECK(width == 128);
                CHECK(height == 251);
            } else {
                CHECK(height == width);
            }
            CHECK(table.kind(kind).sway > 0.0F);
            CHECK(table.kind(kind).sway <= 1.0F);
        }
    }
}

RELEASE_TEST_CASE("game data: every prop of the overworld's scenery is made, placed on the ground or sunk into it") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    using odl::terrain::ShadeAt;
    constexpr std::size_t large_bush = 17;
    constexpr std::size_t cells = Terrain::blocks_per_side * Terrain::cells_per_block;
    constexpr std::array<float, 3> white{255.0F, 255.0F, 255.0F};
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::vector<TerrainGrid> grids;
        std::vector<std::uint8_t> shades(cells * cells);
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            grids.push_back(terrain.grid(block));
            const auto first_x = block % Terrain::blocks_per_side * Terrain::cells_per_block;
            const auto first_z = block / Terrain::blocks_per_side * Terrain::cells_per_block;
            for (std::size_t z = 0; z < Terrain::cells_per_block; ++z) {
                for (std::size_t x = 0; x < Terrain::cells_per_block; ++x) {
                    shades[(first_z + z) * cells + first_x + x] = grids.back().at(x, z).shade;
                }
            }
        }
        const ShadeAt shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
            const auto last = static_cast<std::int32_t>(cells) - 1;
            if (x < 0 || z < 0 || x > last || z > last) {
                return std::nullopt;
            }
            return shades[static_cast<std::size_t>(z) * cells + static_cast<std::size_t>(x)];
        };
        std::map<std::size_t, std::vector<Vec3>> bounds_vertices;
        const auto measure = [&](std::size_t model) -> const std::vector<Vec3>* {
            auto found = bounds_vertices.find(model);
            if (found == bounds_vertices.end()) {
                const auto drawable = prop_drawable(*folder, models, model);
                auto vertices = odl::level::bounds_vertices(drawable, drawable.initial_pose());
                found = bounds_vertices.emplace(model, std::move(vertices)).first;
            }
            return &found->second;
        };

        const auto lights = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const odl::terrain::SceneryTables tables{kinds,
                                                 models,
                                                 measure,
                                                 lights.outdoors_lit_by_their_models,
                                                 lights.outdoors_without_highlight,
                                                 &lights,
                                                 [](std::size_t, std::string_view) { return std::optional<Vec3>(); }};
        std::size_t props = 0;
        std::size_t set_on_the_ground = 0;
        std::size_t without_highlight = 0;
        std::size_t widened = 0;
        std::size_t at_half_scale = 0;
        float least_sunk = std::numeric_limits<float>::max();
        float least_light = 1.0F;
        std::set<std::size_t> kinds_placed;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const auto objects = terrain.objects(block);
            const auto scenery =
                odl::terrain::scenery_of(objects, block, grids[block], tables, shade_at,
                                         steam ? odl::terrain::steam_rules : odl::terrain::collectors_rules);
            CHECK(scenery.refused == 0);
            CHECK(scenery.without_model == 0);
            // Nothing of the scenery carries a light, or is lit by the numbers of its model.
            CHECK(scenery.lights.empty());
            props += scenery.props.size();
            const Vec3 corner{static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size, 0.0F,
                              static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size};
            auto made = scenery.props.begin();
            for (const auto& object : objects) {
                if (object.kind != TerrainObject::Kind::Prop) {
                    continue;
                }
                const auto& prop = *made++;
                kinds_placed.insert(prop.kind);
                widened += prop.widening > 1.0F;
                at_half_scale += object.scale != 0.5F &&
                                 prop.transform == odl::model::world_transform(prop.position, object.angles,
                                                                               models.models[prop.model].scale * 0.5F);
                const float ground = odl::terrain::height_at(grids[block], object.position.x - corner.x,
                                                             object.position.z - corner.z);
                if (object.position.y == 0.0F) {
                    ++set_on_the_ground;
                    CHECK(prop.position.y == ground);
                } else {
                    CHECK(prop.position.y == object.position.y);
                    least_sunk = std::min(least_sunk, ground - object.position.y);
                }
                CHECK(prop.radius > 0.0F);
                if (prop.kind == large_bush) {
                    CHECK(prop.radius == 8192.0F);
                }
                CHECK_FALSE(prop.factors.has_value());
                without_highlight += prop.without_highlight;
                // The ground under the centre of its bounding sphere, where that is over its block.
                const float under_x = prop.centre.x - corner.x;
                const float under_z = prop.centre.z - corner.z;
                if (under_x >= 0.0F && under_z >= 0.0F && under_x < Terrain::block_size &&
                    under_z < Terrain::block_size) {
                    CHECK(prop.ground == odl::terrain::height_at(grids[block], under_x, under_z));
                }
                const auto sun = odl::terrain::sunlight(odl::terrain::collectors_rules, white, 12.0F, prop.centre,
                                                        prop.radius, prop.shade, {1.0F, 0.0F, 0.0F});
                const float away = std::hypot(sun.position.x - prop.centre.x, sun.position.y - prop.centre.y,
                                              sun.position.z - prop.centre.z);
                least_light = std::min(least_light, 1.0F - away / sun.range);
            }
        }
        CHECK(props == (steam ? 32040 : 37973));
        CHECK(set_on_the_ground == (steam ? 17652 : 19222));
        // Of kinds that a light with a specular highlight gives none.
        CHECK(without_highlight == (steam ? 10828 : 15906));
        CHECK(least_sunk == doctest::Approx(128.0F).epsilon(0.001));
        // The Steam release's trees are larger, and so wider. Its one place has a fern and a tree.
        CHECK(widened == (steam ? 5766 : 0));
        CHECK(at_half_scale == (steam ? 2 : 0));
        CHECK(kinds_placed.size() == 36);
        CHECK(bounds_vertices.size() == 36);
        // Nothing of the scenery plays an animation.
        CHECK(std::ranges::all_of(bounds_vertices, [&](const auto& model) {
            return models.models[model.first].animations.empty();
        }));
        // Sunlight reaches the centre of every prop, the small ones least.
        CHECK(least_light == doctest::Approx(0.46).epsilon(0.03));
    }
}

RELEASE_TEST_CASE("game data: the props placed on the overworld are made in the blocks containing them, at their own "
                  "height") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::formats::TerrainPlacement;
    using odl::model::Drawable;
    using odl::terrain::ShadeAt;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto lights = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::vector<TerrainGrid> grids;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            grids.push_back(terrain.grid(block));
        }
        const ShadeAt shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
            constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
            constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);
            if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
                return std::nullopt;
            }
            return grids[static_cast<std::size_t>(z / cells * side + x / cells)]
                .at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells))
                .shade;
        };
        std::map<std::size_t, std::vector<Vec3>> bounds_vertices;
        std::size_t models_with_animations = 0;
        std::size_t models_that_move = 0;
        const auto measure = [&](std::size_t model) -> const std::vector<Vec3>* {
            auto found = bounds_vertices.find(model);
            if (found == bounds_vertices.end()) {
                const auto drawable = prop_drawable(*folder, models, model);
                models_with_animations += !models.models[model].animations.empty();
                models_that_move += drawable.animation && !drawable.animation->still();
                auto vertices = odl::level::bounds_vertices(drawable, drawable.initial_pose());
                found = bounds_vertices.emplace(model, std::move(vertices)).first;
            }
            return &found->second;
        };

        const auto placements = terrain.placements();
        CHECK(odl::terrain::BlockSource::reading(terrain).placements == placements);
        std::multiset<std::array<float, 3>> to_make;
        for (const auto& placement : placements) {
            if (placement.kind == TerrainPlacement::Kind::Prop && (placement.flags & TerrainPlacement::Present) != 0 &&
                (placement.flags & TerrainPlacement::Gone) == 0) {
                to_make.insert({placement.position.x, placement.position.y, placement.position.z});
            }
        }
        CHECK(to_make.size() == 809);

        std::map<std::pair<std::size_t, std::string>, std::optional<Vec3>> bones;
        const auto bone_position = [&](std::size_t model, std::string_view bone) {
            auto found = bones.find({model, std::string(bone)});
            if (found == bones.end()) {
                const auto drawable = prop_drawable(*folder, models, model);
                found = bones.emplace(std::pair(model, std::string(bone)),
                                      drawable.bone_position(drawable.initial_pose(), bone)).first;
            }
            return found->second;
        };
        const odl::terrain::SceneryTables tables{kinds,
                                                 models,
                                                 measure,
                                                 lights.outdoors_lit_by_their_models,
                                                 lights.outdoors_without_highlight,
                                                 &lights,
                                                 bone_position};
        std::multiset<std::array<float, 3>> made;
        std::size_t carried = 0;
        std::size_t emitters = 0;
        std::size_t blocks_with_lights = 0;
        std::size_t without_highlight = 0;
        float shortest_range = std::numeric_limits<float>::max();
        float longest_range = 0.0F;
        float farthest_from_its_block = 0.0F;
        std::size_t switched_off = 0;
        std::size_t blocks_with_some = 0;
        std::size_t lit_by_their_models = 0;
        std::size_t under_the_ground = 0;
        std::size_t large = 0;
        float highest = 0.0F;
        float deepest = 0.0F;
        std::set<std::uint16_t> kinds_made;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const auto placed = odl::terrain::placed_scenery_of(placements, block, grids[block], tables, shade_at);
            CHECK(placed.refused == 0);
            CHECK(placed.without_model == 0);
            switched_off += placed.switched_off;
            blocks_with_some += !placed.props.empty();
            const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            carried += placed.lights.size();
            emitters += placed.emitters.size();
            blocks_with_lights += !placed.lights.empty();
            for (const auto& light : placed.lights) {
                shortest_range = std::min(shortest_range, light.range);
                longest_range = std::max(longest_range, light.range);
                CHECK_FALSE(light.special);
                const float outside_x = std::max({corner_x - light.position.x,
                                                  light.position.x - corner_x - Terrain::block_size, 0.0F});
                const float outside_z = std::max({corner_z - light.position.z,
                                                  light.position.z - corner_z - Terrain::block_size, 0.0F});
                farthest_from_its_block = std::max({farthest_from_its_block, outside_x, outside_z});
            }
            for (const auto& prop : placed.props) {
                made.insert({prop.position.x, prop.position.y, prop.position.z});
                kinds_made.insert(prop.kind);
                CHECK(prop.radius > 0.0F);
                large += prop.radius >= 4096.0F;
                const float over = prop.position.y - odl::terrain::height_at(grids[block], prop.position.x - corner_x,
                                                                             prop.position.z - corner_z);
                under_the_ground += over < 0.0F;
                highest = std::max(highest, over);
                deepest = std::min(deepest, over);
                if (prop.factors) {
                    ++lit_by_their_models;
                    // The pieces of one town's wall and gates, which have no specular highlight.
                    CHECK(*prop.factors == odl::data::LightFactors{1.33F, 0.0F, 0.5F});
                }
                without_highlight += prop.without_highlight;
            }
        }
        CHECK(switched_off == 5);
        CHECK(made.size() == 804);
        // Each is made once, where the file has it: none is left to the game to set on the ground.
        CHECK(std::ranges::includes(to_make, made));
        CHECK(blocks_with_some == 124);
        CHECK(kinds_made.size() == 206);
        CHECK(bounds_vertices.size() == 205);
        CHECK(models_with_animations == 15);
        // The models that their starting animation moves.
        CHECK(models_that_move == 10);
        CHECK(lit_by_their_models == 38);
        // The lights that the props carry: the Steam release has its camp fires besides.
        CHECK(carried == (steam ? 109 : 89));
        CHECK(emitters == 112);
        CHECK(blocks_with_lights == (steam ? 39 : 24));
        CHECK(shortest_range == 2560.0F);
        CHECK(longest_range == 8192.0F);
        CHECK(farthest_from_its_block == 0.0F);
        // The bones of the lights and of the emitters, by model.
        CHECK(bones.size() == (steam ? 12 : 11));
        CHECK(std::ranges::none_of(bones, [](const auto& bone) { return !bone.second; }));
        CHECK(without_highlight == 31);
        // Buildings stand with their feet in the ground, which is not the same in the two releases,
        // and what is in them stands on their floors.
        CHECK(under_the_ground == (steam ? 521 : 512));
        CHECK(highest == doctest::Approx(steam ? 19372.0F : 19167.5F).epsilon(0.001));
        CHECK(deepest == doctest::Approx(steam ? -8409.3F : -7990.1F).epsilon(0.001));
        // Those with a bounding sphere of 4096 world units or more in radius, which the game
        // draws from farther off.
        CHECK(large == 378);
    }
}

RELEASE_TEST_CASE("game data: the monsters placed on the overworld stand on its ground, the items at a height of their "
                  "own") {
    using odl::data::BodyTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    using odl::formats::TerrainPlacement;
    using odl::model::Drawable;
    using odl::terrain::ShadeAt;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);

        std::vector<TerrainGrid> grids;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            grids.push_back(terrain.grid(block));
        }
        const ShadeAt shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
            constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
            constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);
            if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
                return std::nullopt;
            }
            return grids[static_cast<std::size_t>(z / cells * side + x / cells)]
                .at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells))
                .shade;
        };
        using BoundsVertices = std::map<std::size_t, std::vector<Vec3>>;
        const auto measuring = [&](BoundsVertices& bounds_vertices, auto file_of) {
            return [&bounds_vertices, &folder, file_of](std::size_t number) -> const std::vector<Vec3>* {
                auto found = bounds_vertices.find(number);
                if (found == bounds_vertices.end()) {
                    const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(file_of(number)));
                    REQUIRE(file);
                    const auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
                    auto vertices = odl::level::bounds_vertices(drawable, drawable.initial_pose());
                    found = bounds_vertices.emplace(number, std::move(vertices)).first;
                }
                return &found->second;
            };
        };
        BoundsVertices body_types_measured;
        BoundsVertices item_models_measured;
        const odl::terrain::MonsterTables monster_tables{
            monsters, bodies,
            measuring(body_types_measured,
                      [&](std::size_t body_type) { return bodies.body_type(body_type).model.file; })};
        const odl::terrain::ItemTables item_tables{
            items, item_models,
            measuring(item_models_measured, [&](std::size_t model) { return item_models.find(model)->file; })};

        const auto placements = terrain.placements();
        std::size_t monsters_to_make = 0;
        std::size_t items_to_make = 0;
        for (const auto& placement : placements) {
            const bool made = (placement.flags & TerrainPlacement::Present) != 0 &&
                              (placement.flags & TerrainPlacement::Gone) == 0;
            monsters_to_make += made && placement.kind == TerrainPlacement::Kind::Monster;
            items_to_make += made && placement.kind == TerrainPlacement::Kind::Item;
        }
        CHECK(monsters_to_make == 95);
        CHECK(items_to_make == 6);

        std::size_t made = 0;
        std::size_t unseen = 0;
        std::size_t on_the_ground = 0;
        std::size_t under_the_ground = 0;
        std::size_t blocks_with_monsters = 0;
        std::size_t ground_count = 0;
        float lowest_item = std::numeric_limits<float>::max();
        float highest_item = std::numeric_limits<float>::lowest();
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            CAPTURE(block);
            const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
            const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
            const auto cover_view = [&](const Vec3& position) {
                return position.y -
                       odl::terrain::height_at(grids[block], position.x - corner_x, position.z - corner_z);
            };
            const auto there = odl::terrain::placed_monsters_of(placements, block, grids[block], monster_tables,
                                                                shade_at);
            CHECK(there.refused == 0);
            CHECK(there.without_model == 0);
            unseen += there.unseen;
            blocks_with_monsters += !there.monsters.empty();
            for (const auto& monster : there.monsters) {
                ++made;
                CHECK(monster.radius > 0.0F);
                const float over = cover_view(monster.position);
                on_the_ground += over == 0.0F;
                under_the_ground += over < 0.0F;
            }
            const auto its_items = odl::terrain::placed_items_of(placements, block, grids[block], item_tables,
                                                                 shade_at);
            CHECK(its_items.refused == 0);
            CHECK(its_items.without_model == 0);
            for (const auto& item : its_items.items) {
                ++ground_count;
                CHECK(item.radius > 0.0F);
                const float over = cover_view(item.position);
                lowest_item = std::min(lowest_item, over);
                highest_item = std::max(highest_item, over);
            }
        }
        CHECK(made + unseen == monsters_to_make);
        // Three are of kinds that are never seen. Of the others, those that keep their height stand on
        // what is built there, two of them under the ground.
        CHECK(unseen == 3);
        CHECK(on_the_ground == 56);
        CHECK(under_the_ground == 2);
        CHECK(blocks_with_monsters == 38);
        CHECK(body_types_measured.size() == 37);
        CHECK(ground_count == items_to_make);
        CHECK(item_models_measured.size() == 4);
        // The items lie on what is built there, whose height differs between the releases.
        CHECK(lowest_item == doctest::Approx(steam ? 297.104F : 266.85F).epsilon(0.001));
        CHECK(highest_item == doctest::Approx(steam ? 2157.02F : 2191.39F).epsilon(0.001));
    }
}

RELEASE_TEST_CASE("game data: the Steam release's models of the sky are domes that face the viewer inside them, and "
                  "the Collector's Edition has none") {
    using odl::data::ModelTable;
    using odl::data::SkyModelTable;
    using odl::model::Drawable;
    using odl::sky::Dome;

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto table = SkyModelTable::parse(read_file(imported_from(root) / SkyModelTable::file_name));
        if (!is_steam_edition(root)) {
            CHECK(table.files.empty());
            continue;
        }
        REQUIRE(table.skies() == 5);
        // The sky after the dusk's, which the game's clock never reaches, is the dusk's again.
        for (std::size_t weather = 0; weather < SkyModelTable::weathers; ++weather) {
            CHECK(table.file(3, weather) == table.file(odl::sky::dusk_sky, weather));
        }
        std::set<std::string> files;
        for (const auto& file : table.files) {
            files.insert(lower(file));
        }
        CHECK(files.size() == 8);

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        for (const auto& name : files) {
            CAPTURE(name);
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(name));
            REQUIRE(file);
            const auto scene = Gr2Scene::parse(read_file(*file));

            // The curves of the later revisions: a turn that stays at the identity, and no others.
            REQUIRE(scene.track_groups.size() == 1);
            REQUIRE(scene.track_groups[0].transform_tracks.size() == 1);
            const auto& track = scene.track_groups[0].transform_tracks[0];
            CHECK(track.position.knots.empty());
            CHECK(track.scale_shear.knots.empty());
            CHECK(track.orientation.degree == 2);
            REQUIRE(track.orientation.knots.size() == 3);
            REQUIRE(track.orientation.control_points.size() == 12);
            for (std::size_t knot = 0; knot < 3; ++knot) {
                const auto turn = std::span(track.orientation.control_points).subspan(knot * 4, 4);
                CHECK(std::abs(turn[0]) + std::abs(turn[1]) + std::abs(turn[2]) < 1e-6F);
                CHECK(turn[3] == doctest::Approx(1.0F));
            }

            const auto drawable =
                Drawable::build(scene, {}, [](std::string_view) -> std::optional<Image> { return std::nullopt; });
            REQUIRE(drawable.meshes.size() == 1);
            CHECK(drawable.meshes[0].rigid);
            REQUIRE(drawable.textures.size() == 1);
            CHECK(drawable.textures[0].image.width == 256);
            CHECK(drawable.textures[0].image.height == 256);
            // Its animation leaves it as it is without one.
            REQUIRE(drawable.animation);
            const auto resting = drawable.skinned_positions(drawable.pose(nullptr, 0.0F), 0);
            for (const float seconds : {0.0F, 1.0F, 3.3F}) {
                const auto posed = drawable.skinned_positions(drawable.pose(&*drawable.animation, seconds), 0);
                bool at_rest = posed.size() == resting.size();
                for (std::size_t i = 0; at_rest && i < posed.size(); ++i) {
                    at_rest = std::abs(posed[i].x - resting[i].x) + std::abs(posed[i].y - resting[i].y) +
                                  std::abs(posed[i].z - resting[i].z) < 1e-4F;
                }
                CHECK(at_rest);
            }

            const auto dome = odl::sky::dome_of(drawable);
            CHECK(dome.vertices.size() == 257);
            CHECK(dome.indices.size() == 480 * 3);
            REQUIRE(dome.parts.size() == 1);
            CHECK(dome.parts[0] == Dome::Part{0, 480 * 3, 0});
            CHECK(dome.radius > 68000.0F);
            CHECK(dome.radius < 69200.0F);

            const auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
            float lowest = std::numeric_limits<float>::max();
            float highest = std::numeric_limits<float>::lowest();
            float nearest_the_centre = std::numeric_limits<float>::max();
            float farthest_from_the_centre = 0;
            float farthest_from_the_viewer = 0;
            float least_lit = 1;
            float most_lit = 0;
            for (const auto& vertex : dome.vertices) {
                const auto& at = vertex.position;
                lowest = std::min(lowest, at.y);
                highest = std::max(highest, at.y);
                const Vec3 from_centre{at.x, at.y + Dome::depth, at.z};
                const float from_the_centre = std::sqrt(dot(from_centre, from_centre));
                nearest_the_centre = std::min(nearest_the_centre, from_the_centre);
                farthest_from_the_centre = std::max(farthest_from_the_centre, from_the_centre);
                const float from_the_viewer = std::sqrt(dot(at, at));
                farthest_from_the_viewer = std::max(farthest_from_the_viewer, from_the_viewer);
                // The cosine of the angle between the normal and the way to the viewer, where the light is.
                const float lit = -dot(vertex.normal, at) / from_the_viewer;
                least_lit = std::min(least_lit, lit);
                most_lit = std::max(most_lit, lit);
            }
            // A hemisphere whose rim is as far below the viewer as its centre.
            CHECK(lowest == doctest::Approx(-Dome::depth).epsilon(0.001));
            CHECK(highest > 12500.0F);
            CHECK(highest < 13500.0F);
            CHECK(nearest_the_centre > 45000.0F);
            CHECK(farthest_from_the_centre < 46500.0F);
            // The light's range is 32 times the radius: the whole dome takes nearly all of it.
            CHECK(farthest_from_the_viewer < dome.radius);
            CHECK(least_lit > 0.65F);
            CHECK(most_lit > 0.999F);

            // Every triangle is wound clockwise for the viewer.
            std::size_t facing_away = 0;
            for (std::size_t corner = 0; corner + 2 < dome.indices.size(); corner += 3) {
                const auto& a = dome.vertices[dome.indices[corner]].position;
                const auto& b = dome.vertices[dome.indices[corner + 1]].position;
                const auto& c = dome.vertices[dome.indices[corner + 2]].position;
                const Vec3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
                const Vec3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
                const Vec3 across{ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x};
                facing_away += dot(across, a) >= 0.0F ? 1 : 0;
            }
            CHECK(facing_away == 0);
        }
    }
}
