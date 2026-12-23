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

} // namespace odl::formats
