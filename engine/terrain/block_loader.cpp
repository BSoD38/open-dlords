#include "engine/terrain/block_loader.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace odl::terrain {

namespace {

// The worker rests while this many blocks wait to be taken, so that they do not pile up.
constexpr std::size_t max_ready = 8;

} // namespace

BlockSource BlockSource::reading(formats::TerrainFiles files) {
    const auto shared = std::make_shared<const formats::TerrainFiles>(std::move(files));
    return {shared->textures().textures.size(), [shared](std::size_t block) { return shared->grid(block); },
            [shared](std::size_t block) { return shared->quadtree(block); },
            [shared](std::size_t number) { return shared->texture(number).pixels; }};
}

BlockLoader::BlockLoader(BlockSource source, formats::IndexedPicture noise)
    : source_(std::move(source)), noise_(std::move(noise)), textures_given_(source_.texture_count, false),
      worker_([this] { work(); }) {}

BlockLoader::~BlockLoader() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    worker_.join();
}

void BlockLoader::request(std::span<const std::uint32_t> blocks) {
    {
        const std::lock_guard lock(mutex_);
        requested_.clear();
        for (const auto block : blocks) {
            const bool there = block == loading_ || std::find(requested_.begin(), requested_.end(), block) != requested_.end() ||
                               std::any_of(ready_.begin(), ready_.end(),
                                           [block](const Ready& ready) { return ready.block.number == block; });
            if (!there) {
                requested_.push_back(block);
            }
        }
    }
    changed_.notify_all();
}

std::vector<LoadedBlock> BlockLoader::take(std::size_t most) {
    std::vector<LoadedBlock> taken;
    std::exception_ptr failure;
    {
        const std::lock_guard lock(mutex_);
        while (taken.size() < most && !ready_.empty()) {
            if (ready_.front().failure) {
                if (taken.empty()) {
                    failure = ready_.front().failure;
                    ready_.pop_front();
                }
                break;
            }
            taken.push_back(std::move(ready_.front().block));
            ready_.pop_front();
        }
    }
    changed_.notify_all();
    if (failure) {
        std::rethrow_exception(failure);
    }
    return taken;
}

bool BlockLoader::wait() {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return !ready_.empty() || (requested_.empty() && !loading_); });
    return !ready_.empty();
}

void BlockLoader::work() {
    for (;;) {
        std::uint32_t number = 0;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return stopping_ || (!requested_.empty() && ready_.size() < max_ready); });
            if (stopping_) {
                return;
            }
            number = requested_.front();
            requested_.pop_front();
            loading_ = number;
        }
        Ready ready;
        try {
            ready.block = load(number);
        } catch (...) {
            ready.block.number = number;
            ready.failure = std::current_exception();
        }
        {
            const std::lock_guard lock(mutex_);
            ready_.push_back(std::move(ready));
            loading_.reset();
        }
        changed_.notify_all();
    }
}

LoadedBlock BlockLoader::load(std::uint32_t number) {
    LoadedBlock block;
    block.number = number;
    const auto quadtree = source_.quadtree(number);
    for (const auto& tile : quadtree.tiles) {
        const bool brought = std::any_of(block.textures.begin(), block.textures.end(),
                                         [&](const GroundTexture& texture) { return texture.number == tile.texture; });
        if (tile.texture < textures_given_.size() && !textures_given_[tile.texture] && !brought) {
            block.textures.push_back({tile.texture, texture_levels(source_.texture(tile.texture))});
        }
    }
    block.mesh = build_ground(source_.grid(number), quadtree, noise_);
    for (const auto& texture : block.textures) {
        textures_given_[texture.number] = true;
    }
    return block;
}

} // namespace odl::terrain
