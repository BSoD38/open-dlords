#include "engine/formats/terrain_files.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"

#include <stdexcept>
#include <string>

namespace odl::formats {

namespace {

constexpr const char* grid_name = "TERRDATA.GRD";

std::filesystem::path file_in(const std::filesystem::path& directory, const char* name) {
    const auto path = find_file_ignoring_case(directory, name);
    if (!path) {
        throw std::runtime_error(std::string("no ") + name + " in " + directory.string());
    }
    return *path;
}

void require_block(std::size_t block) {
    if (block >= Terrain::block_count) {
        throw FormatError("terrain: no such block");
    }
}

} // namespace

std::optional<std::filesystem::path> TerrainFiles::find(const std::filesystem::path& game_directory) {
    if (find_file_ignoring_case(game_directory, grid_name)) {
        return game_directory;
    }
    const auto spoke = find_file_ignoring_case(game_directory, "Spoke0");
    if (spoke && find_file_ignoring_case(*spoke, grid_name)) {
        return spoke;
    }
    return std::nullopt;
}

TerrainFiles::TerrainFiles(const std::filesystem::path& directory)
    : grid_path_(file_in(directory, grid_name)),
      quad_path_(file_in(directory, "TERRDATA.QAD")),
      texture_path_(file_in(directory, "TERRDATA.TEX")),
      object_path_(file_in(directory, "TERRDATA.OBJ")),
      placement_path_(file_in(directory, "TERRDATA.LST")),
      grid_header_(TerrainGridHeader::parse(read_file_part(grid_path_, 0, TerrainGridHeader::size))),
      quad_header_(TerrainQuadHeader::parse(read_file_part(quad_path_, 0, TerrainQuadHeader::size))),
      textures_(TerrainTextureIndex::parse(read_file_part(texture_path_, 0, TerrainTextureIndex::size))),
      objects_(TerrainObjectIndex::parse(read_file_part(object_path_, 0, TerrainObjectIndex::size))) {}

TerrainGrid TerrainFiles::grid(std::size_t block) const {
    require_block(block);
    return TerrainGrid::parse(read_file_part(grid_path_, grid_header_.block_offset(block), TerrainGridHeader::block_bytes));
}

TerrainQuadtree TerrainFiles::quadtree(std::size_t block) const {
    require_block(block);
    return TerrainQuadtree::parse(
        read_file_part(quad_path_, quad_header_.block_offset(block), TerrainQuadtree::block_bytes));
}

std::vector<TerrainObject> TerrainFiles::objects(std::size_t block) const {
    require_block(block);
    const auto& range = objects_.blocks[block];
    if (range.count == 0) {
        return {};
    }
    return TerrainObject::parse(read_file_part(object_path_, range.offset, std::size_t{range.count} * TerrainObject::size));
}

TerrainTexture TerrainFiles::texture(std::size_t number) const {
    if (number >= textures_.textures.size()) {
        throw FormatError("terrain textures: no such texture");
    }
    return TerrainTexture::parse(
        read_file_part(texture_path_, textures_.textures[number].offset, TerrainTextureIndex::texture_bytes));
}

std::vector<TerrainPlacement> TerrainFiles::placements() const {
    return TerrainPlacement::parse(read_file(placement_path_));
}

} // namespace odl::formats
