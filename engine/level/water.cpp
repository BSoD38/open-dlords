#include "engine/level/water.h"

#include "engine/formats/byte_reader.h"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace odl::level {

namespace {

constexpr std::array<double, 2> slide_per_second{0.024, 0.03};
constexpr double turn_per_second = 7.0; // radians

} // namespace

WavePicture WavePicture::from_heights(const formats::IndexedPicture& heights) {
    const std::size_t width = heights.width;
    const std::size_t height = heights.height;
    if (width == 0 || height == 0 || width > max_side || height > max_side ||
        heights.indices.size() != width * height) {
        throw formats::FormatError("wave picture: heights that do not fit their size");
    }
    const auto at = [&](std::size_t x, std::size_t y) { return heights.indices[y * width + x]; };
    const auto difference = [](std::uint8_t from, std::uint8_t take) {
        return static_cast<std::int8_t>(static_cast<std::uint8_t>(from - take));
    };
    WavePicture picture;
    picture.width = heights.width;
    picture.height = heights.height;
    picture.slopes.reserve(width * height * 2);
    for (std::size_t y = 0; y < height; ++y) {
        const auto above = (y + height - 1) % height;
        const auto below = (y + 1) % height;
        for (std::size_t x = 0; x < width; ++x) {
            picture.slopes.push_back(difference(at((x + width - 1) % width, y), at((x + 1) % width, y)));
            picture.slopes.push_back(difference(at(x, above), at(x, below)));
        }
    }
    return picture;
}

WaterMotion WaterMotion::at(double seconds) {
    const auto part_of_a_side = [seconds](double speed) {
        const double whole_and_part = seconds * speed;
        return static_cast<float>(whole_and_part - std::floor(whole_and_part));
    };
    const double angle = std::fmod(seconds * turn_per_second, 2.0 * std::numbers::pi);
    return {{part_of_a_side(slide_per_second[0]), part_of_a_side(slide_per_second[1])},
            {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))}};
}

} // namespace odl::level
