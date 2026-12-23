#pragma once

#include "engine/formats/terrain.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <vector>

namespace odl::formats {

// The TERRDATA files of one folder, read a block at a time.
class TerrainFiles {
public:
    // The folder that holds the overworld: the game's own in the Collector's Edition, its
    // Spoke0 in the Steam Edition.
    static std::optional<std::filesystem::path> find(const std::filesystem::path& game_directory);

    explicit TerrainFiles(const std::filesystem::path& directory);

    const TerrainGridHeader& grid_header() const { return grid_header_; }
    const TerrainTextureIndex& textures() const { return textures_; }
    const TerrainObjectIndex& objects_index() const { return objects_; }

    TerrainGrid grid(std::size_t block) const;
    TerrainQuadtree quadtree(std::size_t block) const;
    std::vector<TerrainObject> objects(std::size_t block) const;
    TerrainTexture texture(std::size_t number) const;
    std::vector<TerrainPlacement> placements() const;

private:
    std::filesystem::path grid_path_;
    std::filesystem::path quad_path_;
    std::filesystem::path texture_path_;
    std::filesystem::path object_path_;
    std::filesystem::path placement_path_;
    TerrainGridHeader grid_header_;
    TerrainQuadHeader quad_header_;
    TerrainTextureIndex textures_;
    TerrainObjectIndex objects_;
};

} // namespace odl::formats
