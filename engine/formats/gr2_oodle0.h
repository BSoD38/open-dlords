#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats::gr2 {

// The adaptive frequency table of one of the streams of an Oodle0 run. Entry 0 is the escape for every
// value that has no entry yet: after it the value itself follows in the stream.
class Oodle0Table {
public:
    static constexpr std::uint32_t weight_limit = 16384;

    explicit Oodle0Table(std::uint32_t distinct_values);

    struct Entry {
        std::uint32_t index = 0;
        std::uint32_t start = 0; // the cumulative weight before it
        std::uint32_t weight = 0;
    };

    // The sum of the weights. Halves them first if it has reached `weight_limit`.
    std::uint32_t total();
    Entry entry_at(std::uint32_t point) const;
    std::uint16_t value(std::uint32_t index) const { return values_[index]; }
    // True for entry 0: the value that the stream gives next is then to be passed to `learn`.
    bool count(std::uint32_t index);
    void learn(std::uint16_t value) { values_[used_] = value; }

    std::span<const std::uint32_t> weights() const { return {weights_.data(), used_ + 1}; }
    std::span<const std::uint16_t> values() const { return {values_.data(), used_ + 1}; }

private:
    static constexpr std::uint32_t bin_count = 16;

    std::uint32_t bin_of(std::uint32_t index) const;
    void lay_out_bins(std::uint32_t entries);
    void add(std::uint32_t index, std::uint32_t weight);
    void halve();

    std::uint32_t distinct_;
    std::uint32_t used_ = 0;
    std::vector<std::uint32_t> weights_;
    std::vector<std::uint16_t> values_;
    // Weights are summed in bins of 1 << bin_shift_ entries so that an entry is found without a full prefix
    // sum; the last bin takes every entry from last_bin_start_ on.
    std::uint32_t bin_shift_ = 0;
    std::uint32_t last_bin_start_ = 0;
    std::array<std::uint32_t, bin_count> bins_{};
    std::uint32_t total_ = 0;
};

// 32-bit little-endian words, read least significant bit first. Past the stream's end it reads zeros.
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

    // The first bit read is the least significant.
    std::uint32_t bits(unsigned count) {
        std::uint32_t value = 0;
        for (unsigned i = 0; i < count; ++i) {
            value |= bit() << i;
        }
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
    explicit ArithmeticDecoder(std::span<const std::byte> stream);

    // Where the code lies when the range between low_ and high_ is cut into `scale` parts.
    std::uint32_t point(std::uint32_t scale) const;
    void take(std::uint32_t start, std::uint32_t weight, std::uint32_t scale);
    // A value below `limit`, coded with a uniform distribution.
    std::uint32_t plain(std::uint32_t limit);

private:
    static constexpr std::uint32_t code_mask = 0x7FFFFFFF;

    std::uint64_t width() const { return std::uint64_t{high_ - low_} + 1; }

    BitSource bits_;
    std::uint32_t low_ = 0;
    std::uint32_t high_ = code_mask;
    std::uint32_t code_ = 0;
};

// The next value of a stream. `fresh` gives a value that has no entry in the table yet.
template <class Fresh>
std::uint32_t next_value_or(Oodle0Table& table, ArithmeticDecoder& coder, Fresh&& fresh) {
    const std::uint32_t scale = table.total();
    const auto entry = table.entry_at(coder.point(scale));
    coder.take(entry.start, entry.weight, scale);
    if (!table.count(entry.index)) {
        return table.value(entry.index);
    }
    const std::uint32_t value = fresh();
    table.learn(static_cast<std::uint16_t>(value));
    return value;
}

// Like `next_value_or`, but the coder decodes a new value below `limit` itself.
inline std::uint32_t next_value(Oodle0Table& table, ArithmeticDecoder& coder, std::uint32_t limit) {
    return next_value_or(table, coder, [&] { return coder.plain(limit); });
}

} // namespace odl::formats::gr2
