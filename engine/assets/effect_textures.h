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

// The textures that a game's effects are drawn with, by their numbers in its table.
class EffectTextures {
public:
    EffectTextures(const Install& install, const data::EffectTable& table);

    // How many frames each has: 0 for a number without a texture, or whose file the game lacks or
    // cannot be read.
    const std::vector<std::uint16_t>& frame_counts() const { return frame_counts_; }
    // The frames of one. Throws when they cannot be read.
    std::vector<formats::Image> load(std::size_t number) const;

private:
    // Empty for a texture that there is not.
    std::vector<std::optional<std::filesystem::path>> files_;
    std::vector<std::uint16_t> frame_counts_;
};

} // namespace odl::assets
