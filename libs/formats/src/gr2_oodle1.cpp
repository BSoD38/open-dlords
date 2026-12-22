#include "gr2_oodle1.h"

#include "gr2_packing.h"
#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace odl::formats::gr2 {

namespace {

constexpr std::uint32_t low_reach_bits = 2;
constexpr std::uint32_t middle_reach_bits = 8;
constexpr std::uint32_t high_reach_shift = low_reach_bits + middle_reach_bits;

// A range decoder. Past the stream's end it reads zeros.
class RangeDecoder {
public:
    explicit RangeDecoder(std::span<const std::byte> stream) : bytes_(stream) {
        const std::uint32_t first = next_byte();
        low_ = first >> 1;
        spare_bit_ = first & 1;
    }

    std::uint32_t point(std::uint32_t scale) {
        if (scale == 0) {
            throw FormatError("gr2: an Oodle1 stream with a value that has no range");
        }
        while (range_ <= 0x800000) {
            const std::uint32_t byte = next_byte();
            low_ = (low_ << 8) | (spare_bit_ << 7) | (byte >> 1);
            spare_bit_ = byte & 1;
            range_ <<= 8;
        }
        step_ = range_ / scale;
        return std::min(low_ / step_, scale - 1);
    }

    // To follow `point` with the same scale.
    void take(std::uint32_t start, std::uint32_t share, std::uint32_t scale) {
        low_ -= step_ * start;
        range_ = start + share < scale ? step_ * share : range_ - step_ * start;
    }

    std::uint32_t plain(std::uint32_t limit) {
        const std::uint32_t value = point(limit);
        take(value, 1, limit);
        return value;
    }

private:
    std::uint32_t next_byte() {
        return position_ < bytes_.size() ? std::to_integer<std::uint32_t>(bytes_[position_++]) : 0;
    }

    std::span<const std::byte> bytes_;
    std::size_t position_ = 0;
    std::uint32_t low_ = 0;
    std::uint32_t range_ = 0x80;
    std::uint32_t step_ = 0;
    std::uint32_t spare_bit_ = 0;
};

std::uint32_t next_value(Oodle1Table& table, RangeDecoder& coder, std::uint32_t limit) {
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
    const std::uint32_t value = coder.plain(limit);
    table.add(static_cast<std::uint16_t>(value));
    return value;
}

struct RunTables {
    explicit RunTables(const RunSettings& settings)
        : low_reach_limit(std::min(settings.reach + 1, 1u << low_reach_bits)),
          middle_reach_limit(std::min((settings.reach >> low_reach_bits) + 1, 1u << middle_reach_bits)),
          low_reaches(low_reach_limit - 1, low_reach_limit),
          high_reaches(settings.reach >> high_reach_shift, (settings.distinct_reaches >> high_reach_shift) + 1),
          middle_reaches((settings.reach >> high_reach_shift) + 1) {
        const std::uint32_t largest_literal = settings.literal_limit == 0 ? 0 : settings.literal_limit - 1;
        literals.reserve(4);
        for (int i = 0; i < 4; ++i) {
            literals.emplace_back(largest_literal, settings.distinct_literals);
        }
        lengths.reserve(length_symbols);
        for (std::uint32_t before = 0; before < length_symbols; ++before) {
            lengths.emplace_back(length_symbols - 1, settings.distinct_lengths_after(before));
        }
    }

    Oodle1Table& middle_reach(std::uint32_t high) {
        auto& table = middle_reaches.at(high);
        if (!table) {
            table.emplace(middle_reach_limit - 1, middle_reach_limit);
        }
        return *table;
    }

    std::uint32_t low_reach_limit;
    std::uint32_t middle_reach_limit;
    std::vector<Oodle1Table> literals; // by the place in the section, modulo 4
    std::vector<Oodle1Table> lengths;  // by the length symbol before
    Oodle1Table low_reaches;
    Oodle1Table high_reaches;
    std::vector<std::optional<Oodle1Table>> middle_reaches; // by the high part of the same distance
};

} // namespace

Oodle1Table::Oodle1Table(std::uint32_t largest_value, std::uint32_t distinct_values)
    : distinct_(distinct_values), halve_at_(std::clamp(largest_value * 32, 256u, 15160u)),
      step_limit_(largest_value > 64 ? std::min(largest_value * 2, halve_at_ / 2 - 32) : 128) {}

void Oodle1Table::settle_if_due() {
    if (total_ < settle_at_) {
        return;
    }
    if (settle_at_ >= halve_at_) {
        halve();
    }
    settle();
}

std::uint32_t Oodle1Table::entry_at(std::uint32_t point) const {
    const auto after = std::upper_bound(starts_.begin(), starts_.end() - 1, point);
    return static_cast<std::uint32_t>(after - starts_.begin()) - 1;
}

void Oodle1Table::count(std::uint32_t index) {
    ++weights_[index];
    ++total_;
}

void Oodle1Table::count_late(std::uint32_t index) {
    weights_[index] += 2;
    total_ += 2;
}

void Oodle1Table::add(std::uint16_t value) {
    if (weights_.size() >= most_entries) {
        throw FormatError("gr2: an Oodle1 stream with more values than a table takes");
    }
    weights_.push_back(2);
    values_.push_back(value);
    total_ += 2;
    if (used() == distinct_) {
        total_ -= weights_[0];
        weights_[0] = 0;
    }
}

void Oodle1Table::halve() {
    weights_[0] /= 2;
    total_ = weights_[0];

    std::uint32_t heaviest = 0;
    for (std::uint32_t index = 1; index <= used(); ++index) {
        // An entry that has come up once at most goes, and the last entry takes its place.
        while (index <= used() && weights_[index] <= 1) {
            weights_[index] = weights_.back();
            values_[index] = values_.back();
            weights_.pop_back();
            values_.pop_back();
        }
        if (index > used()) {
            break;
        }
        weights_[index] /= 2;
        total_ += weights_[index];
        if (heaviest == 0 || weights_[index] > weights_[heaviest]) {
            heaviest = index;
        }
    }

    if (heaviest != 0) {
        std::swap(weights_[heaviest], weights_.back());
        std::swap(values_[heaviest], values_.back());
    }
    if (used() < distinct_ && weights_[0] == 0) {
        weights_[0] = 1;
        ++total_;
    }
}

void Oodle1Table::settle() {
    if (total_ == 0) {
        throw FormatError("gr2: an Oodle1 stream with an empty table");
    }
    const std::uint32_t unit = scale * 8 / total_;
    starts_.resize(weights_.size() + 1);
    std::uint32_t start = 0;
    for (std::size_t index = 0; index < weights_.size(); ++index) {
        starts_[index] = static_cast<std::uint16_t>(start);
        start += weights_[index] * unit / 8;
    }
    starts_.back() = scale;

    if (step_ * 2 > step_limit_) {
        settle_at_ = total_ + step_limit_;
    } else {
        step_ *= 2;
        settle_at_ = total_ + step_;
    }
    settled_ = used();
}

std::vector<std::byte> unpack_oodle1(std::span<const std::byte> packed, const SectionRuns& runs) {
    const auto settings = read_run_settings(packed);
    RangeDecoder coder(packed_stream(packed));
    std::vector<std::byte> data(runs.size);

    std::size_t position = 0;
    for (std::size_t run = 0; run < run_count; ++run) {
        const std::size_t end = runs.end_of(run);
        if (position >= end) {
            continue;
        }
        const RunSettings& run_settings = settings[run];
        RunTables tables(run_settings);

        std::uint32_t length_symbol = 0;
        std::uint32_t unpacked = 0;
        while (position < end) {
            length_symbol = next_value(tables.lengths[length_symbol], coder, length_symbols);
            if (length_symbol == 0) {
                const std::uint32_t literal =
                    next_value(tables.literals[position & 3], coder, run_settings.literal_limit);
                if (literal > 0xFF) {
                    throw FormatError("gr2: an Oodle1 stream with a literal that is no byte");
                }
                data[position++] = static_cast<std::byte>(literal);
                ++unpacked;
                continue;
            }

            const std::uint32_t length = copy_length(length_symbol);
            const std::uint32_t reach = std::min(run_settings.reach, unpacked);
            const std::uint32_t low = next_value(tables.low_reaches, coder, tables.low_reach_limit);
            const std::uint32_t high = next_value(tables.high_reaches, coder, (reach >> high_reach_shift) + 1);
            const std::uint32_t middle = next_value(
                tables.middle_reach(high), coder,
                std::min((reach >> low_reach_bits) + 1, 1u << middle_reach_bits));
            const std::size_t distance =
                std::size_t{low} + 1 + (std::size_t{middle} << low_reach_bits) + (std::size_t{high} << high_reach_shift);
            if (distance > position || length > data.size() - position) {
                throw FormatError("gr2: an Oodle1 stream with a copy from outside the section");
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
