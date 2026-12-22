#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats::gr2 {

// Granny's own packing of a picture, which it calls Bink: each plane of the picture is taken apart by a
// wavelet four times over, and what is left is coded with the coder of one of the two section packings.
enum class BinkCoder {
    Arithmetic, // the coder and tables of Oodle0
    Range,      // those of Oodle1
};

namespace bink_flags {
inline constexpr std::uint32_t alpha = 1;         // a fourth plane
inline constexpr std::uint32_t plain_colours = 2; // the planes are red, green and blue, four times as large
inline constexpr std::uint32_t range_coder = 4;
} // namespace bink_flags

// A picture of up to this many pixels is not packed: its bytes are the colours.
inline constexpr std::uint32_t bink_unpacked_area = 256;

struct BinkPlane {
    static constexpr std::uint32_t size_step = 16;

    // Both are multiples of size_step.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::int16_t> samples;
    // For each row whether the last step of the wavelet has differences for it.
    std::vector<std::uint8_t> rows_with_detail;

    BinkPlane(std::uint32_t plane_width, std::uint32_t plane_height);

    struct Band {
        std::size_t first = 0;
        std::size_t pitch = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
    };

    static constexpr std::uint32_t levels = 4;
    // Where the stream's bands lie among the samples: the averages of the last level first, then for each
    // level from the last to the first its three bands of differences.
    static constexpr std::size_t band_count = 1 + 3 * levels;
    Band band(std::size_t index) const;
};

// Reads a plane's coefficients as the stream has them and returns the bytes the plane takes.
std::size_t read_bink_plane(std::span<const std::byte> packed, BinkCoder coder, BinkPlane& plane);

// Turns the coefficients into the samples of the plane.
void undo_bink_wavelet(BinkPlane& plane);

// Four bytes for each pixel: red, green, blue, alpha. Rows from the top.
std::vector<std::byte> unpack_bink_picture(std::span<const std::byte> packed, std::uint32_t width,
                                           std::uint32_t height, std::uint32_t flags);

} // namespace odl::formats::gr2
