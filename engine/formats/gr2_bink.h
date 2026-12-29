#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats::gr2 {

// Granny's own image compression, which it calls Bink: four levels of a wavelet transform on each plane,
// whose coefficients are coded with the entropy coder of one of the two section compression schemes.
enum class BinkCoder {
    Arithmetic, // the coder and tables of Oodle0
    Range,      // the coder and tables of Oodle1
};

namespace bink_flags {
inline constexpr std::uint32_t alpha = 1;         // a fourth plane
inline constexpr std::uint32_t plain_colours = 2; // the planes are red, green and blue, scaled by four
inline constexpr std::uint32_t range_coder = 4;
} // namespace bink_flags

// An image of up to this many pixels is stored uncompressed: its bytes are the colours.
inline constexpr std::uint32_t bink_decompressed_area = 256;

struct BinkPlane {
    static constexpr std::uint32_t size_step = 16;

    // Both are multiples of size_step.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::int16_t> samples;
    // For each row whether the last step of the wavelet has high-pass coefficients for it.
    std::vector<std::uint8_t> rows_with_detail;

    BinkPlane(std::uint32_t plane_width, std::uint32_t plane_height);

    struct Band {
        std::size_t first = 0;
        std::size_t pitch = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
    };

    static constexpr std::uint32_t levels = 4;
    // Where each band lies in `samples`. The first is the low-pass band of the last level. Then come three high-pass
    // bands per level, from the last level to the first.
    static constexpr std::size_t band_count = 1 + 3 * levels;
    Band band(std::size_t index) const;
};

// Decodes a plane's coefficients from the stream and returns the number of bytes consumed.
std::size_t read_bink_plane(std::span<const std::byte> compressed, BinkCoder coder, BinkPlane& plane);

// The inverse wavelet transform: turns the coefficients into the samples of the plane.
void inverse_bink_wavelet(BinkPlane& plane);

// Four bytes for each pixel: red, green, blue, alpha. Rows top to bottom.
std::vector<std::byte> decompress_bink_image(std::span<const std::byte> compressed, std::uint32_t width,
                                             std::uint32_t height, std::uint32_t flags);

} // namespace odl::formats::gr2
