#include "engine/formats/gr2_oodle0.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_compression.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace odl::formats::gr2 {

namespace {

constexpr std::uint32_t code_bits = 31;
constexpr std::uint32_t top_bit = 0x40000000;
constexpr std::uint32_t second_bit = 0x20000000;

constexpr std::uint32_t low_distance_bits = 2;

std::vector<Oodle0Table> length_tables(const RunSettings& settings) {
    std::vector<Oodle0Table> tables;
    tables.reserve(length_symbols);
    for (std::uint32_t before = 0; before < length_symbols; ++before) {
        tables.emplace_back(settings.distinct_lengths_after(before));
    }
    return tables;
}

} // namespace

ArithmeticDecoder::ArithmeticDecoder(std::span<const std::byte> stream) : bits_(stream) {
    for (std::uint32_t i = 0; i < code_bits; ++i) {
        code_ = (code_ << 1) | bits_.bit();
    }
}

std::uint32_t ArithmeticDecoder::point(std::uint32_t scale) const {
    if (scale == 0) {
        throw FormatError("gr2: an Oodle0 stream with a value that has no range");
    }
    return static_cast<std::uint32_t>(((std::uint64_t{code_ - low_} + 1) * scale - 1) / width());
}

void ArithmeticDecoder::take(std::uint32_t start, std::uint32_t weight, std::uint32_t scale) {
    const std::uint64_t current_width = width();
    std::uint32_t high = low_ + static_cast<std::uint32_t>(current_width * (start + weight) / scale) - 1;
    std::uint32_t low = low_ + static_cast<std::uint32_t>(current_width * start / scale);
    std::uint32_t code = code_;
    for (;;) {
        if (((low ^ high) & top_bit) == 0) {
            low = (low << 1) & code_mask;
            high = ((high << 1) | 1) & code_mask;
            code = ((code << 1) | bits_.bit()) & code_mask;
        } else if ((low & second_bit) != 0 && (high & second_bit) == 0) {
            // Underflow: low starts 01 and high 10, so the second bit is dropped and the first kept.
            low = (low & (second_bit - 1)) << 1;
            high = ((high << 1) | top_bit | 1) & code_mask;
            code = (((code ^ second_bit) << 1) | bits_.bit()) & code_mask;
        } else {
            break;
        }
    }
    low_ = low;
    high_ = high;
    code_ = code;
}

std::uint32_t ArithmeticDecoder::plain(std::uint32_t limit) {
    const std::uint32_t value = point(limit);
    take(value, 1, limit);
    return value;
}

Oodle0Table::Oodle0Table(std::uint32_t distinct_values)
    : distinct_(distinct_values), weights_((std::size_t{distinct_values} + 5) & ~std::size_t{3}),
      values_(weights_.size()) {
    lay_out_bins(distinct_values + 1);
    add(0, 3);
}

std::uint32_t Oodle0Table::total() {
    if (total_ >= weight_limit) {
        halve();
    }
    return total_;
}

Oodle0Table::Entry Oodle0Table::entry_at(std::uint32_t point) const {
    std::uint32_t start = 0;
    std::uint32_t bin = 0;
    for (; bin + 1 < bin_count; ++bin) {
        const std::uint32_t end = start + bins_[bin];
        if (point < end) {
            break;
        }
        start = end;
    }
    const std::span weights = this->weights();
    for (std::size_t index = bin + 1 < bin_count ? bin << bin_shift_ : last_bin_start_; index < weights.size(); ++index) {
        const std::uint32_t weight = weights[index];
        if (point < start + weight) {
            return {static_cast<std::uint32_t>(index), start, weight};
        }
        start += weight;
    }
    throw FormatError("gr2: an Oodle0 stream with a value outside its table");
}

bool Oodle0Table::count(std::uint32_t index) {
    add(index, 1);
    if (index != 0) {
        return false;
    }
    if (used_ + 1 >= weights_.size()) {
        throw FormatError("gr2: an Oodle0 stream with more values than it says it has");
    }
    ++used_;
    add(used_, 2);
    if (used_ == distinct_) {
        bins_[bin_of(0)] -= weights_[0];
        total_ -= weights_[0];
        weights_[0] = 0;
    }
    return true;
}

std::uint32_t Oodle0Table::bin_of(std::uint32_t index) const {
    return index < last_bin_start_ ? index >> bin_shift_ : bin_count - 1;
}

void Oodle0Table::lay_out_bins(std::uint32_t entries) {
    if (entries < 6) {
        bin_shift_ = 15;
        last_bin_start_ = 0;
        return;
    }
    std::uint32_t smallest_last_bin = std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t shift = 0; shift < 16; ++shift) {
        const std::uint32_t size = 1u << shift;
        const std::uint32_t bins = std::min((entries + size - 1) / size, bin_count);
        const std::uint32_t last_bin = std::max(entries - size * (bins - 1), size);
        if (last_bin < smallest_last_bin) {
            smallest_last_bin = last_bin;
            bin_shift_ = shift;
        }
        if (size > entries) {
            break;
        }
    }
    last_bin_start_ = (bin_count - 1) << bin_shift_;
}

void Oodle0Table::add(std::uint32_t index, std::uint32_t weight) {
    weights_[index] += weight;
    bins_[bin_of(index)] += weight;
    total_ += weight;
}

void Oodle0Table::halve() {
    lay_out_bins(used_ + 1);
    weights_[0] /= 2;

    std::uint32_t heaviest = 0;
    for (std::uint32_t index = 1; index <= used_; ++index) {
        // An entry of weight 1 or less is removed, and the last entry takes its place.
        while (index <= used_ && weights_[index] <= 1) {
            weights_[index] = weights_[used_];
            values_[index] = values_[used_];
            weights_[used_] = 0;
            --used_;
        }
        if (index > used_) {
            break;
        }
        weights_[index] /= 2;
        if (heaviest == 0 || weights_[index] > weights_[heaviest]) {
            heaviest = index;
        }
    }

    if (heaviest != 0) {
        const std::uint32_t front =
            std::max(used_ < last_bin_start_ ? (used_ >> bin_shift_) << bin_shift_ : last_bin_start_, 1u);
        std::swap(weights_[heaviest], weights_[front]);
        std::swap(values_[heaviest], values_[front]);
    }
    if (used_ != distinct_ && weights_[0] == 0) {
        weights_[0] = 2;
    }

    bins_.fill(0);
    total_ = 0;
    for (std::uint32_t index = 0; index <= used_; ++index) {
        bins_[bin_of(index)] += weights_[index];
        total_ += weights_[index];
    }
}

std::vector<std::byte> decompress_oodle0(std::span<const std::byte> compressed, const SectionRuns& runs) {
    const auto settings = read_run_settings(compressed);
    ArithmeticDecoder coder(compressed_stream(compressed));
    std::vector<std::byte> data(runs.size);

    std::size_t position = 0;
    for (std::size_t run = 0; run < run_count; ++run) {
        const std::size_t end = runs.end_of(run);
        if (position >= end) {
            continue;
        }
        const RunSettings& run_settings = settings[run];
        const std::uint32_t low_distance_limit = std::min(run_settings.max_distance, 1u << low_distance_bits);
        Oodle0Table literals(run_settings.distinct_literals);
        Oodle0Table low_reaches(low_distance_limit);
        Oodle0Table high_distances(run_settings.distinct_distances);
        auto lengths = length_tables(run_settings);

        std::uint32_t length_symbol = 0;
        std::uint32_t decompressed = 0;
        while (position < end) {
            length_symbol = next_value(lengths[length_symbol], coder, length_symbols);
            if (length_symbol == 0) {
                const std::uint32_t literal = next_value(literals, coder, run_settings.literal_limit);
                if (literal > 0xFF) {
                    throw FormatError("gr2: an Oodle0 stream with a literal that is no byte");
                }
                data[position++] = static_cast<std::byte>(literal);
                ++decompressed;
                continue;
            }

            const std::uint32_t length = copy_length(length_symbol);
            const std::uint32_t low = next_value(low_reaches, coder, low_distance_limit);
            const std::uint32_t high = next_value(
                high_distances, coder, (std::min(run_settings.max_distance, decompressed) >> low_distance_bits) + 1);
            const std::size_t distance = std::size_t{low} + 1 + (std::size_t{high} << low_distance_bits);
            if (distance > position || length > data.size() - position) {
                throw FormatError("gr2: an Oodle0 stream with a copy from outside the section");
            }
            for (std::uint32_t i = 0; i < length; ++i, ++position) {
                data[position] = data[position - distance];
            }
            decompressed += length;
        }
    }
    return data;
}

} // namespace odl::formats::gr2
