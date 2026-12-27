#pragma once

#include "engine/formats/image.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// .al8 and .al4: an array of equally sized frames, used for effects and sprites.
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
    // How many frames a file holds, from its first `header_size` bytes.
    static constexpr std::size_t header_size = 16;
    static std::uint32_t frame_count(std::span<const std::byte> header);

    std::size_t bytes_per_pixel() const { return format == PixelFormat::Bgra8888 ? 4 : 2; }
    std::vector<std::byte> frame_as_bgra8888(std::size_t index) const;
    Image frame_as_image(std::size_t index) const;
    std::vector<Image> frames_as_images() const;
};

} // namespace odl::formats
