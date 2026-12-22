#include "gr2_oodle0.h"

#include "gr2_packing.h"
#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace odl::formats::gr2 {

namespace {

constexpr std::uint32_t code_bits = 31;
constexpr std::uint32_t code_mask = 0x7FFFFFFF;
constexpr std::uint32_t top_bit = 0x40000000;
constexpr std::uint32_t second_bit = 0x20000000;

constexpr std::uint32_t low_reach_bits = 2;

// 32-bit little-endian words, read from the lowest bit up. Past the stream's end it reads zeros.
class BitSource {
public:
    explicit BitSource(std::span<const std::byte> bytes) : bytes_(bytes) {}

    std::uint32_t bit() {
        if (left_ == 0) {
            word_ = 0;
            for (std::size_t i = 0; i < 4 && position_ < bytes_.size(); ++i, ++position_) {
                word_ |= std::to_integer<std::uint32_t>(bytes_[position_]) << (8 * i);
            }
            left_ = 32;
        }
        const std::uint32_t value = word_ & 1;
        word_ >>= 1;
        --left_;
        return value;
    }

private:
    std::span<const std::byte> bytes_;
    std::size_t position_ = 0;
    std::uint32_t word_ = 0;
    unsigned left_ = 0;
};

// An arithmetic decoder of 31 bits: the code read so far always lies between low_ and high_.
class ArithmeticDecoder {
public:
    explicit ArithmeticDecoder(std::span<const std::byte> stream) : bits_(stream) {
        for (std::uint32_t i = 0; i < code_bits; ++i) {
            code_ = (code_ << 1) | bits_.bit();
        }
    }

    std::uint32_t point(std::uint32_t scale) const {
        if (scale == 0) {
            throw FormatError("gr2: an Oodle0 stream with a value that has no range");
        }
        return static_cast<std::uint32_t>(((std::uint64_t{code_ - low_} + 1) * scale - 1) / width());
    }

    void take(std::uint32_t start, std::uint32_t weight, std::uint32_t scale) {
        const std::uint64_t whole = width();
        high_ = low_ + static_cast<std::uint32_t>(whole * (start + weight) / scale) - 1;
        low_ = low_ + static_cast<std::uint32_t>(whole * start / scale);
        for (;;) {
            if (((low_ ^ high_) & top_bit) == 0) {
                low_ = (low_ << 1) & code_mask;
                high_ = ((high_ << 1) | 1) & code_mask;
                code_ = ((code_ << 1) | bits_.bit()) & code_mask;
            } else if ((low_ & second_bit) != 0 && (high_ & second_bit) == 0) {
                // low_ starts 01 and high_ 10: the second bit goes and the first stays.
                low_ = (low_ & (second_bit - 1)) << 1;
                high_ = ((high_ << 1) | top_bit | 1) & code_mask;
                code_ = (((code_ ^ second_bit) << 1) | bits_.bit()) & code_mask;
            } else {
                return;
            }
        }
    }

    // A value below `limit` that is coded with the same weight as every other.
    std::uint32_t plain(std::uint32_t limit) {
        const std::uint32_t value = point(limit);
        take(value, 1, limit);
        return value;
    }

private:
    std::uint64_t width() const { return std::uint64_t{high_ - low_} + 1; }

    BitSource bits_;
    std::uint32_t low_ = 0;
    std::uint32_t high_ = code_mask;
    std::uint32_t code_ = 0;
};

std::uint32_t next_value(Oodle0Table& table, ArithmeticDecoder& coder, std::uint32_t limit) {
    const std::uint32_t scale = table.total();
    const auto entry = table.entry_at(coder.point(scale));
    coder.take(entry.start, entry.weight, scale);
    if (!table.count(entry.index)) {
        return table.value(entry.index);
    }
    const std::uint32_t value = coder.plain(limit);
    table.learn(static_cast<std::uint16_t>(value));
    return value;
}

std::vector<Oodle0Table> length_tables(const RunSettings& settings) {
    std::vector<Oodle0Table> tables;
    tables.reserve(length_symbols);
    for (std::uint32_t before = 0; before < length_symbols; ++before) {
        tables.emplace_back(settings.distinct_lengths_after(before));
    }
    return tables;
}

} // namespace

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
    while (bin + 1 < bin_count && point >= start + bins_[bin]) {
        start += bins_[bin];
        ++bin;
    }
    for (std::uint32_t index = bin + 1 < bin_count ? bin << bin_shift_ : last_bin_start_; index <= used_; ++index) {
        if (point < start + weights_[index]) {
            return {index, start, weights_[index]};
        }
        start += weights_[index];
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
        // An entry that has come up once at most goes, and the last entry takes its place.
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

std::vector<std::byte> unpack_oodle0(std::span<const std::byte> packed, const SectionRuns& runs) {
    const auto settings = read_run_settings(packed);
    ArithmeticDecoder coder(packed_stream(packed));
    std::vector<std::byte> data(runs.size);

    std::size_t position = 0;
    for (std::size_t run = 0; run < run_count; ++run) {
        const std::size_t end = runs.end_of(run);
        if (position >= end) {
            continue;
        }
        const RunSettings& run_settings = settings[run];
        const std::uint32_t low_reach_limit = std::min(run_settings.reach, 1u << low_reach_bits);
        Oodle0Table literals(run_settings.distinct_literals);
        Oodle0Table low_reaches(low_reach_limit);
        Oodle0Table high_reaches(run_settings.distinct_reaches);
        auto lengths = length_tables(run_settings);

        std::uint32_t length_symbol = 0;
        std::uint32_t unpacked = 0;
        while (position < end) {
            length_symbol = next_value(lengths[length_symbol], coder, length_symbols);
            if (length_symbol == 0) {
                const std::uint32_t literal = next_value(literals, coder, run_settings.literal_limit);
                if (literal > 0xFF) {
                    throw FormatError("gr2: an Oodle0 stream with a literal that is no byte");
                }
                data[position++] = static_cast<std::byte>(literal);
                ++unpacked;
                continue;
            }

            const std::uint32_t length = copy_length(length_symbol);
            const std::uint32_t low = next_value(low_reaches, coder, low_reach_limit);
            const std::uint32_t high = next_value(
                high_reaches, coder, (std::min(run_settings.reach, unpacked) >> low_reach_bits) + 1);
            const std::size_t distance = std::size_t{low} + 1 + (std::size_t{high} << low_reach_bits);
            if (distance > position || length > data.size() - position) {
                throw FormatError("gr2: an Oodle0 stream with a copy from outside the section");
            }
            for (std::uint32_t i = 0; i < length; ++i, ++position) {
                data[position] = data[position - distance];
            }
            unpacked += length;
        }
    }
    return data;
}

} // namespace odl::formats::gr2
