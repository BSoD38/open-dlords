#pragma once

#include <array>
#include <cstdint>

namespace odl::formats {

constexpr std::array<std::uint8_t, 3> rgb565_to_rgb888(std::uint16_t pixel) {
    const unsigned red = pixel >> 11;
    const unsigned green = (pixel >> 5) & 0x3F;
    const unsigned blue = pixel & 0x1F;
    return {
        static_cast<std::uint8_t>((red << 3) | (red >> 2)),
        static_cast<std::uint8_t>((green << 2) | (green >> 4)),
        static_cast<std::uint8_t>((blue << 3) | (blue >> 2)),
    };
}

// The nearest 16-bit colour.
constexpr std::uint16_t rgb888_to_rgb565(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    const auto part = [](unsigned value, unsigned full) { return (value * full + 127U) / 255U; };
    return static_cast<std::uint16_t>((part(red, 31) << 11) | (part(green, 63) << 5) | part(blue, 31));
}

} // namespace odl::formats
