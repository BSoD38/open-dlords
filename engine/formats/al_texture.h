#pragma once

#include "engine/formats/picture.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// .al8 and .al4: a stack of equally sized frames, used for effects and sprites.
struct AlTexture {
    enum class PixelFormat {
        Bgra8888, // .al8, four bytes per pixel in B G R A order
        Argb4444, // .al4, one little-endian 16-bit word per pixel
    };

    PixelFormat format;
    std::uint32_t width;
    std::uint32_t height;
    std::vector<std::vector<std::byte>> frames;

    static AlTexture parse(std::span<const std::byte> data);

    std::size_t bytes_per_pixel() const { return format == PixelFormat::Bgra8888 ? 4 : 2; }
    std::vector<std::byte> frame_as_bgra8888(std::size_t index) const;
    Picture frame_as_picture(std::size_t index) const;
};

} // namespace odl::formats
