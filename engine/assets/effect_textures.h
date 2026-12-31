#pragma once

#include "engine/assets/install.h"
#include "engine/data/effect_table.h"
#include "engine/formats/image.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <optional>
#include <vector>

namespace odl::assets {

// The textures of the game's effects, by their numbers in the effect table.
class EffectTextures {
public:
    EffectTextures(const Install& install, const data::EffectTable& table);

    // The number of frames of each texture: 0 for a number without a texture, or whose file is
    // missing or cannot be read.
    const std::vector<std::uint16_t>& frame_counts() const { return frame_counts_; }
    // Has another thread read every texture into memory, where copies of this object share them. Until they are there,
    // `load` reads the files.
    void load_resident();
    bool is_resident(std::size_t number) const;
    // The frames of one texture. Throws when they cannot be read.
    std::vector<formats::Image> load(std::size_t number) const;

private:
    using Frames = std::map<std::size_t, std::vector<formats::Image>>;

    // Empty for a texture that does not exist.
    std::vector<std::optional<std::filesystem::path>> files_;
    std::vector<std::uint16_t> frame_counts_;
    std::shared_future<Frames> resident_;
};

} // namespace odl::assets
