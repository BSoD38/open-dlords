#include "engine/level/water.h"

#include "engine/formats/byte_reader.h"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace odl::level {

namespace {

constexpr std::array<double, 2> scroll_per_second{0.024, 0.03};
constexpr double rotation_per_second = 7.0; // radians

} // namespace

WaveBumpMap WaveBumpMap::from_heights(const formats::IndexedImage& heights) {
    const std::size_t width = heights.width;
    const std::size_t height = heights.height;
    if (width == 0 || height == 0 || width > max_dimension || height > max_dimension ||
        heights.indices.size() != width * height) {
        throw formats::FormatError("wave bump map: heights that do not fit its size");
    }
    const auto at = [&](std::size_t x, std::size_t y) { return heights.indices[y * width + x]; };
    const auto difference = [](std::uint8_t from, std::uint8_t take) {
        return static_cast<std::int8_t>(static_cast<std::uint8_t>(from - take));
    };
    WaveBumpMap image;
    image.width = heights.width;
    image.height = heights.height;
    image.slopes.reserve(width * height * 2);
    for (std::size_t y = 0; y < height; ++y) {
        const auto above = (y + height - 1) % height;
        const auto below = (y + 1) % height;
        for (std::size_t x = 0; x < width; ++x) {
            image.slopes.push_back(difference(at((x + width - 1) % width, y), at((x + 1) % width, y)));
            image.slopes.push_back(difference(at(x, above), at(x, below)));
        }
    }
    return image;
}

WaterMotion WaterMotion::at(double seconds) {
    const auto part_of_a_side = [seconds](double speed) {
        const double whole_and_part = seconds * speed;
        return static_cast<float>(whole_and_part - std::floor(whole_and_part));
    };
    const double angle = std::fmod(seconds * rotation_per_second, 2.0 * std::numbers::pi);
    return {{part_of_a_side(scroll_per_second[0]), part_of_a_side(scroll_per_second[1])},
            {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))}};
}

} // namespace odl::level
