#include "engine/formats/mip_levels.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace odl::formats {

namespace {

Picture halved(const Picture& above) {
    Picture level;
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

unsigned alpha_at(const Picture& picture, std::size_t pixel) {
    return std::to_integer<unsigned>(picture.rgba[pixel * 4 + 3]);
}

// As `halved`, but a pixel counts for its colour by its alpha.
Picture halved_by_alpha(const Picture& above) {
    Picture level = halved(above);
    for (std::uint32_t y = 0; y < level.height; ++y) {
        const std::uint32_t rows[] = {std::min(y * 2, above.height - 1), std::min(y * 2 + 1, above.height - 1)};
        for (std::uint32_t x = 0; x < level.width; ++x) {
            const std::uint32_t columns[] = {std::min(x * 2, above.width - 1), std::min(x * 2 + 1, above.width - 1)};
            unsigned weights = 0;
            std::array<unsigned, 3> sums{};
            for (const auto row : rows) {
                for (const auto column : columns) {
                    const std::size_t pixel = std::size_t{row} * above.width + column;
                    const unsigned weight = alpha_at(above, pixel);
                    weights += weight;
                    for (std::size_t channel = 0; channel < 3; ++channel) {
                        sums[channel] += weight * std::to_integer<unsigned>(above.rgba[pixel * 4 + channel]);
                    }
                }
            }
            for (std::size_t channel = 0; channel < 3 && weights != 0; ++channel) {
                level.rgba[(std::size_t{y} * level.width + x) * 4 + channel] =
                    static_cast<std::byte>((sums[channel] + weights / 2) / weights);
            }
        }
    }
    return level;
}

unsigned scaled(unsigned alpha, double scale) {
    return static_cast<unsigned>(std::min(alpha * scale + 0.5, 255.0));
}

std::size_t drawn_pixels(const Picture& picture, double scale, unsigned reference) {
    std::size_t drawn = 0;
    for (std::size_t pixel = 0; pixel < picture.rgba.size() / 4; ++pixel) {
        drawn += scaled(alpha_at(picture, pixel), scale) >= reference ? 1 : 0;
    }
    return drawn;
}

} // namespace

std::vector<Picture> cutout_levels(const Picture& picture, std::uint8_t reference) {
    constexpr double most = 256.0;
    std::vector<Picture> levels{picture};
    if (picture.rgba.empty()) {
        return levels;
    }
    const double cover = static_cast<double>(drawn_pixels(picture, 1.0, reference)) /
                         static_cast<double>(picture.rgba.size() / 4);
    Picture plain = picture;
    while (plain.width > 1 || plain.height > 1) {
        plain = halved_by_alpha(plain);
        const auto wanted = static_cast<std::size_t>(cover * static_cast<double>(plain.rgba.size() / 4) + 0.5);
        // The least scale between the two that draws at least `count` pixels, to one part in a thousand.
        const auto least_drawing = [&](std::size_t count, double from, double to) {
            for (int step = 0; step < 18; ++step) {
                const double middle = (from + to) / 2.0;
                (drawn_pixels(plain, middle, reference) >= count ? to : from) = middle;
            }
            return to;
        };
        double scale = 0.0;
        if (wanted != 0) {
            const double least = least_drawing(wanted, 0.0, most);
            const std::size_t reached = drawn_pixels(plain, least, reference);
            if (reached == drawn_pixels(plain, 1.0, reference)) {
                scale = 1.0;
            } else if (drawn_pixels(plain, most, reference) > reached) {
                // Between pixels the alpha is a mean of theirs, so the edge of what is drawn lies
                // half way between a pixel that is drawn and one that is not when the scale is in
                // the middle of those that draw as many.
                scale = (least + least_drawing(reached + 1, least, most)) / 2.0;
            } else {
                scale = least * 2.0;
            }
        }
        Picture level = plain;
        for (std::size_t pixel = 0; pixel < level.rgba.size() / 4; ++pixel) {
            level.rgba[pixel * 4 + 3] = static_cast<std::byte>(scaled(alpha_at(plain, pixel), scale));
        }
        levels.push_back(std::move(level));
    }
    return levels;
}

std::vector<Picture> mip_levels(const Picture& picture) {
    std::vector<Picture> levels{picture};
    while (levels.back().width > 1 || levels.back().height > 1) {
        levels.push_back(halved(levels.back()));
    }
    return levels;
}

} // namespace odl::formats
