#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats::gr2 {

// How often each value has come up so far in one of the streams of an Oodle1 run. Entry 0 stands for the
// values without a share of the scale: those that have no entry yet, and those that got one after the
// shares were last worked out.
class Oodle1Table {
public:
    static constexpr std::uint32_t scale = 0x4000;
    static constexpr std::uint32_t most_entries = 0x10000;

    Oodle1Table(std::uint32_t largest_value, std::uint32_t distinct_values);

    // Works the shares out again when enough values have gone by since the last time.
    void settle_if_due();
    std::uint32_t entry_at(std::uint32_t point) const;
    std::uint32_t start(std::uint32_t index) const { return starts_[index]; }
    std::uint32_t share(std::uint32_t index) const { return starts_[index + 1] - starts_[index]; }
    std::uint32_t settled() const { return settled_; }
    std::uint32_t late() const { return used() - settled_; }
    std::uint16_t value(std::uint32_t index) const { return values_[index]; }

    void count(std::uint32_t index);
    void count_late(std::uint32_t index);
    void add(std::uint16_t value);

private:
    std::uint32_t used() const { return static_cast<std::uint32_t>(weights_.size()) - 1; }
    void halve();
    void settle();

    std::uint32_t distinct_;
    std::uint32_t halve_at_;
    std::uint32_t step_limit_;
    std::uint32_t step_ = 4;
    std::uint32_t settle_at_ = 8;
    std::uint32_t total_ = 4;
    std::uint32_t settled_ = 0;
    std::vector<std::uint32_t> weights_{4};
    std::vector<std::uint16_t> values_{0};
    std::vector<std::uint16_t> starts_{0, scale};
};

// A range decoder. Past the stream's end it reads zeros.
class RangeDecoder {
public:
    explicit RangeDecoder(std::span<const std::byte> stream);

    // Where the code lies when the range is cut into `scale` parts.
    std::uint32_t point(std::uint32_t scale);
    // To follow `point` with the same scale.
    void take(std::uint32_t start, std::uint32_t share, std::uint32_t scale);
    // A value below `limit` that is coded with the same share as every other.
    std::uint32_t plain(std::uint32_t limit);

private:
    std::uint32_t next_byte();

    std::span<const std::byte> bytes_;
    std::size_t position_ = 0;
    std::uint32_t low_ = 0;
    std::uint32_t range_ = 0x80;
    std::uint32_t step_ = 0;
    std::uint32_t spare_bit_ = 0;
};

// The next value of a stream. `fresh` gives a value that has no entry in the table yet.
template <class Fresh>
std::uint32_t next_value_or(Oodle1Table& table, RangeDecoder& coder, Fresh&& fresh) {
    table.settle_if_due();
    const std::uint32_t index = table.entry_at(coder.point(Oodle1Table::scale));
    coder.take(table.start(index), table.share(index), Oodle1Table::scale);
    table.count(index);
    if (index != 0) {
        return table.value(index);
    }
    if (table.late() != 0 && coder.plain(2) == 1) {
        const std::uint32_t late = table.settled() + 1 + coder.plain(table.late());
        table.count_late(late);
        return table.value(late);
    }
    const std::uint32_t value = fresh();
    table.add(static_cast<std::uint16_t>(value));
    return value;
}

// The same, with a fresh value below `limit` that the coder itself gives.
inline std::uint32_t next_value(Oodle1Table& table, RangeDecoder& coder, std::uint32_t limit) {
    return next_value_or(table, coder, [&] { return coder.plain(limit); });
}

} // namespace odl::formats::gr2
