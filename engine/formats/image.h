#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// Rows top to bottom, four bytes for each pixel: red, green, blue and alpha.
struct Image {
    static constexpr std::uint32_t max_dimension = 16384;

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // When false, every alpha is 255.
    bool has_alpha = false;
    std::vector<std::byte> rgba;

    bool operator==(const Image&) const = default;
};

// The formats the game's image files come in: BMP of 24 or 32 bits per pixel and true-colour
// TGA of 24 or 32, none of them compressed.
Image read_bmp(std::span<const std::byte> file);
// A BMP as D3DX reads it for the game: the fourth byte of a pixel is its alpha, unless that
// byte is zero in every pixel.
Image read_bmp_with_alpha(std::span<const std::byte> file);
Image read_tga(std::span<const std::byte> file);
// Reads a BMP or a TGA, detected from the start of the file.
Image read_image(std::span<const std::byte> file);

// A BMP of 8 bits per pixel without its palette: the palette index of each pixel, rows top to bottom.
struct IndexedImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> indices;

    bool operator==(const IndexedImage&) const = default;
};
IndexedImage read_indexed_bmp(std::span<const std::byte> file);

// A BMP of 24 bits per pixel, which has no alpha.
std::vector<std::byte> encode_bmp(const Image& image);
// An uncompressed PNG. An image without alpha is written without an alpha channel.
std::vector<std::byte> encode_png(const Image& image);

} // namespace odl::formats
