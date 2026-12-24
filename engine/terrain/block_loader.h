#pragma once

#include "engine/formats/picture.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"
#include "engine/terrain/ground.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <vector>

namespace odl::terrain {

// Where the blocks of an overworld are read. A loader calls these from its own thread, one at
// a time.
struct BlockSource {
    std::size_t texture_count = 0;
    std::function<formats::TerrainGrid(std::size_t block)> grid;
    std::function<formats::TerrainQuadtree(std::size_t block)> quadtree;
    // A square, RGB565 by rows from the top.
    std::function<std::vector<std::uint16_t>(std::size_t number)> texture;

    static BlockSource reading(formats::TerrainFiles files);
};

struct GroundTexture {
    std::uint32_t number = 0;
    // As `texture_levels` gives them.
    std::vector<std::vector<std::uint16_t>> levels;
};

struct LoadedBlock {
    std::uint32_t number = 0;
    GroundMesh mesh;
    // Those of its tiles that no block loaded before it has brought. A texture comes once, so
    // it is to be kept even when its block no longer is.
    std::vector<GroundTexture> textures;
};

// Reads and builds blocks of the overworld on a thread of its own, so that no frame waits for
// a disk. Whoever draws the frames says which blocks are wanted and takes them when they are
// ready.
class BlockLoader {
public:
    BlockLoader(BlockSource source, formats::IndexedPicture noise);
    ~BlockLoader();
    BlockLoader(const BlockLoader&) = delete;
    BlockLoader& operator=(const BlockLoader&) = delete;

    // The blocks to load, the most wanted first. They take the place of those wanted before: a
    // block not begun is forgotten, and one that is being loaded or waits to be taken is not
    // loaded again.
    void request(std::span<const std::uint32_t> blocks);
    // The blocks that are ready, in the order they were loaded, `most` of them at most. Where
    // loading a block failed, throws what it threw in that block's place.
    std::vector<LoadedBlock> take(std::size_t most);
    // Waits until a block is ready or nothing is left to load. False when nothing is ready.
    bool wait();

private:
    struct Ready {
        LoadedBlock block;
        std::exception_ptr failure;
    };

    void work();
    LoadedBlock load(std::uint32_t number);

    const BlockSource source_;
    const formats::IndexedPicture noise_;
    // The worker's own.
    std::vector<bool> textures_given_;

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::uint32_t> requested_;
    std::optional<std::uint32_t> loading_;
    std::deque<Ready> ready_;
    bool stopping_ = false;
    std::thread worker_;
};

} // namespace odl::terrain
