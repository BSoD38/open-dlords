#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// The models the Steam release draws as the sky, which the importer takes from the game
// executable: one for each weather under each of the skies the game tells apart. Empty for the
// Collector's Edition, which has no sky of models.
struct SkyModelTable {
    static constexpr std::string_view file_name = "sky_models.odl";
    static constexpr std::size_t weathers = 4;
    static constexpr std::size_t max_skies = 64;

    SourceId source;
    // Files of the game's model folder, `weathers` for each sky.
    std::vector<std::string> files;

    std::size_t skies() const { return files.size() / weathers; }
    const std::string& file(std::size_t sky, std::size_t weather) const;

    static SkyModelTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
