#include "engine/render/mip_levels.h"

#include <algorithm>

namespace odl::render {

namespace {

formats::Picture halved(const formats::Picture& above) {
    formats::Picture level;
    level.width = std::max(above.width / 2, 1U);
    level.height = std::max(above.height / 2, 1U);
    level.has_alpha = above.has_alpha;
    level.rgba.resize(std::size_t{level.width} * level.height * 4);
    for (std::uint32_t y = 0; y < level.height; ++y) {
        const std::uint32_t rows[] = {std::min(y * 2, above.height - 1), std::min(y * 2 + 1, above.height - 1)};
        for (std::uint32_t x = 0; x < level.width; ++x) {
            const std::uint32_t columns[] = {std::min(x * 2, above.width - 1), std::min(x * 2 + 1, above.width - 1)};
            for (std::size_t channel = 0; channel < 4; ++channel) {
                unsigned sum = 0;
                for (const auto row : rows) {
                    for (const auto column : columns) {
                        sum += std::to_integer<unsigned>(above.rgba[(std::size_t{row} * above.width + column) * 4 + channel]);
                    }
                }
                level.rgba[(std::size_t{y} * level.width + x) * 4 + channel] = static_cast<std::byte>((sum + 2) / 4);
            }
        }
    }
    return level;
}

} // namespace

std::vector<formats::Picture> mip_levels(const formats::Picture& picture) {
    std::vector<formats::Picture> levels{picture};
    while (levels.back().width > 1 || levels.back().height > 1) {
        levels.push_back(halved(levels.back()));
    }
    return levels;
}

} // namespace odl::render
