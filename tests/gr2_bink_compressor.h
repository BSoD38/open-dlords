#pragma once

#include "engine/formats/gr2_bink.h"
#include "gr2_compressor.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

// A compressor for Granny's compressed textures, for making test textures. It shares the library's tables of
// weights and its list of a plane's bands, and does the rest itself.
namespace gr2_compressor {

class BitWriter {
public:
    void bit(bool value) {
        if (filled_ == 0) {
            bytes_.insert(bytes_.end(), 4, std::byte{0});
        }
        if (value) {
            bytes_[bytes_.size() - 4 + filled_ / 8] |= static_cast<std::byte>(1u << (filled_ % 8));
        }
        filled_ = (filled_ + 1) % 32;
    }

    void bits(std::uint32_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            bit(((value >> i) & 1) != 0);
        }
    }

    const std::vector<std::byte>& bytes() const { return bytes_; }

private:
    std::vector<std::byte> bytes_;
    unsigned filled_ = 0;
};

struct ArithmeticCoding {
    using Table = Oodle0Table;
    using Writer = ArithmeticWriter;
    static constexpr BinkCoder coder = BinkCoder::Arithmetic;
    static Table table(std::uint32_t largest) { return Table(largest + 1); }
};

struct RangeCoding {
    using Table = Oodle1Table;
    using Writer = RangeWriter;
    static constexpr BinkCoder coder = BinkCoder::Range;
    static Table table(std::uint32_t largest) { return Table(largest, largest + 1); }
};

inline void append_u32(std::vector<std::byte>& bytes, std::size_t value) {
    for (int i = 0; i < 4; ++i) {
        bytes.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFF));
    }
}

// Compresses the coefficients of a plane. Those of the bands of differences have to be multiples of `scale`.
template <class Coding>
class PlaneCompressor {
public:
    PlaneCompressor(const BinkPlane& plane, std::uint32_t scale)
        : plane_(plane), scale_(static_cast<std::int32_t>(scale)) {}

    std::vector<std::byte> compress() {
        averages(plane_.band(0));
        for (std::size_t index = 1; index < BinkPlane::band_count; ++index) {
            differences(plane_.band(index));
        }
        rows_with_detail();

        const auto codes = writer_.finish();
        std::vector<std::byte> compressed;
        append_u32(compressed, codes.size());
        append_u32(compressed, bits_.bytes().size());
        compressed.insert(compressed.end(), codes.begin(), codes.end());
        compressed.insert(compressed.end(), bits_.bytes().begin(), bits_.bytes().end());
        return compressed;
    }

private:
    using Table = typename Coding::Table;
    using Band = BinkPlane::Band;

    static std::uint32_t size_of(std::int32_t value) { return static_cast<std::uint32_t>(std::abs(value)); }

    std::int32_t at(const Band& band, std::uint32_t x, std::uint32_t y) const {
        return plane_.samples[band.first + y * band.pitch + x];
    }

    bool same_throughout(const Band& band) const {
        for (std::uint32_t y = 0; y < band.height; ++y) {
            for (std::uint32_t x = 0; x < band.width; ++x) {
                if (at(band, x, y) != at(band, 0, 0)) {
                    return false;
                }
            }
        }
        return true;
    }

    void sign_of(std::int32_t value) {
        if (value != 0) {
            bits_.bit(value < 0);
        }
    }

    void averages(const Band& band) {
        const bool flat = same_throughout(band);
        bits_.bit(flat);
        if (flat) {
            bits_.bits(static_cast<std::uint16_t>(at(band, 0, 0)), 16);
            return;
        }
        // Each average is coded as its difference from a prediction: the one before it in the first row,
        // the one above it in the first column, and elsewhere the mean of the two.
        std::vector<std::int32_t> changes;
        for (std::uint32_t y = 0; y < band.height; ++y) {
            for (std::uint32_t x = y == 0 ? 1 : 0; x < band.width; ++x) {
                const std::int32_t expected = y == 0   ? at(band, x - 1, 0)
                                              : x == 0 ? at(band, 0, y - 1)
                                                       : (at(band, x, y - 1) + at(band, x - 1, y)) / 2;
                changes.push_back(at(band, x, y) - expected);
            }
        }
        std::uint32_t largest = 0;
        for (const std::int32_t change : changes) {
            largest = std::max(largest, size_of(change));
        }
        bits_.bits(largest, 16);
        bits_.bits(static_cast<std::uint16_t>(at(band, 0, 0)), 16);
        Table table = Coding::table(largest);
        for (const std::int32_t change : changes) {
            put(table, writer_, size_of(change), largest + 1);
            sign_of(change);
        }
    }

    // The magnitudes of the already coded neighbours of a value pick the table that codes it. The first
    // row has none above it and takes the row itself for that, two samples back.
    std::uint32_t context(const Band& band, std::uint32_t x, std::uint32_t y) const {
        const auto above = [&](std::uint32_t column) {
            return y != 0 ? at(band, column, y - 1) : at(band, column < 2 ? 0 : column - 2, 0);
        };
        const std::uint32_t before = x == 0 ? 0 : x - 1;
        const std::uint32_t left = size_of(x == 0 ? above(0) : at(band, x - 1, y));
        const std::uint32_t around = x + 1 == band.width
                                         ? 2 * left + size_of(above(before)) + size_of(above(x))
                                         : size_of(above(x + 1)) + size_of(above(before)) + size_of(above(x)) + left;
        return static_cast<std::uint32_t>(std::min(15, std::bit_width(around >> 2)));
    }

    static constexpr std::array<std::uint32_t, 4> long_value_runs{128, 256, 512, 1024};
    static constexpr std::array<std::uint32_t, 4> long_zero_runs{514, 1026, 2050, 3074};
    static constexpr std::uint32_t longest_plain_value_run = 59;
    static constexpr std::uint32_t shortest_zero_run = 3;
    static constexpr std::uint32_t longest_plain_zero_run = 253;

    struct Run {
        std::uint32_t symbol = 0;
        std::uint32_t length = 0;
    };

    static Run value_run_within(std::size_t length) {
        for (std::size_t i = long_value_runs.size(); i-- > 0;) {
            if (length >= long_value_runs[i]) {
                return {longest_plain_value_run + 1 + static_cast<std::uint32_t>(i), long_value_runs[i]};
            }
        }
        const auto plain = static_cast<std::uint32_t>(std::min<std::size_t>(length, longest_plain_value_run));
        return {plain, plain};
    }

    static Run zero_run_within(std::size_t length) {
        for (std::size_t i = long_zero_runs.size(); i-- > 0;) {
            if (length >= long_zero_runs[i]) {
                return {longest_plain_zero_run - 1 + static_cast<std::uint32_t>(i), long_zero_runs[i]};
            }
        }
        if (length < shortest_zero_run) {
            return {};
        }
        const auto plain = static_cast<std::uint32_t>(std::min<std::size_t>(length, longest_plain_zero_run));
        return {plain - 2, plain};
    }

    void differences(const Band& band) {
        bits_.bits(static_cast<std::uint32_t>(scale_), 16);
        const bool flat = same_throughout(band);
        bits_.bit(flat);
        if (flat) {
            bits_.bits(static_cast<std::uint16_t>(at(band, 0, 0) / scale_), 16);
            return;
        }
        const std::size_t count = std::size_t{band.width} * band.height;
        const auto value = [&](std::size_t index) {
            const std::int32_t sample = at(band, static_cast<std::uint32_t>(index % band.width),
                                           static_cast<std::uint32_t>(index / band.width));
            if (sample % scale_ != 0) {
                throw std::logic_error("a difference that the scale does not divide");
            }
            return sample / scale_;
        };
        const auto zeros_from = [&](std::size_t index) {
            std::size_t length = 0;
            while (index + length < count && value(index + length) == 0) {
                ++length;
            }
            return length;
        };

        std::uint32_t largest = 0;
        for (std::size_t index = 0; index < count; ++index) {
            largest = std::max(largest, size_of(value(index)));
        }
        bits_.bits(largest, 16);
        std::vector<Table> tables;
        const std::uint32_t largest_sample = largest * static_cast<std::uint32_t>(scale_);
        const std::uint32_t contexts = std::min(15, std::bit_width(largest_sample)) + 1;
        for (std::uint32_t i = 0; i < contexts; ++i) {
            tables.push_back(Coding::table(largest));
        }
        Table value_runs = Coding::table(63);
        Table zero_runs = Coding::table(255);

        writer_.plain(size_of(value(0)), largest + 1);
        sign_of(value(0));
        for (std::size_t index = 1; index < count;) {
            std::size_t values = 0;
            while (index + values < count && zeros_from(index + values) < shortest_zero_run) {
                ++values;
            }
            const Run value_run = value_run_within(values);
            const Run zero_run = value_run.length == values ? zero_run_within(zeros_from(index + values)) : Run{};
            put_or(value_runs, writer_, value_run.symbol, [&] { bits_.bits(value_run.symbol, 6); });
            put_or(zero_runs, writer_, zero_run.symbol, [&] { bits_.bits(zero_run.symbol, 8); });
            for (std::uint32_t i = 0; i < value_run.length; ++i, ++index) {
                const auto x = static_cast<std::uint32_t>(index % band.width);
                const auto y = static_cast<std::uint32_t>(index / band.width);
                put(tables[context(band, x, y)], writer_, size_of(value(index)), largest + 1);
                sign_of(value(index));
            }
            index += zero_run.length;
        }
    }

    void rows_with_detail() {
        const std::uint32_t rows = plane_.height;
        const auto without = static_cast<std::uint32_t>(
            std::count(plane_.rows_with_detail.begin(), plane_.rows_with_detail.end(), std::uint8_t{0}));
        writer_.plain(without, rows + 1);
        for (const std::uint8_t detail : plane_.rows_with_detail) {
            if (detail != 0) {
                writer_.put(without, rows - without, rows);
            } else {
                writer_.put(0, without, rows);
            }
        }
    }

    const BinkPlane& plane_;
    std::int32_t scale_;
    typename Coding::Writer writer_;
    BitWriter bits_;
};

template <class Coding>
std::vector<std::byte> compress_bink_plane(const BinkPlane& plane, std::uint32_t scale) {
    return PlaneCompressor<Coding>(plane, scale).compress();
}

// A row or column split into its averages, which come first, and its differences: the 9/7 wavelet in
// lifting steps, or sums and differences alone where the row or column is too short.
inline void split(std::vector<double>& samples, std::size_t shortest_filtered) {
    const std::size_t half = samples.size() / 2;
    std::vector<double> averages(half);
    std::vector<double> differences(half);
    for (std::size_t i = 0; i < half; ++i) {
        averages[i] = samples[2 * i];
        differences[i] = samples[2 * i + 1];
    }
    if (samples.size() < shortest_filtered) {
        for (std::size_t i = 0; i < half; ++i) {
            samples[i] = (averages[i] + differences[i]) / 2;
            samples[half + i] = averages[i] - differences[i];
        }
        return;
    }
    const auto next_average = [&](std::size_t i) { return averages[std::min(i + 1, half - 1)]; };
    const auto difference_before = [&](std::size_t i) { return differences[i == 0 ? 0 : i - 1]; };
    const auto step = [&](std::vector<double>& changed, double factor, auto&& neighbours) {
        for (std::size_t i = 0; i < half; ++i) {
            changed[i] += factor * neighbours(i);
        }
    };
    const auto around_difference = [&](std::size_t i) { return averages[i] + next_average(i); };
    const auto around_average = [&](std::size_t i) { return difference_before(i) + differences[i]; };
    step(differences, -1.586134342059924, around_difference);
    step(averages, -0.052980118572961, around_average);
    step(differences, 0.882911075530934, around_difference);
    step(averages, 0.443506852043971, around_average);
    constexpr double gain = 1.149604398860241;
    for (std::size_t i = 0; i < half; ++i) {
        samples[i] = averages[i] * gain;
        samples[half + i] = -differences[i] / gain;
    }
}

inline constexpr std::size_t shortest_filtered_row = 12;
inline constexpr std::size_t shortest_filtered_column = 10;

// The coefficients of a plane of samples, with the differences rounded to multiples of `scale`.
inline BinkPlane coefficients_of(std::span<const double> samples, std::uint32_t width, std::uint32_t height,
                                 std::uint32_t scale) {
    BinkPlane plane(width, height);
    std::vector<double> working(samples.begin(), samples.end());
    std::vector<double> line;
    for (std::uint32_t level = 0; level < BinkPlane::levels; ++level) {
        const std::uint32_t level_width = width >> level;
        const std::uint32_t level_height = height >> level;
        const std::size_t row_step = std::size_t{width} << level;
        const auto at = [&](std::uint32_t x, std::uint32_t y) -> double& { return working[y * row_step + x]; };

        for (std::uint32_t x = 0; x < level_width; ++x) {
            line.resize(level_height);
            for (std::uint32_t y = 0; y < level_height; ++y) {
                line[y] = at(x, y);
            }
            split(line, shortest_filtered_column);
            for (std::uint32_t y = 0; y < level_height / 2; ++y) {
                at(x, 2 * y) = line[y];
                at(x, 2 * y + 1) = line[level_height / 2 + y];
            }
        }
        for (std::uint32_t y = 0; y < level_height; ++y) {
            line.assign(&at(0, y), &at(0, y) + level_width);
            split(line, shortest_filtered_row);
            std::copy(line.begin(), line.end(), &at(0, y));
        }
    }

    const std::uint32_t last_step = 1u << BinkPlane::levels;
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const bool average = y % last_step == 0 && x < width / last_step;
            const long step = average ? 1 : static_cast<long>(scale);
            const std::size_t at = std::size_t{y} * width + x;
            plane.samples[at] = static_cast<std::int16_t>(std::lround(working[at] / static_cast<double>(step)) * step);
        }
        const auto row = plane.samples.begin() + static_cast<std::ptrdiff_t>(std::size_t{y} * width);
        plane.rows_with_detail[y] =
            std::any_of(row + width / 2, row + width, [](std::int16_t sample) { return sample != 0; });
    }
    return plane;
}

// Compresses an image of four bytes a pixel (RGBA) the way `flags` says.
inline std::vector<std::byte> compress_bink_image(std::span<const std::byte> rgba, std::uint32_t width,
                                                  std::uint32_t height, std::uint32_t flags, std::uint32_t scale = 1) {
    const bool has_alpha = (flags & bink_flags::alpha) != 0;
    std::vector<std::byte> compressed;
    if (width * height <= bink_decompressed_area) {
        for (std::size_t i = 0; i < rgba.size(); i += 4) {
            compressed.insert(compressed.end(), rgba.begin() + static_cast<std::ptrdiff_t>(i),
                              rgba.begin() + static_cast<std::ptrdiff_t>(i + (has_alpha ? 4 : 3)));
        }
        return compressed;
    }

    const std::uint32_t plane_width = (width + 15) / 16 * 16;
    const std::uint32_t plane_height = (height + 15) / 16 * 16;
    std::array<std::vector<double>, 4> planes;
    for (auto& plane : planes) {
        plane.resize(std::size_t{plane_width} * plane_height);
    }
    for (std::uint32_t y = 0; y < plane_height; ++y) {
        for (std::uint32_t x = 0; x < plane_width; ++x) {
            // Past the image's edges its last column and row are repeated.
            const std::size_t pixel = (std::size_t{std::min(y, height - 1)} * width + std::min(x, width - 1)) * 4;
            const auto colour = [&](std::size_t i) { return std::to_integer<int>(rgba[pixel + i]); };
            const std::size_t at = std::size_t{y} * plane_width + x;
            if ((flags & bink_flags::plain_colours) != 0) {
                for (std::size_t i = 0; i < 4; ++i) {
                    planes[i][at] = colour(i) * 4 + 2;
                }
            } else {
                const int red_less_green = colour(0) - colour(1);
                const int blue_less_green = colour(2) - colour(1);
                planes[0][at] = colour(1) + (red_less_green + blue_less_green) / 4;
                planes[1][at] = red_less_green;
                planes[2][at] = blue_less_green;
                planes[3][at] = colour(3);
            }
        }
    }

    append_u32(compressed, 0);
    for (std::size_t i = 0; i < (has_alpha ? 4u : 3u); ++i) {
        const auto plane = coefficients_of(planes[i], plane_width, plane_height, scale);
        const auto bytes = (flags & bink_flags::range_coder) != 0 ? compress_bink_plane<RangeCoding>(plane, scale)
                                                                  : compress_bink_plane<ArithmeticCoding>(plane, scale);
        compressed.insert(compressed.end(), bytes.begin(), bytes.end());
    }
    return compressed;
}

} // namespace gr2_compressor
