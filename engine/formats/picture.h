#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// Rows from the top, four bytes for each pixel: red, green, blue and alpha.
struct Picture {
    static constexpr std::uint32_t max_side = 16384;

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // Without it every alpha is 255.
    bool has_alpha = false;
    std::vector<std::byte> rgba;

    bool operator==(const Picture&) const = default;
};

// The kinds the game's loose pictures come in: BMP of 24 or 32 bits a pixel and true-colour
// TGA of 24 or 32, none of them compressed.
Picture read_bmp(std::span<const std::byte> file);
// A BMP as Direct3D's helper library reads it for the game: the fourth byte of a pixel is its
// alpha, unless that byte is zero in every pixel.
Picture read_bmp_with_alpha(std::span<const std::byte> file);
Picture read_tga(std::span<const std::byte> file);
// Tells the two apart by how the file starts.
Picture read_picture(std::span<const std::byte> file);

// A BMP of 8 bits a pixel without its palette: the number of each pixel, by rows from the top.
struct IndexedPicture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> indices;

    bool operator==(const IndexedPicture&) const = default;
};
IndexedPicture read_indexed_bmp(std::span<const std::byte> file);

// Not compressed. A picture without alpha is written without it.
std::vector<std::byte> encode_png(const Picture& picture);

} // namespace odl::formats
