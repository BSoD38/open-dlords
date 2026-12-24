#include "engine/formats/byte_reader.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/ground.h"

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

using namespace odl;
using formats::Terrain;
using formats::TerrainGrid;
using formats::TerrainQuadtree;

namespace {

constexpr std::size_t texture_count = 5;

formats::IndexedPicture noise() {
    return {2, 2, {0, 10, 20, 30}};
}

// Each block at a height of its own.
TerrainGrid grid_of(std::size_t block) {
    TerrainGrid grid;
    grid.points.resize(Terrain::points_per_side * Terrain::points_per_side);
    for (auto& point : grid.points) {
        point.height = static_cast<float>(block) * 100.0F;
    }
    return grid;
}

// The left half in the texture of the block's number, the right half in the one after it.
TerrainQuadtree tiles_of(std::size_t block) {
    TerrainQuadtree tree;
    tree.tiles.resize(TerrainQuadtree::tiles_per_side * TerrainQuadtree::tiles_per_side);
    for (std::size_t tile = 0; tile < tree.tiles.size(); ++tile) {
        const bool right = tile % TerrainQuadtree::tiles_per_side >= TerrainQuadtree::tiles_per_side / 2;
        tree.tiles[tile].texture = static_cast<std::uint16_t>((block + (right ? 1 : 0)) % texture_count);
    }
    return tree;
}

std::vector<std::uint16_t> pixels_of(std::size_t texture) {
    return std::vector<std::uint16_t>(4, static_cast<std::uint16_t>(0x0841 * (texture + 1)));
}

// What a loader was asked to read, and a door that holds it inside one block until opened.
struct Reads {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::size_t> grids;
    std::vector<std::size_t> textures;
    std::optional<std::size_t> held_block;
    bool inside = false;
    bool open = false;
    std::optional<std::size_t> unreadable;

    terrain::BlockSource source() {
        return {texture_count,
                [this](std::size_t block) {
                    {
                        const std::lock_guard lock(mutex);
                        grids.push_back(block);
                    }
                    changed.notify_all();
                    if (block == unreadable) {
                        throw formats::FormatError("a block that cannot be read");
                    }
                    return grid_of(block);
                },
                [this](std::size_t block) {
                    std::unique_lock lock(mutex);
                    if (block == held_block) {
                        inside = true;
                        changed.notify_all();
                        changed.wait(lock, [this] { return open; });
                    }
                    return tiles_of(block);
                },
                [this](std::size_t texture) {
                    const std::lock_guard lock(mutex);
                    textures.push_back(texture);
                    return pixels_of(texture);
                }};
    }

    void wait_until_inside() {
        std::unique_lock lock(mutex);
        changed.wait(lock, [this] { return inside; });
    }

    void let_out() {
        {
            const std::lock_guard lock(mutex);
            open = true;
        }
        changed.notify_all();
    }

    bool wait_for_grids(std::size_t count) {
        std::unique_lock lock(mutex);
        return changed.wait_for(lock, std::chrono::seconds(20), [&] { return grids.size() >= count; });
    }

    std::vector<std::size_t> grids_read() {
        const std::lock_guard lock(mutex);
        return grids;
    }

    std::vector<std::size_t> textures_read() {
        const std::lock_guard lock(mutex);
        return textures;
    }
};

std::vector<terrain::LoadedBlock> all_of(terrain::BlockLoader& loader) {
    std::vector<terrain::LoadedBlock> blocks;
    while (loader.wait()) {
        for (auto& block : loader.take(3)) {
            blocks.push_back(std::move(block));
        }
    }
    return blocks;
}

std::vector<std::uint32_t> numbers_of(const std::vector<terrain::LoadedBlock>& blocks) {
    std::vector<std::uint32_t> numbers;
    for (const auto& block : blocks) {
        numbers.push_back(block.number);
    }
    return numbers;
}

std::vector<std::uint32_t> textures_of(const terrain::LoadedBlock& block) {
    std::vector<std::uint32_t> numbers;
    for (const auto& texture : block.textures) {
        numbers.push_back(texture.number);
    }
    return numbers;
}

} // namespace

TEST_CASE("a loader builds the blocks wanted, the most wanted first, and brings each texture once") {
    Reads reads;
    terrain::BlockLoader loader(reads.source(), noise());
    CHECK_FALSE(loader.wait());
    CHECK(loader.take(8).empty());

    const std::vector<std::uint32_t> wanted{2, 1};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);
    for (const auto& block : blocks) {
        CAPTURE(block.number);
        const auto built = terrain::build_ground(grid_of(block.number), tiles_of(block.number), noise());
        CHECK(block.mesh.points == built.points);
        CHECK(block.mesh.water == built.water);
        CHECK(block.mesh.road_tiles == built.road_tiles);
    }
    CHECK(textures_of(blocks[0]) == std::vector<std::uint32_t>{2, 3});
    CHECK(textures_of(blocks[1]) == std::vector<std::uint32_t>{1});
    CHECK(blocks[0].textures[1].levels == terrain::texture_levels(pixels_of(3)));
    CHECK(reads.textures_read() == std::vector<std::size_t>{2, 3, 1});

    SUBCASE("a block taken and wanted again is built again, with no texture to bring") {
        const std::vector<std::uint32_t> again{2};
        loader.request(again);
        const auto second = all_of(loader);
        REQUIRE(numbers_of(second) == again);
        CHECK(second[0].textures.empty());
        CHECK(reads.grids_read() == std::vector<std::size_t>{2, 1, 2});
    }
}

TEST_CASE("the blocks wanted take the place of those wanted before, but for the one being loaded") {
    Reads reads;
    reads.held_block = 5;
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> first{5, 6, 7};
    loader.request(first);
    reads.wait_until_inside();
    const std::vector<std::uint32_t> then{7, 5, 7};
    loader.request(then);
    reads.let_out();

    CHECK(numbers_of(all_of(loader)) == std::vector<std::uint32_t>{5, 7});
    CHECK(reads.grids_read() == std::vector<std::size_t>{5, 7});
}

TEST_CASE("a block that waits to be taken is not loaded again") {
    Reads reads;
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> wanted{4};
    loader.request(wanted);
    REQUIRE(loader.wait());
    loader.request(wanted);
    CHECK(numbers_of(loader.take(8)) == wanted);
    CHECK_FALSE(loader.wait());
    CHECK(reads.grids_read() == std::vector<std::size_t>{4});
}

TEST_CASE("a block that cannot be loaded is thrown where it would have been taken, and the others come") {
    Reads reads;
    reads.unreadable = 2;
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> wanted{1, 2, 3};
    loader.request(wanted);
    REQUIRE(reads.wait_for_grids(3));

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    std::vector<std::size_t> taken_before_the_failure;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
            taken_before_the_failure.push_back(blocks.size());
        }
    }
    CHECK(failures == 1);
    CHECK(taken_before_the_failure == std::vector<std::size_t>{1});
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{1, 3});
    // The texture that the unreadable block read comes with the next block that has it.
    CHECK(textures_of(blocks[0]) == std::vector<std::uint32_t>{1, 2});
    CHECK(textures_of(blocks[1]) == std::vector<std::uint32_t>{3, 4});
}

TEST_CASE("a loader rests while eight blocks wait to be taken") {
    Reads reads;
    terrain::BlockLoader loader(reads.source(), noise());
    std::vector<std::uint32_t> wanted;
    for (std::uint32_t block = 0; block < 12; ++block) {
        wanted.push_back(block);
    }
    loader.request(wanted);
    REQUIRE(reads.wait_for_grids(8));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(reads.grids_read().size() == 8);
    CHECK(numbers_of(all_of(loader)) == wanted);
}

TEST_CASE("a loader that is let go with blocks left to load stops after the one it is in") {
    Reads reads;
    reads.held_block = 0;
    {
        terrain::BlockLoader loader(reads.source(), noise());
        const std::vector<std::uint32_t> wanted{0, 1, 2};
        loader.request(wanted);
        reads.wait_until_inside();
        reads.let_out();
    }
    CHECK(reads.grids_read().size() <= 2);
}
