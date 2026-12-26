#pragma once

#include "engine/data/effect_table.h"
#include "engine/formats/image.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

// The effect textures of a game and what the importer took out of its executable for the effects.
class EffectLibrary {
public:
    // `import_dir` is filled when it does not hold an import of this game.
    EffectLibrary(const std::filesystem::path& game_dir, const std::filesystem::path& import_dir);

    const odl::data::EffectTable& table() const { return table_; }
    // The number of frames of each effect texture by its number: 0 for a number without a
    // texture, or whose file the game lacks or the viewer cannot read.
    const std::vector<std::uint16_t>& frames_of_texture() const { return frames_; }
    // The frames of an effect texture. Throws when they cannot be read.
    std::vector<odl::formats::Image> load(std::size_t number) const;

private:
    odl::data::EffectTable table_;
    // Empty for a texture that there is not.
    std::vector<std::optional<std::filesystem::path>> files_;
    std::vector<std::uint16_t> frames_;
};
