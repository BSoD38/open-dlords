#include "terrain_commands.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/rgb565.h"
#include "engine/formats/terrain_files.h"
#include "tga.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

using Rgb = std::array<std::uint8_t, 3>;

TerrainFiles open_terrain(const std::string& game_directory) {
    const auto directory = TerrainFiles::find(game_directory);
    if (!directory) {
        throw std::runtime_error("no TERRDATA.GRD in " + game_directory + " or its Spoke0");
    }
    return TerrainFiles(*directory);
}

Rgb average_colour(const TerrainTexture& texture) {
    std::array<std::uint64_t, 3> sum{};
    for (const auto pixel : texture.small_pixels) {
        const auto rgb = rgb565_to_rgb888(pixel);
        for (std::size_t channel = 0; channel < sum.size(); ++channel) {
            sum[channel] += rgb[channel];
        }
    }
    Rgb colour{};
    for (std::size_t channel = 0; channel < sum.size(); ++channel) {
        colour[channel] = static_cast<std::uint8_t>(sum[channel] / texture.small_pixels.size());
    }
    return colour;
}

Rgb mixed(const Rgb& colour, const Rgb& with, unsigned share_of_256) {
    Rgb result{};
    for (std::size_t channel = 0; channel < result.size(); ++channel) {
        result[channel] =
            static_cast<std::uint8_t>((colour[channel] * (256 - share_of_256) + with[channel] * share_of_256) / 256);
    }
    return result;
}

} // namespace

int cmd_terrain(std::span<const std::string> args) {
    const auto terrain = open_terrain(args[0]);
    const auto& header = terrain.grid_header();
    std::cout << Terrain::blocks_per_side << " x " << Terrain::blocks_per_side << " blocks of "
              << Terrain::cells_per_block << " x " << Terrain::cells_per_block << " cells\n"
              << "heights " << header.min_height << " to " << header.max_height << '\n'
              << terrain.textures().textures.size() << " textures\n";

    std::size_t water = 0;
    std::size_t roads = 0;
    std::size_t props = 0;
    std::size_t sprites = 0;
    std::map<std::int16_t, std::size_t> by_prop;
    std::map<std::int16_t, std::size_t> by_sprite;
    for (std::size_t block = 0; block < Terrain::block_count; ++block) {
        for (const auto& tile : terrain.quadtree(block).tiles) {
            water += tile.water ? 1 : 0;
            roads += tile.road ? 1 : 0;
        }
        for (const auto& object : terrain.objects(block)) {
            const bool is_prop = object.kind == TerrainObject::Kind::Prop;
            ++(is_prop ? props : sprites);
            ++(is_prop ? by_prop : by_sprite)[object.number];
        }
    }
    std::cout << water << " tiles of water, " << roads << " of road\n" << props << " props:";
    for (const auto& [number, count] : by_prop) {
        std::cout << ' ' << number << " x" << count;
    }
    std::cout << '\n' << sprites << " sprites:";
    for (const auto& [number, count] : by_sprite) {
        std::cout << ' ' << number << " x" << count;
    }
    std::cout << '\n';

    for (const auto& placement : terrain.placements()) {
        const char* kind = placement.kind == TerrainPlacement::Kind::Prop   ? "prop"
                           : placement.kind == TerrainPlacement::Kind::Item ? "item"
                                                                            : "monster";
        std::cout << "placement " << placement.id << '\t' << kind << ' ' << placement.number << "\tat "
                  << placement.position.x << ' ' << placement.position.y << ' ' << placement.position.z << "\tangles "
                  << placement.angles.x << ' ' << placement.angles.y << ' ' << placement.angles.z << "\tflags "
                  << placement.flags << "\tspawn " << placement.spawn_option << ' ' << placement.spawn_flags << '\n';
    }
    return 0;
}

// One pixel for each tile, north (the higher z) up.
int cmd_terrainmap(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("expected <game-dir> <out.tga>");
    }
    const auto terrain = open_terrain(args[0]);
    std::vector<Rgb> colours;
    for (std::size_t number = 0; number < terrain.textures().textures.size(); ++number) {
        colours.push_back(average_colour(terrain.texture(number)));
    }

    constexpr Rgb water_colour{40, 90, 150};
    constexpr Rgb road_colour{190, 170, 130};
    constexpr unsigned usual_shade = 96;
    const std::size_t side = Terrain::blocks_per_side * TerrainQuadtree::tiles_per_side;
    std::vector<std::byte> image(side * side * 4);
    for (std::size_t block = 0; block < Terrain::block_count; ++block) {
        const auto tree = terrain.quadtree(block);
        const auto grid = terrain.grid(block);
        for (std::size_t z = 0; z < TerrainQuadtree::tiles_per_side; ++z) {
            for (std::size_t x = 0; x < TerrainQuadtree::tiles_per_side; ++x) {
                const auto& tile = tree.tile(x, z);
                if (tile.texture >= colours.size()) {
                    throw FormatError("terrain quadtree: a tile with a texture the texture file does not hold");
                }
                auto colour = colours[tile.texture];
                const unsigned shade = grid.at(2 * x + 1, 2 * z + 1).shade;
                for (auto& channel : colour) {
                    channel = static_cast<std::uint8_t>(std::min(255U, channel * shade / usual_shade));
                }
                if (tile.road) {
                    colour = mixed(colour, road_colour, 192);
                }
                if (tile.water) {
                    colour = mixed(colour, water_colour, 160);
                }
                const std::size_t column = (block % Terrain::blocks_per_side) * TerrainQuadtree::tiles_per_side + x;
                const std::size_t row =
                    side - 1 - ((block / Terrain::blocks_per_side) * TerrainQuadtree::tiles_per_side + z);
                auto* pixel = &image[(row * side + column) * 4];
                pixel[0] = std::byte{colour[2]};
                pixel[1] = std::byte{colour[1]};
                pixel[2] = std::byte{colour[0]};
                pixel[3] = std::byte{255};
            }
        }
    }
    write_tga(args[1], static_cast<std::uint32_t>(side), static_cast<std::uint32_t>(side), image);
    std::cout << "wrote " << args[1] << '\n';
    return 0;
}
