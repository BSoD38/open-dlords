#include "engine/formats/gr2_bink.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_oodle0.h"
#include "engine/formats/gr2_oodle1.h"

#include <algorithm>
#include <array>
#include <bit>

namespace odl::formats::gr2 {

namespace {

// Four times the largest dimension Granny's exporters gave the game's textures; keeps a corrupt size from
// allocating all the memory there is.
constexpr std::uint32_t max_side = 4096;

constexpr unsigned value_run_bits = 6;
constexpr std::uint32_t value_run_symbols = 1u << value_run_bits;
constexpr std::uint32_t first_long_value_run = 60;
constexpr std::array<std::uint32_t, 4> long_value_runs{128, 256, 512, 1024};
constexpr unsigned zero_run_bits = 8;
constexpr std::uint32_t zero_run_symbols = 1u << zero_run_bits;
constexpr std::uint32_t first_long_zero_run = 252;
constexpr std::array<std::uint32_t, 4> long_zero_runs{512, 1024, 2048, 3072};
// One or two zeros are coded as values, so the shortest zero run has length three and symbol 1.
constexpr std::uint32_t zero_run_base = 2;

struct ArithmeticCoding {
    using Table = Oodle0Table;
    using Decoder = ArithmeticDecoder;
    static Table table(std::uint32_t max_value) { return Table(max_value + 1); }
};

struct RangeCoding {
    using Table = Oodle1Table;
    using Decoder = RangeDecoder;
    static Table table(std::uint32_t max_value) { return Table(max_value, max_value + 1); }
};

std::uint32_t magnitude(std::int32_t value) {
    const auto bits = static_cast<std::uint32_t>(value);
    return value < 0 ? 0u - bits : bits;
}

// The context, the table that codes a value, is selected by the magnitude of its neighbours.
std::uint32_t context_of(std::uint32_t neighbours) {
    return std::min<std::uint32_t>(15, static_cast<std::uint32_t>(std::bit_width(neighbours)));
}

template <class Coding>
class PlaneReader {
public:
    PlaneReader(std::span<const std::byte> codes, std::span<const std::byte> bits, BinkPlane& plane)
        : decoder_(codes), bits_(bits), plane_(plane) {}

    void read() {
        read_averages(plane_.band(0));
        for (std::size_t index = 1; index < BinkPlane::band_count; ++index) {
            read_differences(plane_.band(index));
        }
        read_rows_with_detail();
    }

private:
    using Table = typename Coding::Table;
    using Band = BinkPlane::Band;

    std::int16_t& at(std::size_t index) { return plane_.samples[index]; }

    void fill(const Band& band, std::int16_t value) {
        for (std::uint32_t row = 0; row < band.height; ++row) {
            const auto start = plane_.samples.begin() + static_cast<std::ptrdiff_t>(band.first + row * band.pitch);
            std::fill_n(start, band.width, value);
        }
    }

    std::int32_t with_sign(std::uint32_t size) {
        if (size == 0) {
            return 0;
        }
        return bits_.bit() != 0 ? -static_cast<std::int32_t>(size) : static_cast<std::int32_t>(size);
    }

    // Each low-pass coefficient is coded as its delta from the ones before it.
    void read_averages(const Band& band) {
        if (bits_.bit() != 0) {
            fill(band, static_cast<std::int16_t>(bits_.bits(16)));
            return;
        }
        const std::uint32_t largest = bits_.bits(16);
        Table table = Coding::table(largest);
        const auto change = [&] { return with_sign(next_value(table, decoder_, largest + 1)); };

        auto value = static_cast<std::int32_t>(bits_.bits(16));
        at(band.first) = static_cast<std::int16_t>(value);
        for (std::uint32_t x = 1; x < band.width; ++x) {
            value += change();
            at(band.first + x) = static_cast<std::int16_t>(value);
        }
        for (std::uint32_t y = 1; y < band.height; ++y) {
            const std::size_t row = band.first + y * band.pitch;
            const std::size_t above = row - band.pitch;
            value = at(above) + change();
            at(row) = static_cast<std::int16_t>(value);
            for (std::uint32_t x = 1; x < band.width; ++x) {
                value = (at(above + x) + value) / 2 + change();
                at(row + x) = static_cast<std::int16_t>(value);
            }
        }
    }

    // The high-pass coefficients come as alternating runs of values and of zeros, in raster order.
    void read_differences(const Band& band) {
        const std::uint32_t scale = bits_.bits(16);
        if (bits_.bit() != 0) {
            fill(band, static_cast<std::int16_t>(bits_.bits(16) * scale));
            return;
        }
        const std::uint32_t largest = bits_.bits(16);
        std::vector<Table> tables;
        const std::uint32_t contexts = context_of(largest * scale) + 1;
        tables.reserve(contexts);
        for (std::uint32_t i = 0; i < contexts; ++i) {
            tables.push_back(Coding::table(largest));
        }
        Table value_runs = Coding::table(value_run_symbols - 1);
        Table zero_runs = Coding::table(zero_run_symbols - 1);

        const auto scaled = [&](std::uint32_t size) {
            return static_cast<std::int32_t>(static_cast<std::uint32_t>(with_sign(size)) * scale);
        };
        const auto value_after = [&](std::uint32_t neighbours) {
            const std::uint32_t context = context_of(neighbours >> 2);
            if (context >= tables.size()) {
                throw FormatError("gr2: a compressed texture with values larger than its band says");
            }
            return scaled(next_value(tables[context], decoder_, largest + 1));
        };

        const std::int32_t first = scaled(decoder_.plain(largest + 1));
        at(band.first) = static_cast<std::int16_t>(first);

        // The neighbours of the next value: above, above left and left. In the first row the row itself
        // stands in for the one above, two samples back.
        std::int32_t above = first;
        std::int32_t above_left = first;
        std::int32_t left = first;
        std::size_t out = band.first + 1;
        std::size_t above_right = band.first;
        std::uint32_t left_in_row = band.width - 1;
        std::uint32_t rows_left = band.height;

        const auto next_row = [&] {
            if (--rows_left == 0) {
                return false;
            }
            out += band.pitch - band.width;
            above = above_left = left = at(out - band.pitch);
            above_right = out - band.pitch + 1;
            left_in_row = band.width;
            return true;
        };
        if (band.width == 1 && !next_row()) {
            return;
        }

        std::size_t empty_turns = 0;
        for (;;) {
            std::uint32_t values = next_value_or(value_runs, decoder_, [&] { return bits_.bits(value_run_bits); });
            if (values >= first_long_value_run) {
                values = long_value_runs[values - first_long_value_run];
            }
            std::uint32_t zeros = next_value_or(zero_runs, decoder_, [&] { return bits_.bits(zero_run_bits); });
            if (zeros >= first_long_zero_run) {
                zeros = long_zero_runs[zeros - first_long_zero_run] + zero_run_base;
            } else if (zeros != 0) {
                zeros += zero_run_base;
            }
            if (values == 0 && zeros == 0 && ++empty_turns > std::size_t{band.width} * band.height) {
                throw FormatError("gr2: a compressed texture whose runs do not fill its band");
            }

            for (; values != 0; --values) {
                if (left_in_row > 1) {
                    const std::int32_t next_above = at(above_right);
                    const std::int32_t value = value_after(magnitude(next_above) + magnitude(above_left) +
                                                           magnitude(above) + magnitude(left));
                    at(out++) = static_cast<std::int16_t>(value);
                    ++above_right;
                    --left_in_row;
                    above_left = above;
                    above = next_above;
                    left = value;
                } else {
                    const auto twice_left = static_cast<std::int32_t>(static_cast<std::uint32_t>(left) * 2);
                    at(out++) = static_cast<std::int16_t>(
                        value_after(magnitude(twice_left) + magnitude(above_left) + magnitude(above)));
                    if (!next_row()) {
                        return;
                    }
                }
            }
            while (zeros != 0) {
                const std::uint32_t here = std::min(zeros, left_in_row);
                std::fill_n(plane_.samples.begin() + static_cast<std::ptrdiff_t>(out), here, std::int16_t{0});
                out += here;
                zeros -= here;
                if (here < left_in_row) {
                    above_right += here;
                    left_in_row -= here;
                    above_left = at(above_right - 2);
                    above = at(above_right - 1);
                    left = 0;
                } else if (!next_row()) {
                    return;
                }
            }
        }
    }

    void read_rows_with_detail() {
        const std::uint32_t rows = plane_.height;
        const std::uint32_t without = decoder_.plain(rows + 1);
        for (std::uint32_t row = 0; row < rows; ++row) {
            const bool detail = decoder_.point(rows) >= without;
            if (detail) {
                decoder_.take(without, rows - without, rows);
            } else {
                decoder_.take(0, without, rows);
            }
            plane_.rows_with_detail[row] = detail ? 1 : 0;
        }
    }

    typename Coding::Decoder decoder_;
    BitSource bits_;
    BinkPlane& plane_;
};

// The two filters of the 9/7 wavelet, in 16.16 fixed point. A row or column shorter than the limit for its direction
// is reconstructed from sums and differences alone.
constexpr std::uint32_t min_filtered_row = 12;
constexpr std::uint32_t min_filtered_column = 10;

constexpr std::int32_t average_0 = 0xC9DA;
constexpr std::int32_t average_1 = -0x0A6B;
constexpr std::int32_t average_to_odd_0 = 0x6B08;
constexpr std::int32_t average_to_odd_1 = -0x1086;
constexpr std::int32_t difference_to_even_0 = 0x609D;
constexpr std::int32_t difference_to_even_1 = -0x061B;
constexpr std::int32_t difference_0 = -0xDA4A;
constexpr std::int32_t difference_1 = 0x1C52;
constexpr std::int32_t difference_2 = -0x09AF;

// Rounds a 16.16 value to the nearest integer in the same two steps as Granny. The result differs from a single step
// when a sum wraps.
std::int16_t in_65536ths(std::uint32_t sum) {
    const auto sign_of = [](std::uint32_t value) { return static_cast<std::int32_t>(value) >> 31; };
    const std::uint32_t nudged = sum + static_cast<std::uint32_t>(sign_of(sum) ^ 0x7FFF);
    const std::uint32_t floored = nudged + static_cast<std::uint32_t>(sign_of(nudged) & 0xFFFF);
    return static_cast<std::int16_t>(static_cast<std::int32_t>(floored) >> 16);
}

std::int16_t halved(std::int32_t sum) {
    return static_cast<std::int16_t>((sum + ((sum >> 31) ^ 1)) / 2);
}

// Reconstructs a row or column from its low-pass and its high-pass coefficients; the latter are empty when
// it has none. Past either end both are mirrored the way the samples themselves would be.
void merge(std::span<const std::int16_t> averages, std::span<const std::int16_t> differences,
           std::span<std::int16_t> out, std::uint32_t min_filtered) {
    const auto count = static_cast<std::ptrdiff_t>(averages.size());
    if (out.size() < min_filtered) {
        for (std::ptrdiff_t i = 0; i < count; ++i) {
            if (differences.empty()) {
                out[2 * i] = out[2 * i + 1] = averages[i];
            } else {
                out[2 * i] = halved(2 * averages[i] + differences[i]);
                out[2 * i + 1] = halved(2 * averages[i] - differences[i]);
            }
        }
        return;
    }

    const auto average = [&](std::ptrdiff_t i) -> std::uint32_t {
        const std::ptrdiff_t mirrored = i < 0 ? -i : i >= count ? 2 * count - 1 - i : i;
        return static_cast<std::uint32_t>(std::int32_t{averages[mirrored]});
    };
    const auto difference = [&](std::ptrdiff_t i) -> std::uint32_t {
        if (differences.empty()) {
            return 0;
        }
        const std::ptrdiff_t mirrored = i < 0 ? -i - 1 : i >= count ? 2 * count - 2 - i : i;
        return static_cast<std::uint32_t>(std::int32_t{differences[mirrored]});
    };
    const auto times = [](std::uint32_t value, std::int32_t factor) {
        return value * static_cast<std::uint32_t>(factor);
    };

    // The coefficients around i, from i - 1 or i - 2 up to i + 2.
    std::uint32_t a0 = average(-1), a1 = average(0), a2 = average(1);
    std::uint32_t d0 = difference(-2), d1 = difference(-1), d2 = difference(0), d3 = difference(1);
    for (std::ptrdiff_t i = 0; i < count; ++i) {
        const std::uint32_t a3 = average(i + 2);
        const std::uint32_t d4 = difference(i + 2);
        out[2 * i] = in_65536ths(times(a1, average_0) + times(a0 + a2, average_1) +
                                 times(d1 + d2, difference_to_even_0) + times(d0 + d3, difference_to_even_1));
        out[2 * i + 1] = in_65536ths(times(a1 + a2, average_to_odd_0) + times(a0 + a3, average_to_odd_1) +
                                     times(d2, difference_0) + times(d1 + d3, difference_1) +
                                     times(d0 + d4, difference_2));
        a0 = a1, a1 = a2, a2 = a3;
        d0 = d1, d1 = d2, d2 = d3, d3 = d4;
    }
}

std::uint8_t as_byte(std::int32_t value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
}

std::uint32_t rounded_up(std::uint32_t size) {
    return (size + BinkPlane::size_step - 1) / BinkPlane::size_step * BinkPlane::size_step;
}

} // namespace

BinkPlane::BinkPlane(std::uint32_t plane_width, std::uint32_t plane_height)
    : width(plane_width), height(plane_height), samples(std::size_t{plane_width} * plane_height),
      rows_with_detail(plane_height, 1) {
    if (width == 0 || height == 0 || width % size_step != 0 || height % size_step != 0) {
        throw FormatError("gr2: a plane of a compressed texture with a size that it cannot have");
    }
}

BinkPlane::Band BinkPlane::band(std::size_t index) const {
    // A level's low-pass band and its horizontal high-pass band share the rows that are a multiple of its
    // step: low-pass on the left, high-pass on the right. The rows halfway between hold the vertical
    // high-pass band, and on the right the diagonal one.
    const std::uint32_t level = index == 0 ? levels : levels - static_cast<std::uint32_t>(index - 1) / 3;
    const std::size_t kind = index == 0 ? 0 : (index - 1) % 3 + 1;
    Band band;
    band.width = width >> level;
    band.height = height >> level;
    band.pitch = std::size_t{width} << level;
    band.first = (kind & 1 ? band.width : 0) + (kind & 2 ? band.pitch / 2 : 0);
    return band;
}

std::size_t read_bink_plane(std::span<const std::byte> compressed, BinkCoder coder, BinkPlane& plane) {
    ByteReader reader(compressed);
    const std::size_t code_size = reader.read<std::uint32_t>();
    const std::size_t bit_size = reader.read<std::uint32_t>();
    const auto codes = reader.read_bytes(code_size);
    const auto bits = reader.read_bytes(bit_size);
    if (coder == BinkCoder::Arithmetic) {
        PlaneReader<ArithmeticCoding>(codes, bits, plane).read();
    } else {
        PlaneReader<RangeCoding>(codes, bits, plane).read();
    }
    return reader.position();
}

void inverse_bink_wavelet(BinkPlane& plane) {
    std::vector<std::int16_t> rows;
    std::vector<std::int16_t> column;
    std::vector<std::int16_t> merged;
    for (std::uint32_t level = BinkPlane::levels; level-- > 0;) {
        const std::uint32_t width = plane.width >> level;
        const std::uint32_t height = plane.height >> level;
        const std::size_t pitch = std::size_t{plane.width} << level;
        const bool last = level == 0;

        rows.resize(std::size_t{width} * height);
        for (std::uint32_t y = 0; y < height; ++y) {
            const std::span<const std::int16_t> row(plane.samples.data() + y * pitch, width);
            const bool detail = !last || plane.rows_with_detail[y] != 0;
            merge(row.first(width / 2), detail ? row.last(width / 2) : std::span<const std::int16_t>{},
                  std::span(rows.data() + std::size_t{y} * width, width), min_filtered_row);
        }

        column.resize(height);
        merged.resize(height);
        for (std::uint32_t x = 0; x < width; ++x) {
            // The low-pass coefficients are the even rows, the high-pass the odd ones.
            for (std::uint32_t y = 0; y < height; ++y) {
                column[y / 2 + (y % 2) * (height / 2)] = rows[std::size_t{y} * width + x];
            }
            const std::span<const std::int16_t> halves(column);
            merge(halves.first(height / 2), halves.last(height / 2), merged, min_filtered_column);
            for (std::uint32_t y = 0; y < height; ++y) {
                plane.samples[y * pitch + x] = merged[y];
            }
        }
    }
}

std::vector<std::byte> decompress_bink_image(std::span<const std::byte> compressed, std::uint32_t width,
                                             std::uint32_t height, std::uint32_t flags) {
    if (width == 0 || height == 0 || width > max_side || height > max_side) {
        throw FormatError("gr2: a compressed texture with a size that it cannot have");
    }
    const bool has_alpha = (flags & bink_flags::alpha) != 0;
    const std::size_t pixels = std::size_t{width} * height;
    std::vector<std::byte> image(pixels * 4);

    if (pixels <= bink_decompressed_area) {
        const std::size_t stored = has_alpha ? 4 : 3;
        if (compressed.size() < pixels * stored) {
            throw FormatError("gr2: a small texture with too few bytes for its pixels");
        }
        for (std::size_t i = 0; i < pixels; ++i) {
            std::copy_n(compressed.begin() + static_cast<std::ptrdiff_t>(i * stored), stored,
                        image.begin() + static_cast<std::ptrdiff_t>(i * 4));
            if (!has_alpha) {
                image[i * 4 + 3] = std::byte{0xFF};
            }
        }
        return image;
    }

    const BinkCoder coder = (flags & bink_flags::range_coder) != 0 ? BinkCoder::Range : BinkCoder::Arithmetic;
    const std::uint32_t plane_width = rounded_up(width);
    const std::uint32_t plane_height = rounded_up(height);
    const std::size_t plane_count = has_alpha ? 4 : 3;

    // The stream starts with the size of the scratch buffer Granny's own decoder needs.
    std::size_t offset = 4;
    std::vector<BinkPlane> planes;
    planes.reserve(plane_count);
    for (std::size_t i = 0; i < plane_count; ++i) {
        if (offset > compressed.size()) {
            throw FormatError("gr2: a compressed texture that ends before its planes do");
        }
        BinkPlane& plane = planes.emplace_back(plane_width, plane_height);
        offset += read_bink_plane(compressed.subspan(offset), coder, plane);
        inverse_bink_wavelet(plane);
    }

    const bool plain_colours = (flags & bink_flags::plain_colours) != 0;
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t at = std::size_t{y} * plane_width + x;
            const std::int32_t first = planes[0].samples[at];
            const std::int32_t second = planes[1].samples[at];
            const std::int32_t third = planes[2].samples[at];
            const std::int32_t fourth = has_alpha ? planes[3].samples[at] : 255;
            std::array<std::int32_t, 4> colour;
            if (plain_colours) {
                colour = {first >> 2, second >> 2, third >> 2, has_alpha ? fourth >> 2 : fourth};
            } else {
                // The first plane is luma (a mean of the colours), the others are red and blue minus green.
                const std::int32_t green = first - (second + third) / 4;
                colour = {second + green, green, third + green, fourth};
            }
            const std::size_t pixel = (std::size_t{y} * width + x) * 4;
            for (std::size_t i = 0; i < 4; ++i) {
                image[pixel + i] = static_cast<std::byte>(as_byte(colour[i]));
            }
        }
    }
    return image;
}

} // namespace odl::formats::gr2
