#pragma once

#include "engine/assets/install.h"
#include "engine/data/effect_table.h"
#include "engine/formats/image.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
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
    // The frames of one texture. Throws when they cannot be read.
    std::vector<formats::Image> load(std::size_t number) const;

private:
    // Empty for a texture that does not exist.
    std::vector<std::optional<std::filesystem::path>> files_;
    std::vector<std::uint16_t> frame_counts_;
};

} // namespace odl::assets
